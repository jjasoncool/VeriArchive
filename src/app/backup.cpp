#include "app/backup.h"

#include "app/local_time.h"
#include "common/time.h"
#include "common/utf8.h"
#include "common/whole_path.h"
#include "core/write_file.h"
#include "platform/file_system.h"
#include "platform/media_enumerator.h"
#include "platform/platform_services.h"

#include <chrono>
#include <system_error>

namespace va::app {

std::optional<std::filesystem::path> backup_folder(const AppContext& context)
{
    if (!context.config.backup_folder) {
        return std::nullopt;
    }
    const auto& folder = *context.config.backup_folder;
    return is_whole_path(folder) ? folder : context.config_file.parent_path() / folder;
}

std::expected<void, IoError> remember_backup_folder(
    AppContext& context, IFileWriter& writer, const std::filesystem::path& folder)
{
    // The file as it is, not the open's config: a repository named with
    // --repository for one command is no pin (decision 0037).
    auto read = read_config(context.config_file);
    if (!read) {
        return std::unexpected(read.error());
    }
    Config config = read->value_or(Config{});
    config.backup_folder = folder;
    std::error_code error;
    std::filesystem::create_directories(context.config_file.parent_path(), error);
    if (auto written = write_file_atomically(writer, context.config_file, config_to_json(config)); !written) {
        return written;
    }
    context.config.backup_folder = folder;
    return {};
}

BackupPlatform::BackupPlatform()
    : files(platform::make_file_system_access()), media(platform::make_media_enumerator())
{
}

BackupServices backup_services(
    const AppContext& context, BackupPlatform& platform, IFileWriter& writer, const std::string& app_version)
{
    return BackupServices{*platform.files, writer, *platform.media, context.repo, context.repository_uuid,
        app_version,
        [](const std::filesystem::path& folder) {
            return platform::archive_root_kind(folder) == platform::RootKind::NetworkShare;
        },
        {}};
}

std::string standing_message(const Text& text, const BackupStanding& standing, const std::filesystem::path& folder)
{
    const auto at = [&](const std::optional<Witness>& witness) {
        return witness && !witness->created.empty() ? local_time(witness->created, text) : text("unknown time");
    };
    switch (standing.standing) {
    case Standing::NoBackup:
        return text.format("There is no backup of this repository in {} yet.", path_to_utf8(folder));
    case Standing::UpToDate:
        return text.format("This repository holds exactly what the backup of {} holds.", at(standing.latest));
    case Standing::BackupNewer:
        if (!standing.takes_repository_uuid.empty()) {
            return text.format("This repository records nothing yet: an update takes the repository that the backup "
                               "of {} holds, whole.",
                at(standing.latest));
        }
        return text.format("The backup of {} is newer than this repository: update from the backup before you "
                           "register, verify or relocate here.",
            at(standing.latest));
    case Standing::ThisNewer:
        return text.format("This repository has recorded more since the backup of {}: back it up.",
            at(standing.latest));
    case Standing::VerificationsSince:
        return text.format("The backup of {} is newer, and this repository recorded {} verifications since the "
                           "backup of {}: an update takes the backup and joins them after it.",
            at(standing.latest), standing.runs_since, at(standing.base));
    case Standing::BothChanged:
        return text.format("Both this repository and the backup of {} recorded something since they were last the "
                           "same: take the backup (this repository is put aside), or replace the backup with this "
                           "repository.",
            at(standing.latest));
    case Standing::OtherRepository:
        return text.format("The backup in {} is of another repository.", path_to_utf8(standing.backup));
    }
    return {};
}

LastBackup last_backup(ArchiveStore& store, const Timestamp& now)
{
    LastBackup last;
    last.base = backup_base(store);
    const auto digest = store.records_digest();
    if (!digest) {
        return last;
    }
    last.records_blake3 = digest->records_blake3;
    if (!last.base) {
        const auto archives = store.archives();
        last.changed = digest->runs > 0 || (archives && !archives->empty());
        last.due = last.changed;
        return last;
    }
    last.runs_since = digest->runs >= last.base->runs ? digest->runs - last.base->runs : 0;
    last.changed = digest->records_blake3 != last.base->records_blake3;
    const auto then = parse_timestamp(last.base->created);
    const auto today = parse_timestamp(now);
    last.due = last.changed && then && today &&
               *today - *then >= std::chrono::days(backup_reminder_days);
    return last;
}

std::string last_backup_line(const Text& text, const LastBackup& last)
{
    if (!last.base) {
        return text("Never backed up.");
    }
    if (last.runs_since == 0 && !last.changed) {
        return text.format("Last backup: {}; nothing recorded since.", local_time(last.base->created, text));
    }
    return text.format("Last backup: {}; {} verifications since.", local_time(last.base->created, text),
        last.runs_since);
}

std::expected<void, IoError> record_taken_repository(
    AppContext& context, IFileWriter& writer, const std::string& repository_uuid)
{
    const auto before = context.repository_uuid;
    context.repository_uuid = repository_uuid;
    auto read = read_config(context.config_file);
    if (!read) {
        return std::unexpected(read.error());
    }
    if (!*read || (*read)->last_repository_uuid != before) {
        return {};
    }
    Config config = **read;
    config.last_repository_uuid = repository_uuid;
    context.config.last_repository_uuid = repository_uuid;
    return write_file_atomically(writer, context.config_file, config_to_json(config));
}

std::string records_check_code_line(const Text& text, const std::string& records_blake3)
{
    return text.format("Records check code: {}", records_check_code(records_blake3));
}

std::expected<std::size_t, IoError> copy_witnesses(
    BackupServices& services, const std::filesystem::path& from, const std::filesystem::path& to)
{
    const auto source = backup_of(from, services.repository_uuid);
    const auto target = backup_of(to, services.repository_uuid) / "witnesses";
    const auto found = read_witnesses(services.files, source);
    if (found.witnesses.empty()) {
        return 0;
    }
    if (auto made = services.writer.create_directories(target); !made) {
        return std::unexpected(made.error());
    }
    std::size_t copied = 0;
    for (const auto& [path, witness] : found.witnesses) {
        const auto written = write_new_file_atomically(services.writer, target / path.filename(), witness_json(witness));
        if (written) {
            ++copied;
        } else if (written.error().kind != IoErrorKind::AlreadyExists) {
            return std::unexpected(written.error());
        }
    }
    return copied;
}

std::expected<WitnessesCheck, IoError> check_witnesses(
    BackupServices& services, ArchiveStore& store, const std::filesystem::path& folder)
{
    WitnessesCheck check;
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error)) {
        return check;
    }
    check.reached = true;
    const auto found = read_witnesses(services.files, backup_of(folder, services.repository_uuid));
    check.witnesses = found.witnesses.size();
    for (const auto& [path, witness] : found.witnesses) {
        check.latest = std::max(check.latest, witness.created);
        const auto held = holds_witness(store, services.files, services.layout, services.repository_uuid, witness);
        if (!held) {
            return std::unexpected(held.error());
        }
        if (held->kind != WitnessDifference::Kind::Held) {
            check.differences.push_back(witness_difference_message(witness, *held));
        }
    }
    for (const auto& unreadable : found.unreadable) {
        check.differences.push_back(path_to_utf8(unreadable) + " is no witness");
    }
    return check;
}

} // namespace va::app
