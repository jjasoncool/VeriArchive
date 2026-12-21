---
status: accepted
date: 2026-12-18
amends: HANDOFF §A1 (R-02: what this version guarantees against deliberate change, stated with its condition), HANDOFF §A5 (R-15: import takes a revision newer than any recorded only when named), HANDOFF §B1.1 (registration tells of a root on the device that holds the repository), HANDOFF §B7.5 (R-87: `import --newer-revision`, and the differences it names), HANDOFF §B7.6 (R-89: what a newer revision on the media says), HANDOFF §B16 (`import`, `repo info`), HANDOFF §B17 (Settings tells of archives on the repository's device)
---

# The repository holds against whoever holds the archive disks

Asked on 2026-12-17 whether VeriArchive's protection against tampering could be improved, the owner chose whom it must hold against: whoever can reach the archive disks but not the repository, such as whoever keeps or carries the disks. Against someone who can change the repository as well (whoever uses the computer that holds it), tamper evidence stays where §A5 and §B5 put it (signed manifests and history checkpoints, V1.1); an external record of the repository's state was discussed and is not decided.

Against whoever holds only the disks, the design already holds, as long as the repository is somewhere else: every verification compares the disk with the manifest that the repository records (R-14), a changed media copy of a recorded revision is only a warning (R-89), and `import` puts back a recorded revision only from the file the repository recorded (decision 0028). Two places did not hold:

- **A newer revision on the media.** Whoever holds a disk can change its files, write a manifest of what it then holds (the format is public, §B4) as a revision one higher than the repository's into `.veriarchive/`, and wait. The next verification fails with `ManifestRevisionRollback` and says the repository "may have been rolled back", which points the operator at their own repository; `import` of that file took it as the archive's newest revision without a question, and from then on every verification of the changed disk passed.
- **The repository on an archive's device.** Registration refused a root that holds the repository or lies inside it (decision 0029, point 6), but nothing told of a repository on another folder or partition of the same physical device as an archive: whoever holds that device then holds the repository as well.

## Decision (operator, 2026-12-18)

1. **Whom it holds against.** The user guides and READMEs say what holds: whoever can reach only the archive disks cannot change an archive without its next verification saying so, as long as the repository and its backups are not on those disks. That someone who can change the repository as well can change its records stays said.
2. **What a newer revision on the media says.** Within one repository the media never holds a revision that the repository does not record: registration writes the media copy only once its record is committed, and nothing else writes manifests to the media. A newer one is right only where this repository was restored from a backup older than that revision, or the revision was registered through another repository; otherwise someone else wrote it. The verification still fails (`ManifestRevisionRollback`, R-89) and says so: "the media holds revision N of this archive, which this repository does not record (its latest is revision M): unless this repository was restored from a backup older than revision N, or revision N was registered through another repository, someone else wrote it onto the disk; do not import it".
3. **Import of a newer revision is named.** `import` of a revision of an archive this repository holds that is newer than every revision it records imports nothing unless `--newer-revision` is given (exit `12`, as another refusal of an import). Either way it compares the file with the newest revision recorded, as Compare Archives compares two archives (decision 0020: Missing, New, Modified, TypeChanged; no media is read) and lists what differs, so that the operator sees what the revision changes: a relocation's revision changes nothing, a revision written to hide a change differs in exactly the changed entries. The refusal says when a newer revision is right (point 2), that a copy on the archive's own disk may have been written by anyone who had the disk, and to import it with `--newer-revision` only where the operator knows where it came from. Where the newest recorded manifest cannot be used, nothing can be listed, and the refusal says why. Unchanged: a new archive is imported as before; a recorded revision is put back only from the file recorded (decision 0028); an older revision still needs `--force-rollback` (R-15).
4. **A repository on an archive's device is told, never refused.** Two volumes are on one device where they share a physical device (`device_ref`) or are the same volume.
   - Registration warns, where the root is on the device that holds the repository: "this archive is on the same physical device as the repository P: whoever holds this device holds the repository as well and could change both the archive and its records; keep the repository on another device". The registration goes on; its job ends in the warning tone (window) and the command prints the warning.
   - Settings shows, in the Repository group, as long as it holds after the latest read of the attached devices, the archives (retired ones included) whose roots are on the device that holds the repository: "the repository P is on the same physical device as the archives L1, L2: whoever holds that device holds the repository as well and could change both the archives and their records; keep the repository on another device". `repo info` prints the same warning.
   - Nothing is said where the repository's device cannot be told (a network location, a device the system names none for). Settings tells from the read of the attached devices that Archives and Devices make (decision 0053), so it shows nothing before the first one, and is drawn again when a read comes back while it is shown.
5. **Nothing else changes.** The database's schema, the manifest format and the history chain stay as they are.

## Why

- The owner's choice of whom to hold against makes the repository the trust anchor: it needs no secret and no network, only to be where the disks are not.
- A newer revision on the media has one innocent cause that the operator knows of (they restored a backup or used another repository) and one that they do not. A question the operator can answer from what they did, with the differences in front of them, is worth more than "are you sure?".
- Refusing a newer revision outright would leave a restored repository nothing but a registration from the disk as it is now, which trusts the disk just as much.
- A repository beside an archive is a choice some make on purpose (one disk, no one else to guard against), so it is told rather than refused; the owner's rule for backups (never on a registered disk) will use the same test of a device.

Rejected alternatives:

- Refusing every newer revision: see above.
- Only asking for a confirmation without the differences: the operator could not tell a forged revision from their own.
- Telling of the repository's device on every command: every open would have to list the volumes, and a repository beside archives would warn on every command.

## Consequences

- HANDOFF §A1 (R-02), §A5 (R-15), §B1.1, §B7.5 (R-87), §B7.6 (R-89), §B16 and §B17 name this record.
- The user guides: what holds against deliberate change; the verification message; `import --newer-revision` with the differences; the warnings at registration and in Settings; the READMEs' paragraph on deliberate change.
- Tests: two volumes on one device by `device_ref` and by being the same volume; the archives beside the repository and the warning; registration on the repository's device warns and registers, elsewhere it does not warn; a newer revision on the media fails with the new message; `import` of a newer revision without `--newer-revision` refuses (exit 12) with the differences and records nothing, with it imports and lists them; a new archive and a recorded revision put back are imported as before; the messages in both languages; the end-to-end import of a revision registered through another repository names `--newer-revision`.
- Tried on 2026-12-18 on sample data on the system disk of the development computer: registering a sample folder into a sample repository beside it warned at registration, and `repo info --lang zh-TW` warned of `ARCH-0001` in Chinese; the end-to-end test's own repository and sample archives, on one disk, gave the warning of Settings and `repo info` for all seven of them. All six ctest tests passed.
- The program is numbered 1.3.6.
