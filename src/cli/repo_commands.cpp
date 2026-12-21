// `repo init | info | rebuild-index | verify-history`.
// info shows the active RepositoryRoot, its uuid and how it was selected (R-85),
// this program's version (decision 0037), and where each copy of its database
// kept before an upgrade is (decision 0032), also after its error where the
// repository cannot be opened.
#include "cli/commands.h"

#include "app/archive_roots.h"
#include "app/history.h"
#include "app/plain_words.h"
#include "app/session.h"
#include "common/utf8.h"
#include "core/engine/rebuild_index.h"
#include "core/engine/recorded_manifest.h"
#include "core/repository/repository.h"
#include "platform/file_system.h"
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
        std::cout << text("Back up RepositoryRoot: losing it loses all verification history.") << '\n';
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
    if (arguments.json) {
        print_json({{"runs", check->runs}, {"intact", intact},
            {"first_broken_run", check->first_broken_run.value_or("")}, {"problem", check->problem}});
    } else if (intact) {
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
    return intact ? exit_code::passed : exit_code::failed;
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

} // namespace

int repo_command(const Arguments& arguments)
{
    if (const auto problem = check_options(arguments, {}, {})) {
        return report_failure(arguments, *problem);
    }
    const auto action = arguments.words.size() == 2 ? arguments.words[1] : std::string{};
    if (action != "init" && action != "info" && action != "rebuild-index" && action != "verify-history") {
        return report_failure(arguments, {exit_code::usage,
            "usage: repo init | info | rebuild-index | verify-history"});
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
    return info(arguments, *session);
}

} // namespace va::cli
