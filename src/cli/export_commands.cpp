// Moving data out of and into the repository:
//  - `export-sha256sums <uuid> --out FILE`: GNU sha256sum file for the latest
//    revision (R-67); check it from the archive root with `sha256sum -c FILE`.
//  - `export <uuid> --out DIR` and `import <file.vam> [--force-rollback]
//    [--newer-revision]` (R-87; an import exits 12 when another operation
//    records its revision first, or a registration with saved files creates
//    it, decision 0030, or the revision is newer than every one recorded of
//    its archive and --newer-revision is not given, decision 0058, which lists
//    what it changes; an import of a recorded revision whose manifest is
//    missing, cannot be read or is not the one recorded restores it from a
//    file that is the one recorded, decision 0028).
#include "cli/commands.h"

#include "common/utf8.h"
#include "core/engine/recorded_manifest.h"
#include "core/engine/sha256sums.h"
#include "core/engine/transfer.h"
#include "core/write_file.h"
#include "platform/file_system.h"
#include "platform/interrupt.h"

#include <iostream>

namespace va::cli {

int export_sha256sums_command(const Arguments& arguments)
{
    if (const auto problem = check_options(arguments, {}, {"--out"})) {
        return report_failure(arguments, *problem);
    }
    const auto out = arguments.value("--out");
    if (arguments.words.size() != 2 || !out) {
        return report_failure(arguments, {exit_code::usage, "usage: export-sha256sums <uuid> --out FILE"});
    }
    auto session = open_session(arguments, false);
    if (!session) {
        return report_failure(arguments, session.error());
    }
    auto store = ArchiveStore::open(session->context.repo);
    if (!store) {
        return report_failure(arguments, {exit_code::repository, store.error().message});
    }
    const auto archive_uuid = find_archive_uuid(*store, arguments.words[1]);
    if (!archive_uuid) {
        return report_failure(arguments, archive_uuid.error());
    }
    const auto archive = store->find_archive(*archive_uuid);
    if (!archive || !*archive) {
        return report_failure(arguments, {exit_code::usage, "no archive " + arguments.words[1]});
    }
    const auto files = platform::make_file_system_access();
    const auto manifest = load_recorded_manifest(*store, *files, session->context.repo,
        (*archive)->archive_uuid, (*archive)->current_revision);
    if (!manifest) {
        return report_failure(arguments, {exit_code::failed,
            manifest.error().failure_class + ": " + manifest.error().message});
    }

    const auto sums = sha256sums(manifest->entries);
    const auto destination = app::typed_path(*out);
    if (auto written = write_file_atomically(*session->writer, destination, sums.text); !written) {
        return report_failure(arguments, {exit_code::repository, written.error().message});
    }
    if (arguments.json) {
        print_json({{"archive_uuid", (*archive)->archive_uuid}, {"out", path_to_utf8(destination)},
            {"skipped", sums.skipped}});
    } else {
        const auto& text = arguments.text;
        std::cout << text.format("Wrote {} for {} revision {}. Check it from the archive root with: "
                                 "sha256sum -c <file>",
                         path_to_utf8(destination), (*archive)->label, (*archive)->current_revision)
                  << '\n';
        for (const auto& skipped : sums.skipped) {
            std::cout << "  " << text.format("skipped: {}", text(skipped)) << '\n';
        }
    }
    return exit_code::passed;
}

int export_command(const Arguments& arguments)
{
    if (const auto problem = check_options(arguments, {}, {"--out"})) {
        return report_failure(arguments, *problem);
    }
    const auto out = arguments.value("--out");
    if (arguments.words.size() != 2 || !out) {
        return report_failure(arguments, {exit_code::usage, "usage: export <uuid> --out DIR"});
    }
    auto session = open_session(arguments, false);
    if (!session) {
        return report_failure(arguments, session.error());
    }
    auto store = ArchiveStore::open(session->context.repo);
    if (!store) {
        return report_failure(arguments, {exit_code::repository, store.error().message});
    }
    const auto archive_uuid = find_archive_uuid(*store, arguments.words[1]);
    if (!archive_uuid) {
        return report_failure(arguments, archive_uuid.error());
    }
    const auto files = platform::make_file_system_access();
    // R-94: its progress on stderr, and Ctrl+C stops it with nothing written.
    CancelToken cancel;
    const platform::CancelOnInterrupt interrupt(cancel);
    CliProgress progress(arguments, ProgressUnit::manifest);
    const auto exported = export_archive(*store, *files, *session->writer, session->context.repo,
        *archive_uuid, app::typed_path(*out), cancel, progress);
    progress.finish();
    if (!exported) {
        return report_failure(arguments,
            {exported.error().cancelled ? exit_code::incomplete : exit_code::failed, exported.error().message});
    }
    if (arguments.json) {
        print_json({{"manifest", path_to_utf8(exported->manifest)},
            {"identity", path_to_utf8(exported->identity)}});
    } else {
        std::cout << arguments.text.format("Exported {}\n     and {}", path_to_utf8(exported->manifest),
                         path_to_utf8(exported->identity))
                  << '\n';
    }
    return exit_code::passed;
}

namespace {

// Decision 0058: what a revision newer than every one recorded changes against
// the newest recorded, as `archive compare` lists two archives' differences,
// or, on stderr, why that cannot be listed.
void print_difference(const Arguments& arguments, const std::optional<ArchiveComparison>& difference,
    const std::string& unlisted)
{
    if (difference) {
        print_comparison(arguments.text, *difference);
    } else {
        print_warning(arguments.text, "what this revision changes cannot be listed: " + unlisted);
    }
}

} // namespace

int import_command(const Arguments& arguments)
{
    if (const auto problem = check_options(arguments, {"--force-rollback", "--newer-revision"}, {})) {
        return report_failure(arguments, *problem);
    }
    if (arguments.words.size() != 2) {
        return report_failure(arguments, {exit_code::usage, "usage: import <file.vam> [--force-rollback] [--newer-revision]"});
    }
    auto session = open_session(arguments, false);
    if (!session) {
        return report_failure(arguments, session.error());
    }
    auto store = ArchiveStore::open(session->context.repo);
    if (!store) {
        return report_failure(arguments, {exit_code::repository, store.error().message});
    }
    const auto files = platform::make_file_system_access();
    // R-94: its progress on stderr, and Ctrl+C stops it with nothing imported.
    CancelToken cancel;
    const platform::CancelOnInterrupt interrupt(cancel);
    CliProgress progress(arguments, ProgressUnit::manifest);
    const auto imported = import_manifest(*store, *files, *session->writer, session->context.repo,
        app::typed_path(arguments.words[1]), arguments.has("--force-rollback"), cancel, progress,
        arguments.has("--newer-revision"));
    progress.finish();
    if (!imported) {
        if (imported.error().kind == ImportFailure::Kind::Cancelled) {
            return report_failure(arguments, {exit_code::incomplete, imported.error().message});
        }
        // Decision 0058: a revision newer than every one recorded, not named:
        // what it changes against the newest recorded, then why nothing was
        // imported; with --json one document that holds both.
        const auto& failure = imported.error();
        if (failure.difference || !failure.unlisted.empty()) {
            if (arguments.json) {
                print_json({{"error", failure.message}, {"exit_code", exit_code::identity_decision},
                    {"difference", failure.difference ? comparison_json(*failure.difference) : nlohmann::json()},
                    {"unlisted", failure.unlisted}});
                return exit_code::identity_decision;
            }
            print_difference(arguments, failure.difference, failure.unlisted);
        }
        // Another operation recorded the revision meanwhile, or a registration
        // with saved files creates it: refused, as registration and relocation
        // refuse (decision 0030).
        if (failure.kind == ImportFailure::Kind::Refused) {
            return report_failure(arguments, {exit_code::identity_decision, failure.message});
        }
        return report_failure(arguments, {exit_code::failed,
            imported.error().failure_class + ": " + imported.error().message});
    }
    if (arguments.json) {
        nlohmann::json document{{"archive_uuid", imported->archive_uuid}, {"label", imported->label},
            {"revision", imported->revision}, {"already_present", imported->already_present},
            {"new_archive", imported->new_archive}, {"restored", imported->restored}};
        // Decision 0058: a newer revision named with --newer-revision.
        if (imported->difference || !imported->unlisted.empty()) {
            document["difference"] = imported->difference ? comparison_json(*imported->difference) : nlohmann::json();
            document["unlisted"] = imported->unlisted;
        }
        print_json(document);
        return exit_code::passed;
    }
    // Decision 0058: what a newer revision named with --newer-revision changes.
    if (imported->difference || !imported->unlisted.empty()) {
        print_difference(arguments, imported->difference, imported->unlisted);
    }
    if (imported->restored) {
        // Decision 0028: the repository's manifest of a recorded revision was
        // missing, could not be read or was not the one recorded.
        std::cout << arguments.text.format(
                         "Restored the manifest of {} ({}) revision {}: the file is the one the repository recorded.",
                         imported->label, imported->archive_uuid, imported->revision)
                  << '\n';
    } else if (imported->already_present) {
        std::cout << arguments.text.format("Already present: {} ({}) revision {}, identical bytes.",
                         imported->label, imported->archive_uuid, imported->revision)
                  << '\n';
    } else if (imported->new_archive) {
        // Two calls, not one with `?:`: format checks each literal template at compile time.
        std::cout << arguments.text.format("Imported {} ({}) revision {} as a new archive.",
                         imported->label, imported->archive_uuid, imported->revision)
                  << '\n';
    } else {
        std::cout << arguments.text.format("Imported {} ({}) revision {}.",
                         imported->label, imported->archive_uuid, imported->revision)
                  << '\n';
    }
    return exit_code::passed;
}

} // namespace va::cli
