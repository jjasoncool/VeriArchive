#pragma once
// The repository's backup and its witnesses (decision 0059), and two computers
// that take turns through it (decision 0060): where a repository stands
// against its backup, and its update from the backup, forward only.
//
// A backup is `<backup folder>/VeriArchive backup <first 8 of repository_uuid>/`
// holding `data/` (a complete repository), `config.json` (the config file in
// use) and `witnesses/` (one witness for every backup, never removed). Nothing
// of an archive is read or copied (R-01).
#include "core/engine/compare_archives.h"
#include "core/interfaces.h"
#include "core/repository/archive_store.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace va {

// Decision 0059, point 4: what one backup recorded of the repository.
struct Witness {
    std::string repository_uuid;
    Timestamp created;              // when the backup was made (UTC)
    std::string app_version;
    RecordsDigest records;
};

// The witness as its file holds it: one line of canonical JSON (§B4.2), its
// keys in alphabetical order, then '\n'.
std::string witness_json(const Witness& witness);
// A witness file's content; nothing where it is no witness of version 1.
std::optional<Witness> parse_witness(std::string_view text);

// The folder that holds the repository's backup in `backup_folder`.
std::filesystem::path backup_of(const std::filesystem::path& backup_folder, const std::string& repository_uuid);

// The witnesses of a backup (its `witnesses/` folder), oldest first by
// name, and the files there that are no witness.
struct WitnessFiles {
    std::vector<std::pair<std::filesystem::path, Witness>> witnesses;
    std::vector<std::filesystem::path> unreadable;
};
WitnessFiles read_witnesses(IFileSystemAccess& files, const std::filesystem::path& backup);

// What a witness records that the repository does not hold (decision 0059,
// point 5); Held where it holds all of it.
struct WitnessDifference {
    enum class Kind {
        Held,
        OtherRepository,       // another repository_uuid
        FewerVerifications,    // fewer verifications than the witness: an older copy, or history lost
        VerificationChanged,   // a verification the witness records is not held as it was (`detail`: its run)
        ItemsChanged,          // the items of those verifications differ
        ManifestMissing,       // a revision the witness lists is not recorded, or its manifest is gone (`detail`)
        ManifestChanged,       // it is recorded with other hashes, or its manifest has other bytes (`detail`)
    };
    Kind kind = Kind::Held;
    std::string detail;
};
std::expected<WitnessDifference, IoError> holds_witness(ArchiveStore& store, IFileSystemAccess& repository_files,
    const RepositoryLayout& layout, const std::string& repository_uuid, const Witness& witness);
// The sentence that says it, naming the witness by when it was written.
std::string witness_difference_message(const Witness& witness, const WitnessDifference& difference);

// The BLAKE3 of a manifest file's line 1 (without its '\n') and of the rest,
// as a revision's record holds them (header_blake3, body_blake3).
std::expected<std::pair<std::string, std::string>, IoError> manifest_file_hashes(
    IFileSystemAccess& files, const std::filesystem::path& manifest);

// What a backup and an update read and write.
struct BackupServices {
    IFileSystemAccess& files;        // reads RepositoryRoot and the backup folder
    IFileWriter& writer;             // writes into them
    IMediaEnumerator& media;
    RepositoryLayout layout;         // the repository's
    std::string repository_uuid;
    std::string app_version;
    // Whether a folder is on a network share (decision 0029); unset: none is.
    std::function<bool(const std::filesystem::path&)> on_network = {};
    // The clock, UTC (tests give their own); unset: current_timestamp.
    std::function<Timestamp()> now = {};
};

// Why the backup folder may not be used (decision 0059, point 2), or nothing
// where it may: inside RepositoryRoot; on the physical device that holds the
// repository; on a physical device that holds the root of a registered
// archive, retired ones included, as identity matching finds them on the
// volumes attached now; or on a device that cannot be told. A network folder
// is allowed.
std::optional<std::string> backup_folder_refused(
    BackupServices& services, ArchiveStore& store, const std::filesystem::path& folder);

struct BackupRequest {
    std::filesystem::path folder;                       // the backup folder
    std::optional<std::filesystem::path> config_file;   // copied as config.json where it exists
    bool replace = false;                               // replace a backup that the repository does not hold
};

struct BackupOutcome {
    std::filesystem::path backup;    // backup_of(folder, repository_uuid)
    std::filesystem::path witness;   // the witness file written
    Witness written;
    std::uint64_t manifests = 0;
    std::uint64_t bytes = 0;         // the manifests' bytes copied
    std::vector<std::string> replaced;  // what differed, where `replace` replaced it anyway
};

struct BackupFailure {
    enum class Kind {
        Refused,        // the folder may not be used, or there is nothing to do
        Unfinished,     // an operation is unfinished (`details`: which)
        Unsound,        // the repository (or the backup an update takes) is not sound
        Differs,        // the repository does not hold the backup or a witness (`details`)
        NewRevisions,   // an update would take revisions that were not named (decision 0060)
        Failed,         // an error, such as one of the disk
        Cancelled,
    };
    Kind kind = Kind::Failed;
    std::string message;
    std::vector<std::string> details;
};

// Decision 0059: backs the repository up into `request.folder`, as a job:
// progress counts the manifests' bytes copied; a cancel leaves the previous
// backup as it was. Records in the repository's settings (backup:base) what
// the backup holds.
std::expected<BackupOutcome, BackupFailure> back_up_repository(
    BackupServices& services, const BackupRequest& request, CancelToken& cancel, IProgressSink& progress);

// Decision 0060, point 1: where the repository stands against its backup.
enum class Standing {
    NoBackup,             // the folder holds no backup of this repository (or cannot be read)
    UpToDate,             // the repository holds exactly what the backup holds
    BackupNewer,          // the repository holds exactly what an earlier witness recorded
    ThisNewer,            // the repository holds the backup and more: a backup is due
    VerificationsSince,   // verifications only since an earlier witness, while the backup is newer
    BothChanged,          // anything else on both sides
    OtherRepository,      // the backup is of another repository
};

struct BackupStanding {
    Standing standing = Standing::NoBackup;
    std::filesystem::path backup;
    std::optional<Witness> latest;   // what the backup holds now
    std::optional<Witness> base;     // the witness the repository stands on (BackupNewer, VerificationsSince)
    RecordsDigest here;              // the repository's records
    std::uint64_t runs_since = 0;    // this repository's verifications since its base (VerificationsSince, ThisNewer)
    // Decision 0061: where this repository records nothing yet and the backup
    // folder holds one backup of another repository, that repository's uuid:
    // the update takes it whole (BackupNewer), as `git pull` into a repository
    // just made takes the remote's history.
    std::string takes_repository_uuid;
};

// Reads only: the repository through `store`, the backup in `folder`.
std::expected<BackupStanding, BackupFailure> backup_standing(BackupServices& services, ArchiveStore& store,
    const std::filesystem::path& folder);

// The repository's base (backup:base): what it held when it was last backed
// up or updated from its backup, and when; nothing where it never was.
struct BackupBase {
    Timestamp created;
    std::string folder;
    std::uint64_t runs = 0;
    std::uint64_t evidence = 0;
    std::string records_blake3;
};
std::optional<BackupBase> backup_base(ArchiveStore& store);

// Decision 0060, point 2: what an update would take from the backup.
struct IncomingRun {
    VerifyRunRecord run;
    std::string label;
};
struct IncomingRevision {
    Uuid archive_uuid;
    std::string label;
    std::uint32_t revision = 0;
    bool new_archive = false;                    // the repository does not hold the archive
    std::optional<ArchiveComparison> difference; // against the newest revision the repository records
    std::string unlisted;                        // why the difference cannot be listed
};
struct UpdatePlan {
    BackupStanding standing;
    std::vector<IncomingRun> runs;
    std::vector<IncomingRevision> revisions;
    std::vector<std::string> archives_added;     // labels
    std::vector<std::string> archives_retired;   // labels
    std::vector<IncomingRun> joined;              // this repository's verifications joined after (point 3)
    std::uint64_t smart_reads_replaced = 0;       // this repository's SMART reads since its base
};

struct UpdateRequest {
    std::filesystem::path folder;    // the backup folder
    bool newer_revisions = false;    // take the revisions the backup adds (decision 0058's rule)
    bool take_backup = false;        // take the backup where both changed, putting this repository aside
};

struct UpdateOutcome {
    bool updated = false;                    // false: nothing to take (up to date, or this repository is newer)
    UpdatePlan plan;
    std::filesystem::path set_aside;         // the repository as it was, kept beside it
    std::vector<VerifyRunRecord> joined;     // as recorded anew: their saved reports name older hashes
    std::string repository_uuid;             // the repository's after the update: the backup's (decision 0061)
};

// What an update would do, reading only.
std::expected<UpdatePlan, BackupFailure> plan_update(BackupServices& services, const UpdateRequest& request);

// Decision 0060: updates the repository from its backup. Every store of the
// repository must be closed: RepositoryRoot is replaced by the backup's copy,
// and the repository as it was is renamed beside it
// (<RepositoryRoot>.before-update-<UTC>); only the latest such copy is kept.
std::expected<UpdateOutcome, BackupFailure> update_from_backup(
    BackupServices& services, const UpdateRequest& request, CancelToken& cancel, IProgressSink& progress);

// A repository's records (records_blake3) as people compare them on two
// computers: the first 16 hexadecimal digits, in four groups of four. Two
// repositories that show the same hold the same records (decision 0061).
std::string records_check_code(const std::string& records_blake3);

} // namespace va
