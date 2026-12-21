#pragma once
// Decisions 0059 to 0061 for the command line and the window: the backup
// folder that the config file remembers, the platform services of a backup or
// an update, the words for where the repository stands, the reminder, the
// check of the witnesses, and the repository that an update takes whole.
#include "app/app_context.h"
#include "app/text.h"
#include "core/engine/repository_backup.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace va::app {

// The backup folder that the config file names, read against the config
// file's folder where it is relative (decision 0019); none before one is chosen.
std::optional<std::filesystem::path> backup_folder(const AppContext& context);
// Records `folder` as the backup folder in the config file.
std::expected<void, IoError> remember_backup_folder(
    AppContext& context, IFileWriter& writer, const std::filesystem::path& folder);

// The platform's file access and media enumerator that BackupServices refers
// to, kept alive as long as the services are used.
struct BackupPlatform {
    std::unique_ptr<IFileSystemAccess> files;
    std::unique_ptr<IMediaEnumerator> media;
    BackupPlatform();
};
BackupServices backup_services(
    const AppContext& context, BackupPlatform& platform, IFileWriter& writer, const std::string& app_version);

// Where the repository stands against its backup in `folder`, said in one
// sentence (decision 0060, point 1).
std::string standing_message(const Text& text, const BackupStanding& standing, const std::filesystem::path& folder);

// Decision 0059, point 7: when the repository was last backed up (or updated
// from its backup), what it recorded since, and whether Archives reminds to
// back it up: never backed up while it records an archive, or something
// recorded since a backup 30 days old or more.
struct LastBackup {
    std::optional<BackupBase> base;
    std::string records_blake3;     // the repository's records now (records_check_code)
    std::uint64_t runs_since = 0;   // verifications since
    bool changed = false;           // anything recorded since
    bool due = false;
};
inline constexpr int backup_reminder_days = 30;
LastBackup last_backup(ArchiveStore& store, const Timestamp& now);
// "Last backup: <local time>, N verifications since", or "Never backed up".
std::string last_backup_line(const Text& text, const LastBackup& last);

// Decision 0059, point 6: copies the witnesses of the repository's backup in
// `from` into its backup in `to` (copied, never moved, none replaced); the
// number copied.
std::expected<std::size_t, IoError> copy_witnesses(
    BackupServices& services, const std::filesystem::path& from, const std::filesystem::path& to);

// Decision 0059, point 5: the witnesses in the backup folder checked against
// the repository: History, `repo verify-history`, and the window as it starts.
struct WitnessesCheck {
    bool reached = false;            // the backup folder could be read
    std::size_t witnesses = 0;
    Timestamp latest;                // when the latest was written
    std::vector<std::string> differences;   // sentences, one for each witness not held
};
std::expected<WitnessesCheck, IoError> check_witnesses(
    BackupServices& services, ArchiveStore& store, const std::filesystem::path& folder);

// Decision 0061: after an update in which this repository, recording
// nothing yet, took another repository whole (UpdateOutcome::repository_uuid),
// `context` names that repository, and the config file's record of the pinned
// repository's uuid too, where it named the one replaced: the next open then
// does not warn that it changed.
std::expected<void, IoError> record_taken_repository(
    AppContext& context, IFileWriter& writer, const std::string& repository_uuid);

// "Records check code: 1a2b 3c4d 5e6f 7a8b".
std::string records_check_code_line(const Text& text, const std::string& records_blake3);

} // namespace va::app
