#include "app/archive_roots.h"

#include "common/utf8.h"
#include "core/engine/attached.h"
#include "core/engine/candidates.h"
#include "platform/platform_services.h"

#include <optional>
#include <set>
#include <utility>

namespace va::app {
namespace {

// The archive's record's label, or the start of its uuid where it has none.
std::string label_of(ArchiveStore& store, const Uuid& archive_uuid)
{
    if (const auto record = store.find_archive(archive_uuid); record && *record && !(*record)->label.empty()) {
        return (*record)->label;
    }
    return archive_uuid.substr(0, 8);
}

} // namespace

std::vector<AttachedArchiveRoot> roots_holding(ArchiveStore& store, IFileSystemAccess& repository_files,
    IMediaEnumerator& media, const RepositoryLayout& layout, const std::filesystem::path& folder)
{
    std::vector<AttachedArchiveRoot> holding;
    // The folder as the file system names it (decision 0029, point 6):
    // written through a symbolic link, a junction, a drive letter made with
    // subst or a short (8.3) name, it is the folder that it names, which an
    // archive's root holds although the root's path does not hold the folder
    // as written.
    const auto named = platform::final_path(folder);
    // Its volume as written, a drive letter made with subst as the folder it
    // stands for, which Windows reports no volume for (decision 0027); and,
    // unless that volume holds the folder as named, the volume of the folder
    // as named, which may be another one (a link to a folder there).
    std::vector<VolumeInfo> volumes;
    if (auto volume = media.volume_for_path(platform::resolve_subst_drive(folder))) {
        volumes.push_back(std::move(*volume));
    }
    if (named && (volumes.empty() || !path_within(volumes.front().mount_point, *named))) {
        if (auto volume = media.volume_for_path(*named)) {
            volumes.push_back(std::move(*volume));
        }
    }
    if (volumes.empty()) {
        return holding;
    }
    const auto pool = load_candidate_pool(store, repository_files, layout);
    if (!pool) {
        return holding;
    }
    // As written, or both as the file system names them; by their text alone
    // where it cannot tell either.
    const auto holds = [&](const std::filesystem::path& root) {
        if (path_within(root, folder)) {
            return true;
        }
        const auto root_named = named ? platform::final_path(root) : std::nullopt;
        return root_named && path_within(*root_named, *named);
    };
    // An archive found on both volumes (one volume under two names) once, as
    // the folder's volume as written names its root.
    std::set<Uuid> listed;
    for (const auto& on_volume : where_attached(volumes, pool->candidates).volumes) {
        for (const auto& root : on_volume) {
            if (!holds(root.root) || !listed.insert(root.archive_uuid).second) {
                continue;
            }
            holding.push_back({root.root, label_of(store, root.archive_uuid)});
        }
    }
    return holding;
}

std::vector<std::string> archives_beside_repository(ArchiveStore& store, const VolumeInfo& repository_volume,
    std::span<const VolumeInfo> volumes, const std::vector<std::vector<AttachedRoot>>& on_volumes)
{
    std::vector<std::string> labels;
    std::set<Uuid> listed;
    for (std::size_t index = 0; index < volumes.size() && index < on_volumes.size(); ++index) {
        if (!on_one_device(repository_volume, volumes[index])) {
            continue;
        }
        for (const auto& root : on_volumes[index]) {
            if (listed.insert(root.archive_uuid).second) {
                labels.push_back(label_of(store, root.archive_uuid));
            }
        }
    }
    return labels;
}

std::vector<std::string> archives_beside_repository(ArchiveStore& store, IFileSystemAccess& repository_files,
    IMediaEnumerator& media, const RepositoryLayout& layout)
{
    const auto repository_volume = media.volume_for_path(platform::resolve_subst_drive(layout.root));
    if (!repository_volume) {
        return {};
    }
    const auto volumes = media.volumes();
    if (!volumes) {
        return {};
    }
    const auto pool = load_candidate_pool(store, repository_files, layout);
    if (!pool) {
        return {};
    }
    return archives_beside_repository(
        store, *repository_volume, *volumes, where_attached(*volumes, pool->candidates).volumes);
}

std::string repository_beside_archives(const std::filesystem::path& repository_root,
    const std::vector<std::string>& labels)
{
    if (labels.empty()) {
        return {};
    }
    std::string named;
    for (const auto& label : labels) {
        named += (named.empty() ? "" : ", ") + label;
    }
    const auto repository = path_to_utf8(repository_root);
    if (labels.size() == 1) {
        return "the repository " + repository + " is on the same physical device as the archive " + named +
               ": whoever holds that device holds the repository as well and could change both the archive and its "
               "records; keep the repository on another device";
    }
    return "the repository " + repository + " is on the same physical device as the archives " + named +
           ": whoever holds that device holds the repository as well and could change both the archives and their "
           "records; keep the repository on another device";
}

} // namespace va::app
