#pragma once
// The roots of the archives that hold a folder, on the volume of that folder
// as it is attached now: a file that VeriArchive writes there (an export of a
// manifest, a verification report) would be an entry that the next FULL
// verification of that archive reports as added, failing it. The window's
// export and Save report..., and `veriarchive-cli report`, ask it of the
// folder they write into, and refuse that folder (decision 0046, 0048).
#include "common/types.h"
#include "core/interfaces.h"
#include "core/engine/attached.h"
#include "core/repository/archive_store.h"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace va::app {

// An archive root on an attached volume, and the archive's label.
struct AttachedArchiveRoot {
    std::filesystem::path root;
    std::string label;
};

// The roots of the archives on the volume of `folder` (media.volume_for_path)
// that are `folder` or hold it, as identity matching finds them there now
// (where_attached: MATCH, MATCH_WEAK, MIGRATED and AMBIGUOUS alike, each an
// archive's folder there) from the archives' latest manifests
// (load_candidate_pool), each named by its record's label, or the start of
// its uuid where it has none. A root holds `folder` as their paths are written
// (path_within) or as the file system names the two (platform::final_path,
// decision 0029, point 6): `folder` written through a symbolic link, a
// junction, a drive letter made with subst or a short (8.3) name is the folder
// it names, and its volume is looked up so too (a drive letter made with subst
// as the folder it stands for, decision 0027). Each archive once, its root as
// the volume of `folder` as written names it where that volume holds it.
// Nothing where the volume or the archives cannot be read: the caller then
// writes no more than a file of its own.
std::vector<AttachedArchiveRoot> roots_holding(ArchiveStore& store, IFileSystemAccess& repository_files,
    IMediaEnumerator& media, const RepositoryLayout& layout, const std::filesystem::path& folder);

// Decision 0058: the archives, retired ones included, whose roots identity
// matching found (where_attached: `on_volumes`, the roots on each of
// `volumes`) on a volume that is on one physical device with the volume that
// holds the repository (on_one_device), each once and named as roots_holding
// names it. Whoever holds that device holds the repository as well.
std::vector<std::string> archives_beside_repository(ArchiveStore& store, const VolumeInfo& repository_volume,
    std::span<const VolumeInfo> volumes, const std::vector<std::vector<AttachedRoot>>& on_volumes);

// The same, from the volumes attached now and the archives' latest manifests
// (load_candidate_pool), the repository's volume looked up as roots_holding
// looks up a folder's (a drive letter made with subst as the folder it stands
// for). None where the repository's volume, the volumes or the archives
// cannot be read: nothing is said where it cannot be told.
std::vector<std::string> archives_beside_repository(ArchiveStore& store, IFileSystemAccess& repository_files,
    IMediaEnumerator& media, const RepositoryLayout& layout);

// The warning that names them (Settings, `repo info`); empty where `labels` is.
std::string repository_beside_archives(const std::filesystem::path& repository_root,
    const std::vector<std::string>& labels);

} // namespace va::app
