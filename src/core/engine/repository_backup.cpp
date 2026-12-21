#include "core/engine/repository_backup.h"

#include "common/canonical_json.h"
#include "common/time.h"
#include "common/utf8.h"
#include "common/whole_path.h"
#include "core/engine/archive_status.h"
#include "core/engine/attached.h"
#include "core/engine/candidates.h"
#include "core/engine/recorded_manifest.h"
#include "core/engine/transfer.h"
#include "core/hash/hashers.h"
#include "core/manifest/manifest_writer.h"
#include "core/write_file.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <system_error>
#include <thread>

namespace va {
namespace {

constexpr const char* witness_format = "veriarchive-witness";
constexpr const char* base_key = "backup:base";

std::unexpected<BackupFailure> fail(BackupFailure::Kind kind, std::string message, std::vector<std::string> details = {})
{
    return std::unexpected(BackupFailure{kind, std::move(message), std::move(details)});
}

std::unexpected<BackupFailure> failed(const std::string& message)
{
    return fail(BackupFailure::Kind::Failed, message);
}

Timestamp now_of(const BackupServices& services)
{
    return services.now ? services.now() : current_timestamp();
}

// "2026-12-18T05:01:00Z" as a part of a file name: "20261218T050100Z".
std::string compact(const Timestamp& time)
{
    std::string name;
    for (const char c : time) {
        if (c != '-' && c != ':') {
            name.push_back(c);
        }
    }
    return name;
}

bool present(const std::filesystem::path& path)
{
    std::error_code error;
    return std::filesystem::exists(path, error);
}

void remove_tree(const std::filesystem::path& path)
{
    std::error_code error;
    std::filesystem::remove_all(path, error);
}

// The repository_uuid that `root`'s repository.json gives, if any.
std::optional<std::string> repository_uuid_at(IFileSystemAccess& files, const std::filesystem::path& root)
{
    const auto text = read_whole_file(files, root / "repository.json");
    if (!text) {
        return std::nullopt;
    }
    const auto document = nlohmann::json::parse(*text, nullptr, false);
    if (!document.is_object() || !document.contains("repository_uuid") || !document["repository_uuid"].is_string()) {
        return std::nullopt;
    }
    return document["repository_uuid"].get<std::string>();
}

// The name a backup's folder starts with (backup_of).
constexpr std::string_view backup_folder_prefix = "VeriArchive backup ";

// The repository a backup holds: `data/`, or `data.old/` where a backup
// stopped between its two renames and left only that.
std::optional<std::filesystem::path> backup_data(const std::filesystem::path& backup)
{
    if (present(backup / "data" / "repository.json")) {
        return backup / "data";
    }
    if (present(backup / "data.old" / "repository.json")) {
        return backup / "data.old";
    }
    return std::nullopt;
}

// The backups in `folder`, of any repository, by name.
std::vector<std::filesystem::path> backups_in(IFileSystemAccess& files, const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> found;
    const auto entries = files.list(folder);
    if (!entries) {
        return found;
    }
    for (const auto& entry : *entries) {
        const auto backup = folder / entry.native_name;
        if (entry.type == EntryType::Directory && path_to_utf8(entry.native_name).starts_with(backup_folder_prefix) &&
            backup_data(backup)) {
            found.push_back(backup);
        }
    }
    std::ranges::sort(found);
    return found;
}

// Decision 0061: whether the repository records nothing yet, as one just
// made: no archive, revision, verification or media evidence.
bool records_nothing(ArchiveStore& store, const RecordsDigest& records)
{
    if (records.runs > 0 || records.evidence > 0 || !records.manifests.empty()) {
        return false;
    }
    const auto archives = store.archives();
    return archives && archives->empty();
}

std::string label_of(ArchiveStore& store, const Uuid& archive_uuid)
{
    if (const auto record = store.find_archive(archive_uuid); record && *record && !(*record)->label.empty()) {
        return (*record)->label;
    }
    return archive_uuid.substr(0, 8);
}

// The operations that Jobs lists as unfinished (read_unfinished_operations),
// as people name them: every registration's plan and relocation's record,
// and every verification that can still be resumed. A verification that a
// later one of its archive superseded, or that can never be resumed (its
// archive has another revision now, or is retired with its manifest lost),
// keeps its record (decision 0022) but is not listed: nothing can finish or
// abandon it, so it never keeps a backup or an update off.
std::expected<std::vector<std::string>, IoError> unfinished_operations(ArchiveStore& store, BackupServices& services)
{
    std::vector<std::string> named;
    const auto registrations = store.pending_registrations();
    if (!registrations) {
        return std::unexpected(registrations.error());
    }
    for (const auto& registration : *registrations) {
        named.push_back("an unfinished registration of " + label_of(store, registration.archive_uuid));
    }
    const auto verifications =
        store.unfinished_verifications(std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    if (!verifications) {
        return std::unexpected(verifications.error());
    }
    std::map<Uuid, bool> manifest_lost;
    for (const auto& verification : *verifications) {
        if (verification.archive_retired) {
            auto lost = manifest_lost.find(verification.archive_uuid);
            if (lost == manifest_lost.end()) {
                const auto archive = store.find_archive(verification.archive_uuid);
                if (!archive) {
                    return std::unexpected(archive.error());
                }
                bool judged_lost = false;
                if (*archive) {
                    const auto judged = retired_with_manifest_lost(store, services.files, services.layout, **archive);
                    if (!judged) {
                        return std::unexpected(judged.error());
                    }
                    judged_lost = *judged;
                }
                lost = manifest_lost.emplace(verification.archive_uuid, judged_lost).first;
            }
            if (lost->second) {
                continue;
            }
        }
        named.push_back("an unfinished verification of " + label_of(store, verification.archive_uuid) + " (run " +
                        verification.run_id + ")");
    }
    const auto relocations = store.unfinished_relocations();
    if (!relocations) {
        return std::unexpected(relocations.error());
    }
    for (const auto& relocation : *relocations) {
        named.push_back("an unfinished relocation of " + label_of(store, relocation.archive_uuid));
    }
    return named;
}

// The witness of the latest backup that records `records`, or one made of
// the digest alone (no time) where none does.
Witness witness_for(const std::string& repository_uuid, const RecordsDigest& records, const WitnessFiles& files)
{
    for (auto it = files.witnesses.rbegin(); it != files.witnesses.rend(); ++it) {
        if (it->second.records.records_blake3 == records.records_blake3) {
            return it->second;
        }
    }
    return Witness{repository_uuid, "", "", records};
}

// Copies the file `from` to `to`, its folder made first.
std::expected<void, IoError> copy_one(BackupServices& services, const std::filesystem::path& from,
    const std::filesystem::path& to)
{
    if (auto made = services.writer.create_directories(to.parent_path()); !made) {
        return made;
    }
    return copy_file(services.files, services.writer, from, to);
}

// Tells `progress` what a step that counts nothing does now, such as a check:
// no bytes, and the sentence as current_item.
void say_step(IProgressSink& progress, const char* step)
{
    progress.on_progress(Progress{0, 0, 0, 0, step});
}

// A copy of the repository at `source` (its database through `store`, which
// is the database at source) into `destination`, a new folder: the database
// as of one moment, repository.json, every recorded manifest (checked against
// its record), keys, and the empty folders of a repository. Progress counts
// the bytes of the database and the manifests copied, then says that the copy
// is checked.
std::expected<RecordsDigest, BackupFailure> copy_repository(BackupServices& services, ArchiveStore& store,
    const RepositoryLayout& source, const std::filesystem::path& destination, const std::string& repository_uuid,
    std::string_view journal_mode, CancelToken& cancel, IProgressSink& progress, std::uint64_t* bytes_copied)
{
    remove_tree(destination);
    const RepositoryLayout target{destination};
    // The copy's database is closed before the copy goes: Windows removes no
    // file that is open.
    std::optional<ArchiveStore> copy;
    const auto abandon = [&](BackupFailure::Kind kind, std::string message) {
        copy.reset();
        remove_tree(destination);
        return fail(kind, std::move(message));
    };
    for (const auto& folder : {target.manifests(), target.keys(), target.logs(), target.cache()}) {
        if (auto made = services.writer.create_directories(folder); !made) {
            return abandon(BackupFailure::Kind::Failed,
                "cannot make " + path_to_utf8(folder) + ": " + made.error().message);
        }
    }
    // What there is to copy: the database, then the manifests.
    std::uint64_t manifest_bytes = 0;
    {
        std::error_code error;
        for (auto entry = std::filesystem::recursive_directory_iterator(source.manifests(), error);
             !error && entry != std::filesystem::recursive_directory_iterator(); entry.increment(error)) {
            std::error_code size_error;
            if (entry->is_regular_file(size_error)) {
                manifest_bytes += entry->file_size(size_error);
            }
        }
    }
    Progress copied{0, manifest_bytes, 0, 0, ""};
    {
        std::error_code error;
        copied.bytes_total += std::filesystem::file_size(source.database(), error);
    }
    progress.on_progress(copied);
    const auto database_copied = store.copy_database_to(target.database(), journal_mode,
        [&](std::uint64_t bytes, std::uint64_t size) {
            if (cancel.cancelled()) {
                return false;
            }
            copied.bytes_done = bytes;
            copied.bytes_total = size + manifest_bytes;
            progress.on_progress(copied);
            return true;
        });
    if (!database_copied) {
        if (database_copied.error().kind == IoErrorKind::Cancelled) {
            return abandon(BackupFailure::Kind::Cancelled, "stopped; nothing was replaced");
        }
        return abandon(BackupFailure::Kind::Failed, "cannot copy the database: " + database_copied.error().message);
    }
    if (auto copied = copy_one(services, source.root / "repository.json", destination / "repository.json"); !copied) {
        return abandon(BackupFailure::Kind::Failed, "cannot copy repository.json: " + copied.error().message);
    }
    // What the copy records is what is copied: a manifest named after the
    // database was copied is no revision of the copy.
    if (auto opened = ArchiveStore::open_read_only(target)) {
        copy.emplace(std::move(*opened));
    } else {
        return abandon(BackupFailure::Kind::Failed, "cannot read the copy of the database: " + opened.error().message);
    }
    auto digest = copy->records_digest();
    if (!digest) {
        return abandon(BackupFailure::Kind::Failed, "cannot read the copy of the database: " + digest.error().message);
    }
    const auto database_bytes = copied.bytes_done;
    copied.items_total = digest->manifests.size();
    progress.on_progress(copied);
    for (const auto& manifest : digest->manifests) {
        if (cancel.cancelled()) {
            return abandon(BackupFailure::Kind::Cancelled, "stopped; nothing was replaced");
        }
        const auto from = manifest_path(source.manifests(), manifest.archive_uuid, manifest.revision);
        const auto to = manifest_path(target.manifests(), manifest.archive_uuid, manifest.revision);
        const auto named = "the manifest of revision " + std::to_string(manifest.revision) + " of " +
                           label_of(*copy, manifest.archive_uuid);
        if (auto done = copy_one(services, from, to); !done) {
            return abandon(done.error().kind == IoErrorKind::NotFound ? BackupFailure::Kind::Unsound
                                                                     : BackupFailure::Kind::Failed,
                "cannot copy " + named + ": " + done.error().message);
        }
        const auto hashes = manifest_file_hashes(services.files, to);
        if (!hashes || hashes->first != manifest.header_blake3 || hashes->second != manifest.body_blake3) {
            return abandon(BackupFailure::Kind::Unsound,
                named + " does not have the bytes recorded for it (R-14); nothing was replaced");
        }
        std::error_code error;
        copied.bytes_done += std::filesystem::file_size(to, error);
        ++copied.items_done;
        copied.current_item = path_to_utf8(to.filename());
        progress.on_progress(copied);
    }
    if (const auto keys = services.files.list(source.keys())) {
        for (const auto& key : *keys) {
            if (key.type == EntryType::File) {
                if (auto done = copy_one(services, source.keys() / key.native_name, target.keys() / key.native_name);
                    !done) {
                    return abandon(BackupFailure::Kind::Failed,
                        "cannot copy " + path_to_utf8(key.native_name) + ": " + done.error().message);
                }
            }
        }
    }
    const auto manifests_copied = copied.bytes_done - database_bytes;
    // The bar full before the check, which counts nothing.
    copied.bytes_done = std::max(copied.bytes_done, copied.bytes_total);
    progress.on_progress(copied);
    say_step(progress, "Checking the copy of the repository...");
    const auto intact = copy->intact();
    const auto chain = copy->check_history(repository_uuid);
    if (!intact || !*intact || !chain || chain->first_broken_run) {
        return abandon(BackupFailure::Kind::Unsound, "the copy of the database is not sound; nothing was replaced");
    }
    if (bytes_copied) {
        *bytes_copied = manifests_copied;
    }
    return std::move(*digest);
}

std::expected<void, BackupFailure> repository_sound(ArchiveStore& store, const std::string& repository_uuid,
    const std::filesystem::path& root)
{
    const auto where = path_to_utf8(root);
    const auto intact = store.intact();
    if (!intact) {
        return failed("cannot check the database of " + where + ": " + intact.error().message);
    }
    if (!*intact) {
        return fail(BackupFailure::Kind::Unsound,
            "the database of " + where + " is damaged (SQLite's integrity check fails); nothing was replaced");
    }
    const auto chain = store.check_history(repository_uuid);
    if (!chain) {
        return failed("cannot check the history chain of " + where + ": " + chain.error().message);
    }
    if (chain->first_broken_run) {
        return fail(BackupFailure::Kind::Unsound, "the history chain of " + where + " is broken at run " +
                                                      *chain->first_broken_run + "; nothing was replaced");
    }
    return {};
}

std::string base_json(const Witness& witness, const std::filesystem::path& folder)
{
    return nlohmann::json{{"created", witness.created}, {"folder", path_to_utf8(folder)},
        {"runs", witness.records.runs}, {"evidence", witness.records.evidence},
        {"records_blake3", witness.records.records_blake3}}
        .dump();
}

} // namespace

std::string witness_json(const Witness& witness)
{
    std::string manifests = "[";
    for (const auto& manifest : witness.records.manifests) {
        canonical_json::ObjectWriter object;
        object.add_string("archive_uuid", manifest.archive_uuid)
            .add_string("body_blake3", manifest.body_blake3)
            .add_string("header_blake3", manifest.header_blake3)
            .add_unsigned("revision", manifest.revision);
        manifests += (manifests.size() > 1 ? "," : "") + object.str();
    }
    manifests += "]";
    canonical_json::ObjectWriter object;
    object.add_string("app_version", witness.app_version)
        .add_string("created", witness.created)
        .add_unsigned("evidence", witness.records.evidence)
        .add_string("format", witness_format)
        .add_string("items_blake3", witness.records.items_blake3)
        .add_string("last_row_hash", witness.records.last_row_hash)
        .add_raw("manifests", manifests)
        .add_string("records_blake3", witness.records.records_blake3)
        .add_string("repository_uuid", witness.repository_uuid)
        .add_unsigned("runs", witness.records.runs)
        .add_unsigned("version", 1);
    return object.str() + "\n";
}

std::optional<Witness> parse_witness(std::string_view text)
{
    const auto document = nlohmann::json::parse(text, nullptr, false);
    if (!document.is_object() || document.value("format", std::string()) != witness_format ||
        !document.contains("version") || !document["version"].is_number_unsigned() ||
        document["version"].get<std::uint64_t>() != 1) {
        return std::nullopt;
    }
    const auto text_of = [&](const char* key) -> std::optional<std::string> {
        if (!document.contains(key) || !document[key].is_string()) {
            return std::nullopt;
        }
        return document[key].get<std::string>();
    };
    const auto number_of = [&](const char* key) -> std::optional<std::uint64_t> {
        if (!document.contains(key) || !document[key].is_number_unsigned()) {
            return std::nullopt;
        }
        return document[key].get<std::uint64_t>();
    };
    Witness witness;
    const auto uuid = text_of("repository_uuid");
    const auto created = text_of("created");
    const auto version = text_of("app_version");
    const auto last = text_of("last_row_hash");
    const auto items = text_of("items_blake3");
    const auto records = text_of("records_blake3");
    const auto runs = number_of("runs");
    const auto evidence = number_of("evidence");
    if (!uuid || !created || !version || !last || !items || !records || !runs || !evidence ||
        !document.contains("manifests") || !document["manifests"].is_array()) {
        return std::nullopt;
    }
    witness.repository_uuid = *uuid;
    witness.created = *created;
    witness.app_version = *version;
    witness.records.last_row_hash = *last;
    witness.records.items_blake3 = *items;
    witness.records.records_blake3 = *records;
    witness.records.runs = *runs;
    witness.records.evidence = *evidence;
    for (const auto& manifest : document["manifests"]) {
        if (!manifest.is_object() || !manifest.contains("archive_uuid") || !manifest["archive_uuid"].is_string() ||
            !manifest.contains("revision") || !manifest["revision"].is_number_unsigned() ||
            !manifest.contains("header_blake3") || !manifest["header_blake3"].is_string() ||
            !manifest.contains("body_blake3") || !manifest["body_blake3"].is_string()) {
            return std::nullopt;
        }
        witness.records.manifests.push_back({manifest["archive_uuid"].get<std::string>(),
            manifest["revision"].get<std::uint32_t>(), manifest["header_blake3"].get<std::string>(),
            manifest["body_blake3"].get<std::string>()});
    }
    return witness;
}

std::filesystem::path backup_of(const std::filesystem::path& backup_folder, const std::string& repository_uuid)
{
    return backup_folder / path_from_utf8("VeriArchive backup " + repository_uuid.substr(0, 8));
}

WitnessFiles read_witnesses(IFileSystemAccess& files, const std::filesystem::path& backup)
{
    WitnessFiles found;
    const auto folder = backup / "witnesses";
    const auto listing = files.list(folder);
    if (!listing) {
        return found;
    }
    std::vector<std::filesystem::path> names;
    for (const auto& entry : *listing) {
        if (entry.type == EntryType::File && entry.native_name.extension() == ".json") {
            names.push_back(entry.native_name);
        }
    }
    std::sort(names.begin(), names.end());
    for (const auto& name : names) {
        const auto text = read_whole_file(files, folder / name);
        auto witness = text ? parse_witness(*text) : std::nullopt;
        if (witness) {
            found.witnesses.emplace_back(folder / name, std::move(*witness));
        } else {
            found.unreadable.push_back(folder / name);
        }
    }
    return found;
}

std::expected<std::pair<std::string, std::string>, IoError> manifest_file_hashes(
    IFileSystemAccess& files, const std::filesystem::path& manifest)
{
    auto source = files.open(manifest, ReadOptions{false, true});
    if (!source) {
        return std::unexpected(source.error());
    }
    Blake3Hasher header;
    Blake3Hasher body;
    bool in_body = false;
    std::vector<std::byte> buffer(1 << 20);
    for (std::uint64_t offset = 0;;) {
        const auto count = (*source)->read(offset, buffer);
        if (!count) {
            return std::unexpected(count.error());
        }
        if (*count == 0) {
            break;
        }
        std::span<const std::byte> chunk(buffer.data(), *count);
        if (!in_body) {
            const auto newline = std::find(chunk.begin(), chunk.end(), std::byte{'\n'});
            header.update(chunk.first(static_cast<std::size_t>(newline - chunk.begin())));
            if (newline != chunk.end()) {
                in_body = true;
                chunk = chunk.subspan(static_cast<std::size_t>(newline - chunk.begin()) + 1);
            } else {
                chunk = {};
            }
        }
        if (in_body) {
            body.update(chunk);
        }
        offset += *count;
    }
    return std::pair{header.finish_hex(), body.finish_hex()};
}

std::expected<WitnessDifference, IoError> holds_witness(ArchiveStore& store, IFileSystemAccess& repository_files,
    const RepositoryLayout& layout, const std::string& repository_uuid, const Witness& witness)
{
    using Kind = WitnessDifference::Kind;
    if (witness.repository_uuid != repository_uuid) {
        return WitnessDifference{Kind::OtherRepository, witness.repository_uuid};
    }
    const auto runs = store.all_verify_runs();
    if (!runs) {
        return std::unexpected(runs.error());
    }
    if (runs->size() < witness.records.runs) {
        return WitnessDifference{Kind::FewerVerifications, std::to_string(runs->size())};
    }
    if (witness.records.runs > 0) {
        const auto& last = (*runs)[witness.records.runs - 1];
        if (last.row_hash != witness.records.last_row_hash) {
            return WitnessDifference{Kind::VerificationChanged, last.run_id};
        }
        const auto chain = store.check_history(repository_uuid);
        if (!chain) {
            return std::unexpected(chain.error());
        }
        if (chain->first_broken_run) {
            const auto broken = std::find_if(runs->begin(), runs->end(),
                [&](const VerifyRunRecord& run) { return run.run_id == *chain->first_broken_run; });
            if (broken - runs->begin() < static_cast<std::ptrdiff_t>(witness.records.runs)) {
                return WitnessDifference{Kind::VerificationChanged, *chain->first_broken_run};
            }
        }
    }
    const auto digest = store.records_digest(witness.records.runs);
    if (!digest) {
        return std::unexpected(digest.error());
    }
    if (digest->items_blake3 != witness.records.items_blake3) {
        return WitnessDifference{Kind::ItemsChanged, ""};
    }
    for (const auto& manifest : witness.records.manifests) {
        const auto named = std::to_string(manifest.revision) + " of " + label_of(store, manifest.archive_uuid);
        const auto recorded = std::find_if(digest->manifests.begin(), digest->manifests.end(),
            [&](const RecordedManifestRef& ref) {
                return ref.archive_uuid == manifest.archive_uuid && ref.revision == manifest.revision;
            });
        if (recorded == digest->manifests.end()) {
            return WitnessDifference{Kind::ManifestMissing, named};
        }
        if (!(*recorded == manifest)) {
            return WitnessDifference{Kind::ManifestChanged, named};
        }
        const auto hashes = manifest_file_hashes(
            repository_files, manifest_path(layout.manifests(), manifest.archive_uuid, manifest.revision));
        if (!hashes) {
            return WitnessDifference{
                hashes.error().kind == IoErrorKind::NotFound ? Kind::ManifestMissing : Kind::ManifestChanged, named};
        }
        if (hashes->first != manifest.header_blake3 || hashes->second != manifest.body_blake3) {
            return WitnessDifference{Kind::ManifestChanged, named};
        }
    }
    return WitnessDifference{};
}

std::string witness_difference_message(const Witness& witness, const WitnessDifference& difference)
{
    using Kind = WitnessDifference::Kind;
    const auto of = "the backup of " + witness.created;
    switch (difference.kind) {
    case Kind::Held:
        return of + " is held";
    case Kind::OtherRepository:
        return of + " is of another repository (" + difference.detail + ")";
    case Kind::FewerVerifications:
        return "this repository holds fewer verifications (" + difference.detail + ") than " + of + " recorded (" +
               std::to_string(witness.records.runs) +
               "): it may be an older copy, or one restored from an older backup, or its history was lost";
    case Kind::VerificationChanged:
        return "run " + difference.detail + ", which " + of + " recorded, is not held as it was then";
    case Kind::ItemsChanged:
        return "the items of the verifications that " + of + " recorded are not held as they were then";
    case Kind::ManifestMissing:
        return "revision " + difference.detail + ", which " + of + " recorded, is missing";
    case Kind::ManifestChanged:
        return "revision " + difference.detail + " is not held as " + of + " recorded it";
    }
    return of;
}

std::optional<std::string> backup_folder_refused(
    BackupServices& services, ArchiveStore& store, const std::filesystem::path& folder)
{
    if (folder.empty() || !is_whole_path(folder)) {
        return "the backup folder must be a whole path, such as \\\\nas\\backup";
    }
    if (path_within(services.layout.root, folder)) {
        return "the backup folder lies inside the repository " + path_to_utf8(services.layout.root);
    }
    // A network folder is never the repository's device or an archive's:
    // neither can be on a network share (decision 0029, §B7.4 step 4).
    if (services.on_network && services.on_network(folder)) {
        return std::nullopt;
    }
    auto existing = folder;
    while (!present(existing) && existing.has_parent_path() && existing.parent_path() != existing) {
        existing = existing.parent_path();
    }
    const auto volume = services.media.volume_for_path(existing);
    if (!volume) {
        return "cannot tell which device holds the backup folder: " + volume.error().message;
    }
    if (const auto repository = services.media.volume_for_path(services.layout.root);
        repository && on_one_device(*volume, *repository)) {
        return "the backup folder is on the physical device that holds the repository: one failure would take "
               "both; choose a folder on another device or a network folder";
    }
    const auto volumes = services.media.volumes();
    const auto pool = load_candidate_pool(store, services.files, services.layout);
    if (volumes && pool) {
        const auto attached = where_attached(*volumes, pool->candidates);
        std::set<std::string> labels;
        for (std::size_t index = 0; index < volumes->size() && index < attached.volumes.size(); ++index) {
            if (!on_one_device(*volume, (*volumes)[index])) {
                continue;
            }
            for (const auto& root : attached.volumes[index]) {
                labels.insert(label_of(store, root.archive_uuid));
            }
        }
        if (!labels.empty()) {
            std::string named;
            for (const auto& label : labels) {
                named += (named.empty() ? "" : ", ") + label;
            }
            return "the backup folder is on a physical device that holds registered archives (" + named +
                   "): a backup never goes onto an archive's disk";
        }
    }
    return std::nullopt;
}

std::optional<BackupBase> backup_base(ArchiveStore& store)
{
    const auto value = store.setting(base_key);
    if (!value || value->empty()) {
        return std::nullopt;
    }
    const auto document = nlohmann::json::parse(*value, nullptr, false);
    if (!document.is_object()) {
        return std::nullopt;
    }
    BackupBase base;
    base.created = document.value("created", std::string());
    base.folder = document.value("folder", std::string());
    base.runs = document.value("runs", std::uint64_t{0});
    base.evidence = document.value("evidence", std::uint64_t{0});
    base.records_blake3 = document.value("records_blake3", std::string());
    if (base.records_blake3.empty()) {
        return std::nullopt;
    }
    return base;
}

std::expected<BackupOutcome, BackupFailure> back_up_repository(
    BackupServices& services, const BackupRequest& request, CancelToken& cancel, IProgressSink& progress)
{
    auto store = ArchiveStore::open(services.layout);
    if (!store) {
        return failed("cannot open the repository's database: " + store.error().message);
    }
    say_step(progress, "Checking the repository...");
    if (const auto refused = backup_folder_refused(services, *store, request.folder)) {
        return fail(BackupFailure::Kind::Refused, *refused);
    }
    // Decision 0061: a repository just made would only add a second
    // repository's backup beside the one that the update of it would take.
    if (const auto records = store->records_digest(); records && records_nothing(*store, *records)) {
        return fail(BackupFailure::Kind::Refused,
            "this repository records nothing yet: there is nothing to back up; to take what another computer backed "
            "up into this folder, update from the backup");
    }
    const auto unfinished = unfinished_operations(*store, services);
    if (!unfinished) {
        return failed("cannot read the unfinished operations: " + unfinished.error().message);
    }
    if (!unfinished->empty()) {
        return fail(BackupFailure::Kind::Unfinished,
            "an operation is unfinished; finish it, or abandon it, before backing up: its saved progress belongs to "
            "this computer",
            *unfinished);
    }
    if (auto sound = repository_sound(*store, services.repository_uuid, services.layout.root); !sound) {
        return std::unexpected(sound.error());
    }
    say_step(progress, "Comparing the repository with the backup and its witnesses...");

    // The backup before it, and every witness, must be held (point 3).
    const auto backup = backup_of(request.folder, services.repository_uuid);
    std::vector<std::string> differences;
    const auto witnesses = read_witnesses(services.files, backup);
    for (const auto& [path, witness] : witnesses.witnesses) {
        const auto held = holds_witness(*store, services.files, services.layout, services.repository_uuid, witness);
        if (!held) {
            return failed("cannot compare with the witness " + path_to_utf8(path) + ": " + held.error().message);
        }
        if (held->kind != WitnessDifference::Kind::Held) {
            differences.push_back(witness_difference_message(witness, *held));
        }
    }
    for (const auto& unreadable : witnesses.unreadable) {
        differences.push_back(path_to_utf8(unreadable) + " is no witness");
    }
    if (const auto previous = backup_data(backup)) {
        const auto there = repository_uuid_at(services.files, *previous);
        if (!there || *there != services.repository_uuid) {
            differences.push_back("the backup in " + path_to_utf8(*previous) + " is of another repository");
        } else if (auto old = ArchiveStore::open_read_only(RepositoryLayout{*previous}); !old) {
            differences.push_back("the backup's database in " + path_to_utf8(*previous) +
                                  " cannot be read: " + old.error().message);
        } else if (const auto digest = old->records_digest(); !digest) {
            differences.push_back("the backup's database in " + path_to_utf8(*previous) +
                                  " cannot be read: " + digest.error().message);
        } else {
            const auto witness = witness_for(services.repository_uuid, *digest, witnesses);
            const auto held = holds_witness(*store, services.files, services.layout, services.repository_uuid, witness);
            if (!held) {
                return failed("cannot compare with the backup: " + held.error().message);
            }
            // Said once: the witness of that backup, where there is one, said
            // it already; without one, the backup is named by its folder.
            auto said = witness_difference_message(
                witness.created.empty()
                    ? Witness{witness.repository_uuid, path_to_utf8(*previous), "", witness.records}
                    : witness,
                *held);
            if (held->kind != WitnessDifference::Kind::Held &&
                std::find(differences.begin(), differences.end(), said) == differences.end()) {
                differences.push_back(std::move(said));
            }
        }
    }
    if (!differences.empty() && !request.replace) {
        return fail(BackupFailure::Kind::Differs,
            "this repository does not hold what the backup in " + path_to_utf8(backup) +
                " holds, so nothing was replaced: it may be another repository, an older copy of this one, or its "
                "records were changed; look, and replace it only where you are sure (`repo backup --replace`)",
            differences);
    }

    BackupOutcome outcome;
    outcome.backup = backup;
    outcome.replaced = differences;
    const auto fresh = backup / "data.new";
    // In the rollback-journal mode: WAL needs a local file system, and a
    // backup folder may be a network folder.
    auto digest = copy_repository(services, *store, services.layout, fresh, services.repository_uuid, "delete",
        cancel, progress, &outcome.bytes);
    if (!digest) {
        return std::unexpected(digest.error());
    }
    outcome.manifests = digest->manifests.size();
    outcome.written = Witness{services.repository_uuid, now_of(services), services.app_version, *digest};

    // The previous backup goes only once the new one is complete.
    {
        std::error_code error;
        const auto data = backup / "data";
        const auto old = backup / "data.old";
        if (present(data)) {
            remove_tree(old);
            std::filesystem::rename(data, old, error);
            if (error) {
                remove_tree(fresh);
                return failed("cannot replace the backup in " + path_to_utf8(data) + ": " + error.message());
            }
        }
        std::filesystem::rename(fresh, data, error);
        if (error) {
            if (present(old) && !present(data)) {
                std::error_code back;
                std::filesystem::rename(old, data, back);
            }
            return failed("cannot name the new backup " + path_to_utf8(data) + ": " + error.message());
        }
        remove_tree(old);
    }
    if (request.config_file && present(*request.config_file)) {
        if (auto copied = copy_one(services, *request.config_file, backup / "config.json"); !copied) {
            return failed("the backup was made, but the config file could not be copied: " + copied.error().message);
        }
    }
    const auto folder = backup / "witnesses";
    if (auto made = services.writer.create_directories(folder); !made) {
        return failed("the backup was made, but its witness could not be written: " + made.error().message);
    }
    const auto text = witness_json(outcome.written);
    for (int attempt = 1;; ++attempt) {
        const auto name = compact(outcome.written.created) + (attempt > 1 ? "-" + std::to_string(attempt) : "") + ".json";
        const auto written = write_new_file_atomically(services.writer, folder / name, text);
        if (written) {
            outcome.witness = folder / name;
            break;
        }
        if (written.error().kind != IoErrorKind::AlreadyExists || attempt >= 100) {
            return failed("the backup was made, but its witness could not be written: " + written.error().message);
        }
    }
    if (auto recorded = store->set_setting(base_key, base_json(outcome.written, request.folder)); !recorded) {
        return failed("the backup was made, but the repository could not record it: " + recorded.error().message);
    }
    return outcome;
}

std::expected<BackupStanding, BackupFailure> backup_standing(BackupServices& services, ArchiveStore& store,
    const std::filesystem::path& folder)
{
    BackupStanding standing;
    standing.backup = backup_of(folder, services.repository_uuid);
    const auto here = store.records_digest();
    if (!here) {
        return failed("cannot read the repository's records: " + here.error().message);
    }
    standing.here = *here;
    const auto data = backup_data(standing.backup);
    if (!data) {
        // Decision 0061: a repository that records nothing yet takes the one
        // backup in the folder, of whichever repository, as `git pull` into a
        // repository just made takes the remote's history. Where the folder
        // holds several, which to take is not guessed.
        const auto found = records_nothing(store, *here) ? backups_in(services.files, folder)
                                                         : std::vector<std::filesystem::path>{};
        if (found.size() != 1) {
            return standing;
        }
        const auto other = backup_data(found.front());
        const auto uuid = other ? repository_uuid_at(services.files, *other) : std::nullopt;
        if (!uuid) {
            return standing;
        }
        auto backup_store = ArchiveStore::open_read_only(RepositoryLayout{*other});
        if (!backup_store) {
            return failed("cannot read the backup's database: " + backup_store.error().message);
        }
        const auto records = backup_store->records_digest();
        if (!records) {
            return failed("cannot read the backup's database: " + records.error().message);
        }
        standing.backup = found.front();
        standing.takes_repository_uuid = *uuid;
        standing.latest = witness_for(*uuid, *records, read_witnesses(services.files, standing.backup));
        standing.standing = Standing::BackupNewer;
        return standing;
    }
    if (const auto there = repository_uuid_at(services.files, *data); !there || *there != services.repository_uuid) {
        standing.standing = Standing::OtherRepository;
        return standing;
    }
    auto backup_store = ArchiveStore::open_read_only(RepositoryLayout{*data});
    if (!backup_store) {
        return failed("cannot read the backup's database: " + backup_store.error().message);
    }
    const auto latest_records = backup_store->records_digest();
    if (!latest_records) {
        return failed("cannot read the backup's database: " + latest_records.error().message);
    }
    const auto witnesses = read_witnesses(services.files, standing.backup);
    const auto latest = witness_for(services.repository_uuid, *latest_records, witnesses);
    standing.latest = latest;
    const auto& mine = here->records_blake3;
    if (mine == latest.records.records_blake3) {
        standing.standing = Standing::UpToDate;
        return standing;
    }
    // The witness this repository was last backed up to, or updated from.
    std::optional<Witness> base;
    if (const auto recorded = backup_base(store)) {
        for (const auto& [path, witness] : witnesses.witnesses) {
            if (witness.records.records_blake3 == recorded->records_blake3) {
                base = witness;
            }
        }
        if (!base && recorded->records_blake3 == latest.records.records_blake3) {
            base = latest;
        }
    }
    if (base && base->records.records_blake3 == latest.records.records_blake3) {
        standing.standing = Standing::ThisNewer;
        standing.base = base;
        standing.runs_since = here->runs >= base->records.runs ? here->runs - base->records.runs : 0;
        return standing;
    }
    if (base && mine == base->records.records_blake3) {
        standing.standing = Standing::BackupNewer;
        standing.base = base;
        return standing;
    }
    if (!base) {
        for (auto it = witnesses.witnesses.rbegin(); it != witnesses.witnesses.rend(); ++it) {
            if (it->second.records.records_blake3 == mine) {
                standing.standing = Standing::BackupNewer;
                standing.base = it->second;
                return standing;
            }
        }
    }
    // Verifications alone since a witness (point 3).
    std::vector<Witness> candidates;
    if (base) {
        candidates.push_back(*base);
    } else {
        candidates.push_back(latest);
        for (auto it = witnesses.witnesses.rbegin(); it != witnesses.witnesses.rend(); ++it) {
            candidates.push_back(it->second);
        }
    }
    for (const auto& candidate : candidates) {
        if (candidate.records.runs > here->runs || candidate.records.evidence > here->evidence) {
            continue;
        }
        const auto truncated = store.records_digest(candidate.records.runs, candidate.records.evidence);
        if (!truncated) {
            return failed("cannot read the repository's records: " + truncated.error().message);
        }
        if (truncated->records_blake3 == candidate.records.records_blake3) {
            standing.base = candidate;
            standing.runs_since = here->runs - candidate.records.runs;
            standing.standing = candidate.records.records_blake3 == latest.records.records_blake3
                                    ? Standing::ThisNewer
                                    : Standing::VerificationsSince;
            return standing;
        }
    }
    if (!base) {
        const auto held = holds_witness(store, services.files, services.layout, services.repository_uuid, latest);
        if (!held) {
            return failed("cannot compare with the backup: " + held.error().message);
        }
        if (held->kind == WitnessDifference::Kind::Held) {
            standing.standing = Standing::ThisNewer;
            return standing;
        }
    }
    standing.base = base;
    standing.standing = Standing::BothChanged;
    return standing;
}

namespace {

// What the backup at `data` adds to the repository of `store`, for `standing`.
std::expected<UpdatePlan, BackupFailure> plan_with(BackupServices& services, ArchiveStore& store,
    ArchiveStore& backup_store, const RepositoryLayout& backup_layout, BackupStanding standing)
{
    UpdatePlan plan;
    plan.standing = std::move(standing);
    const auto& base = plan.standing.base;
    const auto theirs = backup_store.all_verify_runs();
    const auto mine = store.all_verify_runs();
    if (!theirs || !mine) {
        return failed("cannot read the verifications: " + (!theirs ? theirs.error() : mine.error()).message);
    }
    std::set<std::string> held_runs;
    for (const auto& run : *mine) {
        held_runs.insert(run.run_id);
    }
    const std::size_t from = base ? static_cast<std::size_t>(base->records.runs) : 0;
    for (std::size_t index = from; index < theirs->size(); ++index) {
        const auto& run = (*theirs)[index];
        if (!base && held_runs.contains(run.run_id)) {
            continue;
        }
        plan.runs.push_back({run, label_of(backup_store, run.archive_uuid)});
    }
    if (plan.standing.standing == Standing::VerificationsSince && base) {
        for (auto run = mine->begin() + static_cast<std::ptrdiff_t>(base->records.runs); run != mine->end(); ++run) {
            plan.joined.push_back({*run, label_of(store, run->archive_uuid)});
        }
    }

    const auto their_archives = backup_store.archives();
    const auto my_archives = store.archives();
    if (!their_archives || !my_archives) {
        return failed("cannot read the archives: " +
                      (!their_archives ? their_archives.error() : my_archives.error()).message);
    }
    std::map<Uuid, ArchiveRecord> held_archives;
    for (const auto& archive : *my_archives) {
        held_archives.emplace(archive.archive_uuid, archive);
    }
    for (const auto& archive : *their_archives) {
        const auto held = held_archives.find(archive.archive_uuid);
        if (held == held_archives.end()) {
            plan.archives_added.push_back(archive.label);
        } else if (archive.status == "RETIRED" && held->second.status != "RETIRED") {
            plan.archives_retired.push_back(archive.label);
        }
    }

    // Revisions the backup records and this repository does not; each
    // archive's newest of them compared with the newest held (decision 0058).
    std::map<Uuid, std::uint32_t> newest_held;
    for (const auto& manifest : plan.standing.here.manifests) {
        auto& newest = newest_held[manifest.archive_uuid];
        newest = std::max(newest, manifest.revision);
    }
    const auto their_records = backup_store.records_digest();
    if (!their_records) {
        return failed("cannot read the backup's database: " + their_records.error().message);
    }
    std::map<Uuid, std::uint32_t> newest_theirs;
    for (const auto& manifest : their_records->manifests) {
        const auto held = std::find_if(plan.standing.here.manifests.begin(), plan.standing.here.manifests.end(),
            [&](const RecordedManifestRef& ref) {
                return ref.archive_uuid == manifest.archive_uuid && ref.revision == manifest.revision;
            });
        if (held == plan.standing.here.manifests.end()) {
            auto& newest = newest_theirs[manifest.archive_uuid];
            newest = std::max(newest, manifest.revision);
            IncomingRevision incoming;
            incoming.archive_uuid = manifest.archive_uuid;
            incoming.label = label_of(backup_store, manifest.archive_uuid);
            incoming.revision = manifest.revision;
            incoming.new_archive = !held_archives.contains(manifest.archive_uuid);
            plan.revisions.push_back(std::move(incoming));
        }
    }
    for (auto& incoming : plan.revisions) {
        if (incoming.new_archive || incoming.revision != newest_theirs[incoming.archive_uuid]) {
            continue;
        }
        const auto held_revision = newest_held[incoming.archive_uuid];
        auto ours = load_recorded_manifest(store, services.files, services.layout, incoming.archive_uuid, held_revision);
        auto added = load_recorded_manifest(
            backup_store, services.files, backup_layout, incoming.archive_uuid, incoming.revision);
        if (!ours || !added) {
            incoming.unlisted = (!ours ? ours.error() : added.error()).message;
            continue;
        }
        ArchiveComparison compared;
        compared.archive_a = incoming.archive_uuid;
        compared.archive_b = incoming.archive_uuid;
        compared.label_a = label_of(store, incoming.archive_uuid);
        compared.label_b = incoming.label;
        compared.revision_a = held_revision;
        compared.revision_b = incoming.revision;
        CancelToken never;
        class NoProgress final : public IProgressSink {
        public:
            void on_progress(const Progress&) override {}
        } unseen;
        if (auto done = compare_manifests(*ours, *added, compared, never, unseen); done) {
            incoming.difference = std::move(compared);
        } else {
            incoming.unlisted = done.error().message;
        }
    }

    // SMART reads made here since the backup that the update replaces.
    const auto my_reads = store.smart_reads();
    const auto their_reads = backup_store.smart_reads();
    if (my_reads && their_reads) {
        Timestamp latest_theirs;
        for (const auto& read : *their_reads) {
            latest_theirs = std::max(latest_theirs, read.read_at);
        }
        for (const auto& read : *my_reads) {
            if (read.read_at > latest_theirs) {
                ++plan.smart_reads_replaced;
            }
        }
    }
    return plan;
}

} // namespace

std::expected<UpdatePlan, BackupFailure> plan_update(BackupServices& services, const UpdateRequest& request)
{
    auto store = ArchiveStore::open_read_only(services.layout);
    if (!store) {
        return failed("cannot open the repository's database: " + store.error().message);
    }
    auto standing = backup_standing(services, *store, request.folder);
    if (!standing) {
        return std::unexpected(standing.error());
    }
    const auto data = backup_data(standing->backup);
    if (!data || standing->standing == Standing::NoBackup || standing->standing == Standing::OtherRepository) {
        UpdatePlan plan;
        plan.standing = std::move(*standing);
        return plan;
    }
    auto backup_store = ArchiveStore::open_read_only(RepositoryLayout{*data});
    if (!backup_store) {
        return failed("cannot read the backup's database: " + backup_store.error().message);
    }
    return plan_with(services, *store, *backup_store, RepositoryLayout{*data}, std::move(*standing));
}

std::expected<UpdateOutcome, BackupFailure> update_from_backup(
    BackupServices& services, const UpdateRequest& request, CancelToken& cancel, IProgressSink& progress)
{
    UpdateOutcome outcome;
    std::filesystem::path data;
    std::string folder_text = path_to_utf8(request.folder);
    // The repository's uuid after the update: the backup's where this one,
    // recording nothing yet, takes another repository whole (decision 0061).
    std::string uuid = services.repository_uuid;
    outcome.repository_uuid = uuid;
    say_step(progress, "Reading the backup...");
    {
        auto store = ArchiveStore::open_read_only(services.layout);
        if (!store) {
            return failed("cannot open the repository's database: " + store.error().message);
        }
        const auto unfinished = unfinished_operations(*store, services);
        if (!unfinished) {
            return failed("cannot read the unfinished operations: " + unfinished.error().message);
        }
        if (!unfinished->empty()) {
            return fail(BackupFailure::Kind::Unfinished,
                "an operation is unfinished; finish it, or abandon it, before updating from the backup: its saved "
                "progress belongs to this computer",
                *unfinished);
        }
        auto standing = backup_standing(services, *store, request.folder);
        if (!standing) {
            return std::unexpected(standing.error());
        }
        switch (standing->standing) {
        case Standing::NoBackup:
            return fail(BackupFailure::Kind::Refused, "there is no backup of this repository in " + folder_text);
        case Standing::OtherRepository:
            return fail(BackupFailure::Kind::Refused,
                "the backup in " + path_to_utf8(standing->backup) + " is of another repository");
        case Standing::UpToDate:
        case Standing::ThisNewer:
            outcome.plan.standing = std::move(*standing);
            return outcome;
        case Standing::BothChanged:
            if (!request.take_backup) {
                return fail(BackupFailure::Kind::Differs,
                    "both this repository and the backup recorded something since they were last the same; "
                    "nothing is joined: take the backup (`repo update --take-backup`, which puts this repository "
                    "aside), or keep this repository and replace the backup with it (`repo backup --replace`)");
            }
            break;
        case Standing::BackupNewer:
        case Standing::VerificationsSince:
            break;
        }
        data = *backup_data(standing->backup);
        if (!standing->takes_repository_uuid.empty()) {
            uuid = standing->takes_repository_uuid;
        }
        // The backup's database is checked in its copy, read once over the
        // network rather than twice; nothing is replaced unless the copy is sound.
        auto backup_store = ArchiveStore::open_read_only(RepositoryLayout{data});
        if (!backup_store) {
            return failed("cannot read the backup's database: " + backup_store.error().message);
        }
        // Forward only: the backup must hold what this repository stands on.
        if (standing->base && standing->standing != Standing::BothChanged) {
            const auto held = holds_witness(
                *backup_store, services.files, RepositoryLayout{data}, services.repository_uuid, *standing->base);
            if (!held) {
                return failed("cannot compare the backup with this repository: " + held.error().message);
            }
            if (held->kind != WitnessDifference::Kind::Held && !request.take_backup) {
                return fail(BackupFailure::Kind::Differs,
                    "the backup does not hold what this repository holds: " +
                        witness_difference_message(*standing->base, *held) +
                        "; take the backup only where you are sure (`repo update --take-backup`)");
            }
        }
        auto plan = plan_with(services, *store, *backup_store, RepositoryLayout{data}, std::move(*standing));
        if (!plan) {
            return std::unexpected(plan.error());
        }
        // A repository that records nothing has no baseline that a revision
        // could replace: everything it takes is new (decision 0061).
        if (!plan->revisions.empty() && !request.newer_revisions && plan->standing.takes_repository_uuid.empty()) {
            return fail(BackupFailure::Kind::NewRevisions,
                "the backup adds revisions; nothing was taken: a revision written to hide a change would make a "
                "changed disk pass, so take them only where you know where they came from (`repo update "
                "--newer-revision`)");
        }
        outcome.plan = std::move(*plan);
    }

    // A copy of the backup beside the repository, which takes its place once
    // it is complete and sound.
    const auto root = services.layout.root;
    const auto name = path_to_utf8(root.filename());
    const auto updating = root.parent_path() / path_from_utf8(name + ".updating");
    {
        auto backup_store = ArchiveStore::open_read_only(RepositoryLayout{data});
        if (!backup_store) {
            return failed("cannot read the backup's database: " + backup_store.error().message);
        }
        // In WAL mode again, as the repository runs (R-91).
        auto copied = copy_repository(
            services, *backup_store, RepositoryLayout{data}, updating, uuid, "wal", cancel, progress, nullptr);
        if (!copied) {
            return std::unexpected(copied.error());
        }
    }
    {
        std::optional<ArchiveStore> taken;
        const auto abandon = [&](BackupFailure failure) {
            taken.reset();
            remove_tree(updating);
            return std::unexpected(std::move(failure));
        };
        if (auto opened = ArchiveStore::open(RepositoryLayout{updating})) {
            taken.emplace(std::move(*opened));
        } else {
            return abandon({BackupFailure::Kind::Failed, "cannot open the copy of the backup: " + opened.error().message,
                {}});
        }
        if (!outcome.plan.joined.empty()) {
            std::vector<std::string> run_ids;
            for (const auto& joining : outcome.plan.joined) {
                run_ids.push_back(joining.run.run_id);
            }
            auto joined = taken->append_runs_from(services.layout.database(), run_ids,
                outcome.plan.standing.base->records.evidence, services.repository_uuid);
            if (!joined) {
                return abandon({BackupFailure::Kind::Failed,
                    "cannot join this repository's verifications after the backup's: " + joined.error().message, {}});
            }
            outcome.joined = std::move(*joined);
        }
        // It stands on the backup's latest witness; a backup copied by hand,
        // which no witness records, gives it none.
        const auto latest = *outcome.plan.standing.latest;
        if (!latest.created.empty()) {
            if (auto recorded = taken->set_setting(base_key, base_json(latest, request.folder)); !recorded) {
                return abandon(
                    {BackupFailure::Kind::Failed, "cannot record the update: " + recorded.error().message, {}});
            }
        }
        if (auto sound = repository_sound(*taken, uuid, updating); !sound) {
            return abandon(sound.error());
        }
    }
    // Every store of the repository is closed by now: the folders change places.
    const auto aside = root.parent_path() / path_from_utf8(name + ".before-update-" + compact(now_of(services)));
    std::error_code error;
    // Another reader of the repository (the window's reads of the unfinished
    // operations, say) holds it open for a moment at most: a few tries.
    for (int attempt = 0; attempt < 10; ++attempt) {
        error.clear();
        std::filesystem::rename(root, aside, error);
        if (!error) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    if (error) {
        remove_tree(updating);
        return failed("cannot put the repository aside as " + path_to_utf8(aside) + ": " + error.message() +
                      " (close every other window and command that uses it, and update again)");
    }
    std::filesystem::rename(updating, root, error);
    if (error) {
        std::error_code back;
        std::filesystem::rename(aside, root, back);
        remove_tree(updating);
        return failed("cannot put the backup in place of the repository: " + error.message());
    }
    outcome.set_aside = aside;
    outcome.updated = true;
    outcome.repository_uuid = uuid;
    // Only the latest repository put aside by an update is kept.
    const auto prefix = name + ".before-update-";
    std::error_code listing;
    for (const auto& entry : std::filesystem::directory_iterator(root.parent_path(), listing)) {
        const auto entry_name = path_to_utf8(entry.path().filename());
        if (entry_name.starts_with(prefix) && entry.path() != aside) {
            remove_tree(entry.path());
        }
    }
    return outcome;
}

std::string records_check_code(const std::string& records_blake3)
{
    std::string code;
    for (std::size_t index = 0; index < 16 && index < records_blake3.size(); ++index) {
        if (index > 0 && index % 4 == 0) {
            code.push_back(' ');
        }
        code.push_back(records_blake3[index]);
    }
    return code;
}

} // namespace va
