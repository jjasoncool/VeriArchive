#pragma once
// Decisions 0059 and 0060 for the command line and the window: the backup
// folder that the config file remembers, the platform services of a backup or
// an update, the words for where the repository stands, the reminder, and
// the check of the witnesses.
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

} // namespace va::app
