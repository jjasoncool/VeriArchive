#pragma once
// The device behind an enclosure (decision 0047). An enclosure (a USB bridge
// or dock between a device and the computer) often reports its own serial in
// place of the device's, so a device put into another enclosure, or attached
// through another dock, is seen with another serial while its filesystem is
// the same: identity matching gives MIGRATED (§B10), as it gives for a
// sector-by-sector clone. A FULL verification of the archive by its uuid goes
// on past that only with a carrier confirmation: the device's own serial, read
// with administrator permission by the device identity reader, is the one the
// archive's history confirmed before (how = device_serial), or the operator
// says that it is the same device (operator confirmation, how = operator),
// after reading the device's serial or without it. The run records the
// confirmation in its counts (carrier_confirmed), hash-chained with the run,
// whatever its result, so that a wrong "same device" is audited too; only a
// run that passed with every entry matched records the new carrier, as
// revision N+1, as a relocation does (decision 0004). No schema change, no
// manifest key: the device's own identity stays out of the manifest.
//
// A device's own identity read at registration is evidence, not history: it
// is kept in the registration's media evidence (device_identity_member), and
// the settings cache the archive's confirmed device (device_identity_key).
//
// Decision 0056: a device is known by its own serial however it is attached.
// On bus sata the system reports a device by its own identity, so a revision
// read from one device on that bus records the device's own serial in its
// manifest, and where the archive's confirmed device is seen again by its own
// serial, through whatever attaches it, the program confirms the carrier
// itself (confirmation_by_the_program): no question, no reader, no
// administrator permission. Where an archive has no confirmed device and its
// device is seen attached otherwise, by a serial that names one device, the
// operator compares that serial with the device's label (operator_compares).
#include "common/types.h"
#include "core/repository/archive_store.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace va {

// DeviceIdentity and DeviceIdentityRead (common/types.h) are what the device
// identity reader (IDeviceIdentityHelper, core/interfaces.h) reads.

// What confirms that a carrier whose enclosure changed holds the archive's
// device. `device_serial`: the device's own serial was read and is the
// archive's confirmed device (confirmed_device), so the program judged it;
// `operator`: the operator said so (operator confirmation), after reading the
// device's serial (`device` then holds the read, which the operator compared
// with the serial on the device's label) or without reading it. The
// enclosure's serial as the latest revision records it and as it is seen now
// (enclosure_serial), as the operator was shown them: the confirmation holds
// for that change only.
//
// Decision 0056: `seen_by_system`, the device as the system reports it
// without elevation (its serial its own), not read by the device identity
// reader: the program's confirmation (DeviceSerial), or the operator's after
// comparing that serial with the label (Operator). The records note it as the
// device's "how": "system". It is taken where the device is attached
// otherwise than recorded, whether or not an enclosure changed.
struct CarrierConfirmation {
    enum class How { DeviceSerial, Operator };
    How how = How::Operator;
    std::optional<DeviceIdentity> device;  // the read: always for DeviceSerial
    std::string enclosure_recorded;
    std::string enclosure_now;
    bool seen_by_system = false;
};

// A confirmation as a run records it: with the revision N of the archive it
// was given against, whose next revision records the new carrier.
struct RecordedConfirmation {
    CarrierConfirmation confirmation;
    std::uint32_t from_revision = 0;
};

// The member of a run's counts, and of its record "run:<run_id>" while it has
// not finished, that holds the confirmation.
inline constexpr const char* carrier_confirmed_member = "carrier_confirmed";
// The member of media_evidence.volume_json that holds a read of the device's
// own identity (device_identity_read_json).
inline constexpr const char* device_identity_member = "device_identity";

// The setting that caches the archive's confirmed device (a cache only: the
// truth is the history and the media evidence, which confirmed_device reads).
inline std::string device_identity_key(const Uuid& archive_uuid)
{
    return "device-identity:" + archive_uuid;
}

// "device_serial" or "operator", as the records hold it.
std::string_view confirmation_how_code(CarrierConfirmation::How how);

// {"how": ..., "device": {"model","serial","wwn"} (only where read; with
// "how": "system" where seen_by_system), "enclosure_recorded": ...,
// "enclosure_now": ..., "from_revision": N}.
nlohmann::json carrier_confirmation_json(const CarrierConfirmation& confirmation, std::uint32_t from_revision);
// Nothing for a value that is no confirmation (another type, an unknown how,
// no revision); a device without a serial and a WWN is no read.
std::optional<RecordedConfirmation> carrier_confirmation_from_json(const nlohmann::json& json);
// The confirmation that `run` recorded in its counts, or nothing.
std::optional<RecordedConfirmation> carrier_confirmed(const VerifyRunRecord& run);
// The confirmation that a run's record ("run:<run_id>", parsed) carries.
std::optional<RecordedConfirmation> carrier_confirmed_in_record(const nlohmann::json& record);

// {"model","serial","wwn","how","read_at","device_ref"}, as the media
// evidence and the settings cache keep a read.
nlohmann::json device_identity_read_json(const DeviceIdentityRead& read);
std::optional<DeviceIdentityRead> device_identity_read_from_json(const nlohmann::json& json);
// The raw evidence of `volume` (volume_to_json, R-96) with the read of its
// device's own identity as the member device_identity_member.
std::string volume_json_with_device_read(const VolumeInfo& volume, const DeviceIdentityRead& read);
// The read that evidence's volume_json holds, or nothing.
std::optional<DeviceIdentityRead> device_read_of_evidence(const EvidenceRecord& evidence);

// Whether two reads name the same device: the same serial (as identity
// matching compares serials, a byte-pair-swapped one included), or the same
// WWN.
bool same_device_identity(const DeviceIdentity& left, const DeviceIdentity& right);

// Decision 0056: the device that `volume` reports as its own: its one device,
// on bus sata, whose serial names one device (serial_names_one_device), as
// {model, serial, wwn}. Nothing for any other bus: usb may report the
// enclosure's serial, nvme an identifier of its namespace, scsi an iSCSI
// target's or a RAID controller's logical disk; nor for a volume of several
// devices.
std::optional<DeviceIdentity> device_reported_as_its_own(const VolumeInfo& volume);

// The serial by which a carrier's enclosure is known: its one device's serial,
// or its WWN where it reports none; empty for a volume without one device.
std::string enclosure_serial(const VolumeInfo& volume);

// Whether a MIGRATED match of `now` with the carrier `recorded` is a changed
// enclosure: the same filesystem (MIGRATED says so) on one device on each
// side, both behind a USB bridge (bus usb), or the device seen now behind an
// enclosure that hides its identity (PhysicalDeviceInfo::
// enclosure_hides_identity). Any other MIGRATED (two internal devices, a
// device taken out of its enclosure, a spanned volume) is no enclosure's, and
// only a relocation accepts it.
bool enclosure_changed(const VolumeInfo& recorded, const VolumeInfo& now);

// The device confirmed as the archive's own, behind whatever enclosure: from
// the history, the device of the latest run whose confirmation recorded the
// new carrier (it passed and recorded revision from_revision + 1) with a read
// of the device; from the media evidence, the read recorded with a
// registration of the archive (its evidence with no run, noted "registered");
// the later of them, in the order the media evidence was recorded (each
// recorded run has its evidence, written with it). A relocation recorded after
// it ends it: the archive is on another carrier since, whose device nobody
// confirmed. `runs` and `evidence` of one archive (ArchiveStore::verify_runs,
// ArchiveStore::archive_evidence).
//
// Decision 0056: a registration or a relocation whose volume was one device
// on bus sata (device_reported_as_its_own of its evidence) records that
// device, with no read; and where the archive's latest revision records such
// a carrier (`latest`, the identity of its latest manifest), that device is
// the archive's, whatever the history says (a rebuilt index lost it), with
// the history's time where the history names the same device.
struct ConfirmedDevice {
    DeviceIdentity device;
    Timestamp confirmed_at;  // when: the run's end, or the registration's evidence
    std::string run_id;      // the run whose confirmation recorded it; empty: read at a registration
};
std::optional<ConfirmedDevice> confirmed_device(std::span<const VerifyRunRecord> runs,
    std::span<const EvidenceRecord> evidence, const VolumeInfo* latest = nullptr);

// {"model","serial","wwn","confirmed_at","run_id"}: the value of the setting
// device_identity_key, which registration and a run that recorded the new
// carrier write; nothing for a value that names no device.
nlohmann::json confirmed_device_json(const ConfirmedDevice& device);
std::optional<ConfirmedDevice> confirmed_device_from_json(const nlohmann::json& json);

// confirmed_device of the archive, from its runs and its media evidence in
// `store`, and its latest revision's carrier `latest` (decision 0056).
std::expected<std::optional<ConfirmedDevice>, IoError> read_confirmed_device(
    ArchiveStore& store, const Uuid& archive_uuid, const VolumeInfo* latest = nullptr);

// Decision 0056: the program's own confirmation that `now` holds the
// archive's device, for a MIGRATED match of `now` with the carrier `recorded`
// (the same filesystem on another device): one device on each side, the
// archive has a confirmed device, the device seen now reports, as the system
// describes it, a serial that names one device and is that device's serial
// (serials_equal: a WWN is never compared here, as the system's and the
// reader's may be written differently), and the two capacities do not differ
// by more than 1 % (R-95's device-replaced). How = DeviceSerial,
// seen_by_system, the device as the system reports it, the serials as
// enclosure_serial gives them. Nothing otherwise.
std::optional<CarrierConfirmation> confirmation_by_the_program(
    const VolumeInfo& recorded, const VolumeInfo& now, const std::optional<ConfirmedDevice>& confirmed);

// Decision 0056: the device whose serial, as the system reports it, the
// operator compares with the device's label, for a MIGRATED match of `now`
// with `recorded` that is no changed enclosure (enclosure_changed): one device
// on each side, the archive has no confirmed device, and the device seen now
// reports a serial that names one device. Its confirmation is an operator
// confirmation with that device, seen_by_system. Nothing otherwise.
std::optional<DeviceIdentity> operator_compares(
    const VolumeInfo& recorded, const VolumeInfo& now, const std::optional<ConfirmedDevice>& confirmed);

} // namespace va
