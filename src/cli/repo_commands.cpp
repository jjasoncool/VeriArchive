// `repo init | info | rebuild-index | verify-history | backup | update`.
// info shows the active RepositoryRoot, its uuid and how it was selected (R-85),
// this program's version (decision 0037), and where each copy of its database
// kept before an upgrade is (decision 0032), also after its error where the
// repository cannot be opened.
#include "cli/commands.h"

#include "app/archive_roots.h"
#include "app/backup.h"
#include "app/history.h"
#include "app/local_time.h"
#include "app/plain_words.h"
#include "app/session.h"
#include "app/typed_path.h"
#include "common/time.h"
#include "common/utf8.h"
#include "core/engine/rebuild_index.h"
#include "core/engine/recorded_manifest.h"
#include "core/engine/repository_backup.h"
#include "core/repository/repository.h"
#include "platform/file_system.h"
#include "platform/file_writer.h"
#include "platform/interrupt.h"
#include "platform/media_enumerator.h"

#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace va::cli {
namespace {

// Where each copy of the database kept before an upgrade is in `layout`'s
// RepositoryRoot, as `repo info --json` gives it: database_copies_before_upgrade
// (decision 0032), an empty array where there is none.
nlohmann::json copies_json(const RepositoryLayout& layout)
{
    auto copies = nlohmann::json::array();
    for (const auto& copy : copies_before_upgrade(layout)) {
        copies.push_back(path_to_utf8(copy));
    }
    return copies;
}

// Decision 0058: the archives whose roots are on the physical device that
// holds the repository, as the volumes attached now and the archives' latest
// manifests tell it; none where it cannot be told.
std::vector<std::string> archives_beside(const RepositoryLayout& layout)
{
    auto store = ArchiveStore::open_read_only(layout);
    if (!store) {
        return {};
    }
    const auto files = platform::make_file_system_access();
    const auto media = platform::make_media_enumerator();
    return app::archives_beside_repository(*store, *files, *media, layout);
}

int info(const Arguments& arguments, const Session& session)
{
    const auto& context = session.context;
    // Decision 0058: on stderr, as the warnings of the open are, also with --json.
    const auto beside = archives_beside(context.repo);
    if (!beside.empty()) {
        print_warning(arguments.text, app::repository_beside_archives(context.repo.root, beside));
    }
    // Decision 0059: the backup folder and the last backup, as the repository
    // records it; the backup folder itself is not read.
    const auto folder = app::backup_folder(context);
    const auto backup_text = folder ? path_to_utf8(*folder) : std::string();
    std::optional<app::LastBackup> last;
    if (auto store = ArchiveStore::open_read_only(context.repo)) {
        last = app::last_backup(*store, current_timestamp());
    }
    nlohmann::json last_json = nullptr;
    if (last && last->base) {
        last_json = {{"created", last->base->created}, {"verifications_since", last->runs_since},
            {"recorded_since", last->changed}, {"due", last->due}};
    }
    // Where each copy of the database kept before an upgrade is, for as long
    // as it is in RepositoryRoot (decision 0032), not only at the open that
    // made it: the files themselves say it.
    if (arguments.json) {
        print_json({
            {"repository_root", path_to_utf8(context.repo.root)},
            {"repository_uuid", context.repository_uuid},
            {"repo_selected_by", context.repo_selected_by},
            {"config_file", path_to_utf8(context.config_file)},
            {"app_version", program_version()},
            {"database_copies_before_upgrade", copies_json(context.repo)},
            {"archives_on_repository_device", beside},
            {"backup_folder", backup_text},
            {"last_backup", last_json},
            {"records_check_code", last ? records_check_code(last->records_blake3) : std::string()},
        });
    } else {
        const auto& text = arguments.text;
        std::cout << text.format("RepositoryRoot: {}", path_to_utf8(context.repo.root)) << '\n'
                  << text.format("repository_uuid: {}", context.repository_uuid) << '\n'
                  << text.format("repo_selected_by: {}", text(context.repo_selected_by)) << '\n'
                  << text.format("config_file: {}", path_to_utf8(context.config_file)) << '\n'
                  << text.format("program version: {}", program_version()) << '\n';
        for (const auto& line : app::copy_before_upgrade_lines(text, context.repo)) {
            std::cout << line << '\n';
        }
        if (folder) {
            std::cout << text.format("backup folder: {}", backup_text) << '\n';
        }
        if (last) {
            std::cout << app::last_backup_line(text, *last) << '\n'
                      << app::records_check_code_line(text, last->records_blake3) << '\n';
        }
        std::cout << text("Back up the repository: losing it loses all verification history (repo backup).") << '\n';
    }
    return exit_code::passed;
}

// `repo info` where the repository cannot be opened (decision 0032): its
// error, then, where the open resolved RepositoryRoot (`repository`), where
// each copy of the database kept before an upgrade is there, as `repo info`
// names them where it opens: there a copy is the way back, as for a database
// found incomplete once upgraded, or one that a later version upgraded. The
// lines follow the error on stderr, as everything the failing open says, so
// that a failure writes nothing to stdout; with --json the error object gives
// the copies as database_copies_before_upgrade. An open that resolved no
// RepositoryRoot fails with its error alone.
int info_failure(const Arguments& arguments, const Failure& failure,
    const std::optional<RepositoryLayout>& repository)
{
    if (!repository) {
        return report_failure(arguments, failure);
    }
    if (arguments.json) {
        print_json({{"error", failure.message}, {"exit_code", failure.code},
            {"database_copies_before_upgrade", copies_json(*repository)}});
        return failure.code;
    }
    report_failure(arguments, failure);
    for (const auto& line : app::copy_before_upgrade_lines(arguments.text, *repository)) {
        std::cerr << line << '\n';
    }
    return failure.code;
}

// R-18 / R-90: recompute the hash chain over every verification run.
int verify_history(const Arguments& arguments, const Session& session)
{
    auto store = ArchiveStore::open(session.context.repo);
    if (!store) {
        return report_failure(arguments, {exit_code::repository, store.error().message});
    }
    const auto check = store->check_history(session.context.repository_uuid);
    if (!check) {
        return report_failure(arguments, {exit_code::repository, check.error().message});
    }
    const bool intact = !check->first_broken_run;
    // Decision 0059, point 5: the witnesses in the backup folder, where it is set and can be read.
    std::optional<app::WitnessesCheck> witnesses;
    const auto folder = app::backup_folder(session.context);
    if (folder) {
        app::BackupPlatform platform;
        auto writer = platform::make_file_writer();
        auto services = app::backup_services(session.context, platform, *writer, program_version());
        auto checked = app::check_witnesses(services, *store, *folder);
        if (!checked) {
            return report_failure(arguments, {exit_code::repository, checked.error().message});
        }
        witnesses = std::move(*checked);
    }
    const bool held = !witnesses || witnesses->differences.empty();
    if (arguments.json) {
        nlohmann::json document{{"runs", check->runs}, {"intact", intact},
            {"first_broken_run", check->first_broken_run.value_or("")}, {"problem", check->problem}};
        if (witnesses) {
            document["witnesses"] = {{"backup_folder", path_to_utf8(*folder)}, {"reached", witnesses->reached},
                {"count", witnesses->witnesses}, {"latest", witnesses->latest},
                {"differences", witnesses->differences}};
        }
        print_json(document);
        return intact && held ? exit_code::passed : exit_code::failed;
    }
    if (witnesses) {
        const auto& text = arguments.text;
        if (!witnesses->reached) {
            print_warning(text, "the backup folder " + path_to_utf8(*folder) +
                                    " cannot be read: the witnesses were not checked");
        } else if (witnesses->witnesses == 0) {
            std::cout << text.format("Witnesses: none yet in {}.", path_to_utf8(*folder)) << '\n';
        } else if (held) {
            std::cout << text.format("Witnesses: {} in {}, the latest of {}: this repository holds every one.",
                             witnesses->witnesses, path_to_utf8(*folder), app::local_time(witnesses->latest, text))
                      << '\n';
        }
        for (const auto& difference : witnesses->differences) {
            print_warning(text, difference);
        }
    }
    if (intact) {
        const auto& text = arguments.text;
        // Two calls: the compiler checks each literal template against its value.
        std::cout << (check->runs == 1
                          ? text.format("History intact: {} verification run, hash chain verified.", check->runs)
                          : text.format("History intact: {} verification runs, hash chain verified.", check->runs))
                  << '\n'
                  << text(app::history_chain_limits) << '\n';
    } else {
        const auto& text = arguments.text;
        std::cout << text.format("History BROKEN at run {}: {}", *check->first_broken_run,
                         text(check->problem))
                  << '\n';
    }
    return intact && held ? exit_code::passed : exit_code::failed;
}

// A revision whose manifest the rebuild could not read, as --json gives it.
nlohmann::json unread_json(const std::vector<UnreadRevision>& revisions)
{
    auto list = nlohmann::json::array();
    for (const auto& revision : revisions) {
        list.push_back({{"archive_uuid", revision.archive_uuid}, {"label", revision.label},
            {"revision", revision.revision}, {"manifest", revision.manifest}, {"missing", !revision.cause}});
    }
    return list;
}

// What is wrong with the manifest of a revision that the rebuild could not
// read: "the manifest of revision 2 (manifests/<uuid>/r0002.vam) is missing",
// or "... cannot be read: <cause>" (decision 0028).
std::string what_was_unread(const UnreadRevision& revision)
{
    return what_is_wrong_with({revision.cause ? UnusableManifest::Kind::Unreadable : UnusableManifest::Kind::Missing,
        revision.archive_uuid, revision.revision, revision.manifest, revision.cause.value_or("")});
}

// The database put aside, as --json gives it (decision 0036): null, or why
// (`state`), where it went (`moved_to`, null where it was missing) and every
// file put aside (`set_aside`: it and the files SQLite kept beside it).
nlohmann::json replaced_json(const std::optional<ReplacedDatabase>& replaced)
{
    if (!replaced) {
        return nullptr;
    }
    auto set_aside = nlohmann::json::array();
    for (const auto& file : replaced->set_aside) {
        set_aside.push_back(path_to_utf8(file));
    }
    return {{"state", database_state_code(replaced->state)},
        {"moved_to",
            replaced->moved_to ? nlohmann::json(path_to_utf8(*replaced->moved_to)) : nlohmann::json(nullptr)},
        {"set_aside", std::move(set_aside)}};
}

// The first line of a rebuild that made the database again (decision 0036):
// what was wrong with it, and where it was put aside.
std::string replaced_line(const app::Text& text, const ReplacedDatabase& replaced)
{
    const auto aside = replaced.moved_to ? path_to_utf8(*replaced.moved_to) : std::string{};
    switch (replaced.state) {
    case DatabaseState::Empty:
        return text.format("The repository's database was empty; it was put aside as {} and a new one was made.",
            aside);
    case DatabaseState::NotADatabase:
        return text.format(
            "The repository's database was not a database; it was put aside as {} and a new one was made.", aside);
    case DatabaseState::Damaged:
        return text.format("The repository's database was damaged; it was put aside as {} and a new one was made.",
            aside);
    case DatabaseState::Missing:
    case DatabaseState::Usable:
    case DatabaseState::Unfilled:
        break;
    }
    // Where the database was missing, the files SQLite kept beside it, put
    // aside so that the new one does not take them up, are named: they hold
    // no name of a database put aside that would tell them.
    if (!replaced.set_aside.empty()) {
        std::string files;
        for (const auto& file : replaced.set_aside) {
            files += (files.empty() ? "" : ", ") + path_to_utf8(file);
        }
        return text.format("The repository's database was missing; the files left beside it were put aside as {} and "
                           "a new one was made.",
            files);
    }
    return text("The repository's database was missing; a new one was made.");
}

// What a database made again cannot give back (decision 0036, R-80): the
// verification history, and what else only the database held.
constexpr const char* history_not_rebuilt =
    "The verification history was kept only in the repository's database, so the manifests cannot give it back: "
    "every archive is listed as never verified until it is verified again, an archive that was retired is listed as "
    "registered, and unfinished registrations and relocations are gone. If a backup of the repository holds "
    "veriarchive.db, put that file in place of the new one and run `repo rebuild-index` again.";

// A rebuild that stopped (cancelled, or failed). Where it made the database
// again, now or in a rebuild before, the new database is not filled and every
// command refuses it until a rebuild finishes (decision 0036): the rebuild
// says which database was put aside, what is lost, and that it must run
// again, never only that the index was left as it was.
int rebuild_stopped(const Arguments& arguments, const std::optional<ReplacedDatabase>& replaced, const IoError& error)
{
    const bool cancelled = error.kind == IoErrorKind::Cancelled;
    const int code = cancelled ? exit_code::incomplete : exit_code::repository;
    if (!replaced) {
        return report_failure(arguments, {code, error.message});
    }
    const auto message =
        cancelled ? std::string("the rebuild of the index was cancelled before it filled the new database; no "
                                "command can use the repository until `repo rebuild-index` runs to its end")
                  : "the rebuild of the index did not fill the new database, and no command can use the repository "
                    "until `repo rebuild-index` runs to its end: " +
                        error.message;
    if (arguments.json) {
        print_json({{"error", message}, {"exit_code", code}, {"replaced_database", replaced_json(replaced)}});
        return code;
    }
    const auto& text = arguments.text;
    std::cout << replaced_line(text, *replaced) << '\n' << text(history_not_rebuilt) << '\n';
    return report_failure(arguments, {code, message});
}

// R-80: rebuild index tables from manifests/; where the database is missing,
// empty, not a database or damaged, into a new one (decision 0036).
int rebuild(const Arguments& arguments, const Session& session)
{
    const auto files = platform::make_file_system_access();
    // R-94: its progress on stderr, and Ctrl+C stops it with nothing changed.
    CancelToken cancel;
    const platform::CancelOnInterrupt interrupt(cancel);
    CliProgress progress(arguments, ProgressUnit::manifests);
    // A database damaged in a way that only the rebuild meets is made again
    // there, and the rebuild runs into the new one (decision 0036).
    const auto rebuilt =
        rebuild_repository(session.context.repo, session.replaced_database, *files, cancel, progress);
    progress.finish();
    if (!rebuilt) {
        return rebuild_stopped(arguments, rebuilt.error().replaced, rebuilt.error().error);
    }
    const auto& replaced = rebuilt->replaced;
    const auto* report = &rebuilt->report;
    if (arguments.json) {
        print_json({{"archives", report->archives}, {"revisions", report->revisions},
            {"entries", report->entries}, {"skipped", report->skipped},
            {"saved_progress_kept", report->saved_progress_kept},
            {"revisions_kept", unread_json(report->revisions_kept)},
            {"revisions_left_out", unread_json(report->revisions_left_out)},
            {"revisions_not_indexed", unread_json(report->revisions_not_indexed)},
            {"replaced_database", replaced_json(replaced)}});
    } else {
        const auto& text = arguments.text;
        if (replaced) {
            std::cout << replaced_line(text, *replaced) << '\n';
        }
        std::cout << text.format("Rebuilt the index from manifests: {}, {}, {}.",
                         app::count_of(text, report->archives, app::Counted::Archive),
                         app::count_of(text, report->revisions, app::Counted::Revision),
                         app::count_of(text, report->entries, app::Counted::Entry))
                  << '\n';
        // Decision 0026: the saved progress of unfinished registrations stays.
        if (report->saved_progress_kept > 0) {
            std::cout << "  "
                      << text.format("unfinished registrations whose saved progress was kept: {}",
                             report->saved_progress_kept)
                      << '\n';
        }
        // Decision 0028: each revision whose manifest it could not read, by
        // what became of its record; `archive list` says how to fix the
        // archive's own.
        for (const auto& kept : report->revisions_kept) {
            std::cout << "  "
                      << text.format("kept as recorded: {} ({}): {}", kept.label, kept.archive_uuid,
                             text(what_was_unread(kept)))
                      << '\n';
        }
        for (const auto& left_out : report->revisions_left_out) {
            std::cout << "  "
                      << text.format("left out of the index: {} ({}): {}", left_out.label, left_out.archive_uuid,
                             text(what_was_unread(left_out)))
                      << '\n';
        }
        for (const auto& not_indexed : report->revisions_not_indexed) {
            std::cout << "  "
                      << text.format("not in the index: {} ({}): {}", not_indexed.label, not_indexed.archive_uuid,
                             text(what_was_unread(not_indexed)))
                      << '\n';
        }
        for (const auto& skipped : report->skipped) {
            std::cout << "  " << text.format("skipped: {}", text(skipped)) << '\n';
        }
        if (replaced) {
            std::cout << text(history_not_rebuilt) << '\n';
        }
    }
    // Decision 0028: an archive needs the operator while a manifest could not
    // be read, also one that is missing, whatever became of its record; and
    // so does a repository whose database was made again, which lost its
    // history (decision 0036).
    const bool all_read = report->skipped.empty() && report->revisions_kept.empty() &&
                          report->revisions_left_out.empty() && report->revisions_not_indexed.empty();
    return all_read && !replaced ? exit_code::passed : exit_code::passed_with_warnings;
}

// How a backup or an update that did not happen ends (decisions 0059, 0060).
int backup_failure(const Arguments& arguments, const BackupFailure& failure)
{
    int code = exit_code::failed;
    switch (failure.kind) {
    case BackupFailure::Kind::Refused:
        code = exit_code::usage;
        break;
    case BackupFailure::Kind::Unfinished:
    case BackupFailure::Kind::Differs:
    case BackupFailure::Kind::NewRevisions:
        code = exit_code::identity_decision;
        break;
    case BackupFailure::Kind::Cancelled:
        code = exit_code::incomplete;
        break;
    case BackupFailure::Kind::Unsound:
    case BackupFailure::Kind::Failed:
        code = exit_code::failed;
        break;
    }
    if (arguments.json) {
        print_json({{"error", failure.message}, {"exit_code", code}, {"details", failure.details}});
        return code;
    }
    report_failure(arguments, {code, failure.message});
    for (const auto& detail : failure.details) {
        std::cerr << "  " << arguments.text(detail) << '\n';
    }
    return code;
}

// The backup folder of `repo update`: --from FOLDER, which is remembered once
// it may be used (decision 0061), or the one the config file names.
std::optional<std::filesystem::path> folder_or_failure(const Arguments& arguments, Session& session, int* code)
{
    if (const auto from = arguments.value("--from")) {
        auto folder = app::typed_path(*from);
        app::BackupPlatform platform;
        auto services = app::backup_services(session.context, platform, *session.writer, program_version());
        auto store = ArchiveStore::open_read_only(session.context.repo);
        if (!store) {
            *code = report_failure(arguments, {exit_code::repository, store.error().message});
            return std::nullopt;
        }
        if (const auto refused = backup_folder_refused(services, *store, folder)) {
            *code = report_failure(arguments, {exit_code::usage, *refused});
            return std::nullopt;
        }
        if (auto remembered = app::remember_backup_folder(session.context, *session.writer, folder); !remembered) {
            print_warning(arguments.text,
                "the config file could not remember the backup folder: " + remembered.error().message);
        }
        return folder;
    }
    auto folder = app::backup_folder(session.context);
    if (!folder) {
        *code = report_failure(arguments,
            {exit_code::usage, "no backup folder is set: name one with `repo update --from FOLDER`"});
    }
    return folder;
}

// `repo backup [--to FOLDER] [--replace] [--copy-witnesses]` (decision 0059).
int backup(const Arguments& arguments, Session& session)
{
    const auto& text = arguments.text;
    auto& context = session.context;
    const auto configured = app::backup_folder(context);
    std::filesystem::path folder;
    if (const auto to = arguments.value("--to")) {
        folder = app::typed_path(*to);
    } else if (configured) {
        folder = *configured;
    } else {
        return report_failure(arguments,
            {exit_code::usage, "no backup folder is set: name one with `repo backup --to FOLDER`"});
    }
    const bool moved = configured && configured->lexically_normal() != folder.lexically_normal();
    app::BackupPlatform platform;
    auto services = app::backup_services(context, platform, *session.writer, program_version());
    // Decision 0059, point 6: the witnesses of the folder before, where it changes.
    if (moved) {
        const auto earlier = read_witnesses(*platform.files, backup_of(*configured, context.repository_uuid));
        if (!earlier.witnesses.empty()) {
            if (arguments.has("--copy-witnesses")) {
                const auto copied = app::copy_witnesses(services, *configured, folder);
                if (!copied) {
                    return report_failure(arguments, {exit_code::failed,
                        "cannot copy the witnesses into the new backup folder: " + copied.error().message});
                }
                print_note(text, text.format("copied {} witnesses from the backup folder {}", *copied,
                                     path_to_utf8(*configured)));
            } else {
                print_note(text, text.format("the backup folder before, {}, holds {} witnesses, the latest of {}; "
                                             "they are not checked from now on unless copied: run the backup with "
                                             "--copy-witnesses to copy them",
                                     path_to_utf8(*configured), earlier.witnesses.size(),
                                     app::local_time(earlier.witnesses.back().second.created, text)));
            }
        }
    } else if (arguments.has("--copy-witnesses")) {
        return report_failure(arguments,
            {exit_code::usage, "--copy-witnesses is used only with --to, naming another backup folder"});
    }
    CancelToken cancel;
    const platform::CancelOnInterrupt interrupt(cancel);
    CliProgress progress(arguments, ProgressUnit::copied_manifests);
    const auto outcome =
        back_up_repository(services, {folder, context.config_file, arguments.has("--replace")}, cancel, progress);
    progress.finish();
    if (!outcome) {
        return backup_failure(arguments, outcome.error());
    }
    if (!configured || moved) {
        if (auto remembered = app::remember_backup_folder(context, *session.writer, folder); !remembered) {
            print_warning(text, "the backup was made, but the config file could not remember its folder: " +
                                    remembered.error().message);
        }
    }
    if (arguments.json) {
        print_json({{"backup", path_to_utf8(outcome->backup)}, {"witness", path_to_utf8(outcome->witness)},
            {"manifests", outcome->manifests}, {"bytes", outcome->bytes}, {"replaced", outcome->replaced},
            {"verifications", outcome->written.records.runs}});
        return exit_code::passed;
    }
    std::cout << text.format("Backed up the repository into {}: {} manifests, {} verifications.",
                     path_to_utf8(outcome->backup), outcome->manifests, outcome->written.records.runs)
              << '\n'
              << text.format("Witness: {}", path_to_utf8(outcome->witness)) << '\n';
    for (const auto& replaced : outcome->replaced) {
        print_warning(text, "replaced a backup that this repository did not hold: " + replaced);
    }
    return outcome->replaced.empty() ? exit_code::passed : exit_code::passed_with_warnings;
}

std::string standing_code(Standing standing)
{
    switch (standing) {
    case Standing::NoBackup:
        return "no-backup";
    case Standing::UpToDate:
        return "up-to-date";
    case Standing::BackupNewer:
        return "backup-newer";
    case Standing::ThisNewer:
        return "this-newer";
    case Standing::VerificationsSince:
        return "verifications-since";
    case Standing::BothChanged:
        return "both-changed";
    case Standing::OtherRepository:
        return "other-repository";
    }
    return {};
}

// What an update takes, as text (decision 0060, point 2).
void print_plan(const Arguments& arguments, const UpdatePlan& plan)
{
    const auto& text = arguments.text;
    for (const auto& incoming : plan.runs) {
        std::cout << "  "
                  << text.format("verification {} of {} on {}, {}: {}", incoming.run.run_id, incoming.label,
                         incoming.run.host.empty() ? text("unknown computer") : incoming.run.host,
                         app::local_time(incoming.run.finished.empty() ? incoming.run.started : incoming.run.finished,
                             text),
                         text(incoming.run.result))
                  << '\n';
    }
    for (const auto& label : plan.archives_added) {
        std::cout << "  " << text.format("archive added: {}", label) << '\n';
    }
    for (const auto& label : plan.archives_retired) {
        std::cout << "  " << text.format("archive retired: {}", label) << '\n';
    }
    for (const auto& revision : plan.revisions) {
        std::cout << "  "
                  << (revision.new_archive
                          ? text.format("new revision {} of {}, a new archive", revision.revision, revision.label)
                          : text.format("new revision {} of {}", revision.revision, revision.label))
                  << '\n';
        if (revision.difference) {
            print_comparison(text, *revision.difference);
        } else if (!revision.unlisted.empty()) {
            print_warning(text, "what this revision changes cannot be listed: " + revision.unlisted);
        }
    }
    for (const auto& joining : plan.joined) {
        std::cout << "  "
                  << text.format("joined after the backup's: verification {} of {}", joining.run.run_id, joining.label)
                  << '\n';
    }
    if (plan.smart_reads_replaced > 0) {
        std::cout << "  "
                  << text.format("{} SMART reads made here since the backup are replaced by the backup's",
                         plan.smart_reads_replaced)
                  << '\n';
    }
}

nlohmann::json plan_json(const UpdatePlan& plan)
{
    auto runs = nlohmann::json::array();
    for (const auto& incoming : plan.runs) {
        runs.push_back({{"run_id", incoming.run.run_id}, {"label", incoming.label}, {"host", incoming.run.host},
            {"finished", incoming.run.finished}, {"result", incoming.run.result}});
    }
    auto revisions = nlohmann::json::array();
    for (const auto& revision : plan.revisions) {
        revisions.push_back({{"archive_uuid", revision.archive_uuid}, {"label", revision.label},
            {"revision", revision.revision}, {"new_archive", revision.new_archive},
            {"difference", revision.difference ? comparison_json(*revision.difference) : nlohmann::json()},
            {"unlisted", revision.unlisted}});
    }
    auto joined = nlohmann::json::array();
    for (const auto& joining : plan.joined) {
        joined.push_back(joining.run.run_id);
    }
    return {{"standing", standing_code(plan.standing.standing)}, {"verifications", runs}, {"revisions", revisions},
        {"archives_added", plan.archives_added}, {"archives_retired", plan.archives_retired}, {"joined", joined},
        {"smart_reads_replaced", plan.smart_reads_replaced}};
}

// `repo update [--newer-revision] [--take-backup]` (decision 0060).
int update(const Arguments& arguments, Session& session)
{
    const auto& text = arguments.text;
    auto& context = session.context;
    int code = 0;
    const auto folder = folder_or_failure(arguments, session, &code);
    if (!folder) {
        return code;
    }
    app::BackupPlatform platform;
    auto services = app::backup_services(context, platform, *session.writer, program_version());
    const UpdateRequest request{*folder, arguments.has("--newer-revision"), arguments.has("--take-backup")};
    const auto plan = plan_update(services, request);
    if (!plan) {
        return backup_failure(arguments, plan.error());
    }
    const auto said = app::standing_message(text, plan->standing, *folder);
    const auto standing = plan->standing.standing;
    if (standing == Standing::NoBackup || standing == Standing::OtherRepository) {
        return report_failure(arguments, {exit_code::failed, said});
    }
    if (standing == Standing::UpToDate || standing == Standing::ThisNewer) {
        if (arguments.json) {
            auto document = plan_json(*plan);
            document["updated"] = false;
            print_json(document);
        } else {
            std::cout << said << '\n';
        }
        return exit_code::passed;
    }
    if (!arguments.json) {
        std::cout << said << '\n';
        print_plan(arguments, *plan);
    }
    CancelToken cancel;
    const platform::CancelOnInterrupt interrupt(cancel);
    CliProgress progress(arguments, ProgressUnit::copied_manifests);
    const auto outcome = update_from_backup(services, request, cancel, progress);
    progress.finish();
    if (!outcome) {
        if (arguments.json) {
            auto document = plan_json(*plan);
            document["error"] = outcome.error().message;
            document["details"] = outcome.error().details;
            print_json(document);
            return outcome.error().kind == BackupFailure::Kind::Cancelled ? exit_code::incomplete
                                                                          : exit_code::identity_decision;
        }
        return backup_failure(arguments, outcome.error());
    }
    if (arguments.json) {
        auto document = plan_json(outcome->plan);
        document["updated"] = outcome->updated;
        document["set_aside"] = path_to_utf8(outcome->set_aside);
        auto joined = nlohmann::json::array();
        for (const auto& run : outcome->joined) {
            joined.push_back({{"run_id", run.run_id}, {"row_hash", run.row_hash}});
        }
        document["joined"] = joined;
        print_json(document);
        return exit_code::passed;
    }
    // Decision 0061: this repository, recording nothing yet, took another
    // repository whole: its uuid is that repository's from now on.
    if (outcome->repository_uuid != context.repository_uuid) {
        if (auto recorded = app::record_taken_repository(context, *session.writer, outcome->repository_uuid);
            !recorded) {
            print_warning(text, "the config file could not record the repository taken: " + recorded.error().message);
        }
    }
    std::cout << text.format("Updated the repository from the backup; the repository as it was is kept at {}.",
                     path_to_utf8(outcome->set_aside))
              << '\n';
    if (const auto& latest = outcome->plan.standing.latest) {
        std::cout << app::records_check_code_line(text, latest->records.records_blake3) << '\n';
    }
    if (!outcome->joined.empty()) {
        std::string runs;
        for (const auto& run : outcome->joined) {
            runs += (runs.empty() ? "" : ", ") + run.run_id;
        }
        print_note(text, text.format("joined {} verifications of this repository after the backup's; their hashes in "
                                     "the history chain changed, so save their verification reports again: {}",
                             outcome->joined.size(), runs));
    }
    return exit_code::passed;
}

} // namespace

int repo_command(const Arguments& arguments)
{
    const auto action = arguments.words.size() == 2 ? arguments.words[1] : std::string{};
    std::optional<Failure> problem;
    if (action == "backup") {
        problem = check_options(arguments, {"--replace", "--copy-witnesses"}, {"--to"});
    } else if (action == "update") {
        problem = check_options(arguments, {"--newer-revision", "--take-backup"}, {"--from"});
    } else {
        problem = check_options(arguments, {}, {});
    }
    if (problem) {
        return report_failure(arguments, *problem);
    }
    if (action != "init" && action != "info" && action != "rebuild-index" && action != "verify-history" &&
        action != "backup" && action != "update") {
        return report_failure(arguments, {exit_code::usage,
            "usage: repo init | info | rebuild-index | verify-history | backup [--to FOLDER] [--replace] "
            "[--copy-witnesses] | update [--from FOLDER] [--newer-revision] [--take-backup]"});
    }

    std::optional<RepositoryLayout> resolved;
    auto session = open_session(arguments, action == "init", action == "rebuild-index", &resolved);
    if (!session) {
        return action == "info" ? info_failure(arguments, session.error(), resolved)
                                : report_failure(arguments, session.error());
    }
    if (action == "rebuild-index") {
        return rebuild(arguments, *session);
    }
    if (action == "verify-history") {
        return verify_history(arguments, *session);
    }
    if (action == "backup") {
        return backup(arguments, *session);
    }
    if (action == "update") {
        return update(arguments, *session);
    }
    return info(arguments, *session);
}

} // namespace va::cli
