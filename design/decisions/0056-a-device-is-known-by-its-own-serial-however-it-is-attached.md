---
status: accepted
date: 2026-12-15
amends: HANDOFF §B10 (the `MIGRATED` row: where the device seen now reports the archive's device's own serial, the program confirms the carrier itself; a device taken out of its enclosure is no longer a relocation's alone), HANDOFF §B8 (a run's `carrier_confirmed` may name a device as the system reports it, `device.how` `system`, and no enclosure seen now; no schema change), HANDOFF §B16 (`verify --full <archive_uuid>` goes on in that case, where it stopped with exit `12`), HANDOFF §B17 (Archives, Devices, the result page and History in that case), HANDOFF Part C's M4 (the same device attached otherwise is accepted by a FULL verification with no question), decision 0004 (the same device attached otherwise needs no relocation), decision 0046 (point 6: Archives' row and notice for a device known by its own serial and for the operator's comparison; point 8: two pictures of the screenshot mode on a sample device attached otherwise), decision 0047 (point 1: a device taken out of its enclosure; point 4: the archive's confirmed device also from a revision read on bus `sata`, and what a relocation does to it; point 7: the window, and Register Archive's switch on by default; point 8: the command line)
---

# A device is known by its own serial however it is attached

The owner registered an archive on a device inside a USB enclosure that hides the device's own serial, and recorded that serial with the registration (decision 0047 point 6). On 2026-12-15 they took the device out of its enclosure and attached it to another computer on SATA, carrying the repository with them. Windows now reported the device by its own serial, the very serial the archive had recorded, yet the window showed "The device differs from the one recorded" and offered only Relocate to this carrier..., which the owner took to mean copying or backing the archive up again. Decision 0047 sends every `MIGRATED` that is no enclosure's to relocation, "a device taken out of its enclosure and attached directly" among them, because "nothing but the operator tells that they are one device". That holds only for an archive whose device's own serial nobody read. This archive's was read at its registration, and the system was reporting it.

The owner's reasoning: when the device's own serial can be read, through the enclosure as for its SMART or directly from the system, and it is the archive's, it is the same device; and that serial cannot be imitated, or only at a high cost. This record states what was built.

## Decision (operator, 2026-12-15)

The owner decided three points: (1) a device is known by its own serial, whatever attaches it, and never by an enclosure's serial; (2) the same device attached in another way is not relocated: where the program sees the archive's device's own serial, it confirms the carrier itself and a FULL verification accepts it, and the operator is asked only where that serial cannot be known or read; (3) another device is never taken for the archive's, the case of a device A attached to verify archive B while the two are entirely different. And, on the questions this record put to them the same day: where the archive knows no serial of its device and the device is attached directly, the operator compares the serial the system reports with the label (point 5); the command line goes on by itself as the window does (point 7); Register Archive's switch Record the device's own serial is on by default (point 6); a device on bus `nvme` stays out until one has been tried (point 1).

1. **The archive's confirmed device** (decision 0047 point 4) is known from the archive's revisions, taken in order. A revision that records another carrier sets it:
   - recorded with a read of the device (a registration's read, a FULL verification confirmed by the device's serial or by the operator after a read), it is the device read;
   - otherwise, where the revision's carrier is one device on bus `sata`, it is the device that the revision's manifest records in its `identity`, serial and WWN. **This source is new.** On that bus the system reports a device by its own identity: on Windows, the storage driver's description of a SATA device; on Linux, udev's ATA identity, also through a bridge that passes ATA commands on (decision 0047 point 5). It is read from the manifest, the record of the carrier (R-14), so `repo rebuild-index`, which loses the history, keeps it;
   - otherwise, a revision recorded by a relocation leaves no confirmed device, as decision 0047 said of every relocation. Its device sits behind an enclosure whose serial may be the enclosure's;
   - a revision recorded by a FULL verification confirmed by the operator without a read keeps the device known before it, as the operator said it is the same device. So do a registration of a new revision at the same carrier without a read and a revision that adds chunk hashes.

   **What is never the device's own serial:**
   - A serial recorded on bus `usb` without a read. An enclosure may report its own serial while it is not flagged as hiding the device's (decision 0047, open question 2).
   - A serial recorded on bus `nvme` or `scsi`. Windows reports an NVMe device, without elevation, by an identifier of its namespace, not by the controller's serial that the device identity reader reads; the two differ for one device. Windows also reports iSCSI targets, whose serial their software sets, and the logical disks of RAID controllers, on the bus it calls `scsi`.
   - A serial that names no single device: empty, or one character repeated (`0000…`, `FFFF…`).
   - A device's SMART reads: a read names a device, not the archive whose filesystem it holds.

   The setting `device-identity:<archive_uuid>` keeps caching it, written also by a relocation or a FULL verification that records a revision read on bus `sata`. It is a cache only, as before.

2. **The program confirms the carrier itself by the serial it sees.** This applies under four conditions:
   - identity matching gives `MIGRATED` for the archive, that is, its filesystem on one device on each side;
   - the archive has a confirmed device;
   - the device seen now reports, as the system describes it without elevation, a serial that names one device and equals that device's own serial. Serials compare as identity matching compares them: spaces ignored, any case, byte pairs swapped. A WWN is not compared here: Windows' unprivileged WWN of a SATA device differs in a nibble from the one the device identity reader reads;
   - the capacity does not differ by more than 1 % (R-95's `device-replaced`).

   Under them, a FULL verification by the archive's uuid takes the confirmation `device_serial`, with the device as the system reports it, and it needs no question, no device identity reader and no administrator permission. It holds on any bus: only the device itself reports its own serial, so an enclosure that reports it has passed it on. It covers a device taken out of its enclosure and attached on SATA, and a device moved from an enclosure that hides its serial into one that passes it on. The refusals of decision 0047 point 1 apply as they are:
   - a retired archive;
   - a verification that adds chunk hashes;
   - another unfinished operation that creates the next revision;
   - a volume that is, exactly as recorded, another archive's carrier at an overlapping root.

   Where the serial seen is not the confirmed device's, nothing changes: an enclosure's change goes to decision 0047's question, and any other `MIGRATED` stops as before.

3. **What it records is decision 0047's, points 2 and 3.**
   - The run's counts hold `carrier_confirmed`, hash-chained, whatever the result: `{"how": "device_serial", "device": {"model", "serial", "wwn", "how": "system"}, "enclosure_recorded": "<the serial the latest revision records>", "enclosure_now": "<the serial seen now, for a device attached directly its own>", "from_revision": N}`. The members are decision 0047's, so an older build reads them; `device.how` `system` tells that the system reported the device, not the device identity reader.
   - Its media evidence notes "attached otherwise, same device by its serial"; History and `history` note the run so.
   - A run that passed with every entry matched as a relocation requires records revision N+1 with rN's hashes and the carrier as the system sees it now, and the device stays the archive's confirmed device. A `FAILED` run records nothing of the carrier. An `INCOMPLETE` one is resumed only where the device seen still reports that serial.

4. **Another device is never taken for the archive's.**
   - A volume whose filesystem is not the archive's never matches it. Identity matching gives `UNKNOWN`, or another archive's `MATCH`; the archive is not attached and nothing is read for it (§B10).
   - A sector-by-sector clone, the same filesystem on another device, reports another serial, so the program never confirms it. Its carrier is accepted only by a relocation, or by an operator's confirmation behind an enclosure as decision 0047 allows, and the window says each time that a clone passes too.
   - However the carrier was confirmed (the device's serial, the operator, a relocation), it is recorded only when every entry matched the latest revision. One entry that differs refuses it. A device that holds other content never becomes the archive's carrier: a confirmation decides which device it is, and the FULL verification decides what it holds.

5. **Where the operator still decides, or a relocation still accepts.**
   - The archive has no confirmed device. An example is an archive registered behind an enclosure that hides the serial, without a read, and never confirmed since.
   - The device sits behind an enclosure that hides its serial and the read gives nothing: an enclosure that passes no ATA command on, Linux, or a missing device identity reader, as when an antivirus program removed it. Decision 0047's question applies as it is.
   - A volume of several devices: a RAID enclosure, a spanned volume, Storage Spaces. As before, a relocation alone accepts it.
   - A device attached directly where the archive has no confirmed device, by a serial that names one device and with no enclosure changed: the operator compares the serial the system reports with the device's label. Their confirmation is an operator confirmation with that device (`how` `operator`, `device.how` `system`), recorded as decision 0047 records one, with the media evidence's note "attached otherwise, confirmed by the operator after comparing the device's serial"; a pass records the new carrier, and that device is the archive's confirmed device from then on. It names the device seen now only, and is refused where the archive's confirmed device is another ("it is another device"). It needs no administrator permission.

   The other way round, a device taken from SATA into an enclosure that hides its serial goes to decision 0047's question as before. An archive registered or relocated on SATA now has a confirmed device (point 1), so a read of the same serial verifies by its serial, with no question.

6. **The window.** It reads each such archive's confirmed device with the attached devices, off the window's thread, from the history and the latest manifest.
   - **Archives, known by its serial.** The archive's row says "Same device by its own serial, attached otherwise". Its details say "X holds this archive's device: its own serial S matches. Once FULL verify passes, how it is attached now is recorded.", where decision 0046 offered Relocate to this carrier.... FULL verify and FULL verify with strict metadata start at once with the program's confirmation, with no dialog. The menu ⋯ keeps Relocate to a new carrier.... The group Device shows "Serial: A (recorded), now S (the device's own)" in place of the serial recorded.
   - **Archives, no serial recorded** (point 5). The row says "The device differs from the one recorded", as before. The notice says "The filesystem of this archive is on another device at X. If it is this archive's device attached otherwise, FULL verify first shows the serial it reports, for you to compare with the one on the device's label.", with Confirm and FULL verify... and Relocate to this carrier... beside it. FULL verify opens decision 0047's dialog, titled "X is attached otherwise than recorded", on its step What the device reports: the model, the device's own serial and the WWN that the system reports, and "ARCH records no serial of the device itself, and this device is attached otherwise than recorded. Compare the serial it reports with the serial on the device's label: is this the device of ARCH?", with Cancel, No, it is another device, and It is the same device, start the FULL verify.
   - **While the verification waits or works**, the details say "Confirmed as the device of ARCH (how). Only once this FULL verify passes is how it is attached now recorded; whatever the result, the history records how it was confirmed." Its end's toast says "New carrier recorded: revision N records it (the device's serial matches)" or "New carrier not recorded: the verification did not pass", and the details say the same until the next read of the attached devices.
   - **Elsewhere.** The result page's media identity reads "MIGRATED: attached otherwise (the device's serial matches)". History notes the confirmation in the run's row. Devices, under the volume, says "The filesystem belongs to X; the device's own serial matches, attached otherwise (MIGRATED)".
   - **Verify the attached archives that need it** leaves such an archive out, as it does every archive not attached as recorded: it records a new carrier, which the operator starts from the archive's details.
   - **Register Archive.** Record the device's own serial (decision 0047 point 7) is on by default. The operator may turn it off; Windows' question declined, or a read that gave nothing, registers without it, as before. The choice stays as the operator left it while sources that do not offer the switch are chosen.

7. **The command line.** `verify --full <archive_uuid>` goes on in the case of point 2, where it stopped with exit `12` naming relocation: the engine confirms the carrier itself where a verification by the archive's uuid is offered no confirmation. It has no new option and never elevates. Its report says "new carrier recorded: revision N records it (the device's serial matches)", and `verify --json` and `history --json` give `carrier_confirmed` with `how` `device_serial` and `device.how` `system`. As in decision 0047, a verification by a folder or a volume takes no confirmation, and the operator's comparison of point 5 is the window's only.

8. **No schema change and no change of the manifest's format.** An older build opens the repository, and reads a run's confirmation as it reads decision 0047's. The program's version is set when it is numbered.

### Left open

1. **NVMe.** A device on bus `nvme` stays out of point 1 until a real NVMe device has been tried both in an enclosure and attached directly.
2. **Devices' "the device of X (confirmed)"** after a read of a device's own serial (decision 0047) reads each archive's confirmed device from its history alone: an archive whose index was rebuilt, registered on SATA, is named there only once a run has recorded its device again.

## Why

**Why the device's own serial is enough.** A device holds its own serial in its firmware, not on its platters, and gives it to ATA IDENTIFY DEVICE, the command that the device identity reader also sends before it reads SMART.
- A sector-by-sector clone copies every byte of content and none of the serial.
- Two devices of one model differ by it.
- Changing it takes a vendor's firmware tool or an enclosure with made-up firmware.
- A computer whose software reports a serial falsely can report a verification falsely too, which V1 does not defend against (tamper evidence is V1.1).

So where the archive's device's own serial is known and seen again, it tells that device apart from every other, whatever attaches it.

**What was wrong with relocation here.** Decision 0047 left the device taken out of its enclosure to relocation because nothing compared its serial. An archive whose registration read the device has something to compare. The relocation then read as much as a FULL verification and recorded the same revision. But it named an act that did not happen, as VeriArchive copies nothing and no carrier was copied. And it ended the confirmed device, so that the next change of enclosure would ask the operator again.

**Why a FULL read is still needed.** The manifest records the carrier its revision was read from (decision 0004). Recording another carrier without reading it would make the manifest state what nobody checked, and the serial says which device it is, not what it holds now: a device away from this computer may have been written to. The read is a FULL verification and counts as one. The operator is advised to keep one way of attaching a device, as each change between SATA and an enclosure that hides the serial reads it in full again.

**Why the bus decides which recorded serial is the device's own.** The system reports a SATA device by its own identity. It may report a USB device by its enclosure's, and it reports an NVMe device by another identifier than its serial. Taking a recorded serial for the device's own where it may be an enclosure's would let any device in that enclosure pass for the archive's.

Rejected alternatives:

- **Taking the device's SMART reads as its identity.** A SMART read names a device, not the archive whose filesystem it holds. The owner's two devices of one model sat behind one enclosure at different times, which the system described alike.
- **Accepting the new carrier without a FULL read** where the serial matches: see above.
- **Adding the device's own serial to the manifest's `identity`.** Later changes of attachment would then need no read, but it is a change of format (a format version and golden tests), and revisions already recorded would not hold it. It may be decided later.
- **Matching by the device's serial alone.** A device with the archive's serial and another filesystem is a reformatted device, `MISMATCH` (§B10), not the archive.

## Consequences

- HANDOFF §B8, §B10, §B16, §B17 and Part C's M4 carry a note naming this record; decisions 0004, 0046 and 0047 do too.
- GLOSSARY: Device's own serial gains its new source, a revision read from the device on bus `sata`, and that the program confirms it by itself where it sees it.
- The user guides change in several places:
  - the section on a device moved to another enclosure: a device taken out of its enclosure is no longer sent to relocation where the archive has a confirmed device;
  - the table of identity results;
  - the relocation section's list of what a relocation is for;
  - the command line's exit codes;
  - registration: Record the device's own serial is kept on, as it is by default;
  - the two pictures below, after the section's paragraph on a device taken out of its enclosure.
- Both READMEs: a device whose own serial the archive knows is FULL verified however it is attached.
- The screenshot tour (`tools/screenshots`) ends with two pictures of a device attached otherwise, `13-attached-otherwise.png` and `14-compare-serial.png`. The tour has the reads of the attached devices see the volume of the sample folders on a sample device attached otherwise (`SAMPLE-OWN-SERIAL-02`, SAMPLE DATA), which sample archive B knows as its confirmed device and the others as none: Archives with B selected, known by its own serial, the others' rows saying that their device differs; then FULL verify of A, which shows the serial to compare, not answered, so nothing is verified. The screenshot mode tells a `MIGRATED` archive only in those pictures, with the sample identity for what was recorded and that sample device for what is seen, so that no picture shows this computer's volume or device. Decision 0047's question still has no picture (its point 3).
- Tests, with sample data only and labelled as such (`carrier_confirmation_test`, `enclosure_flow_test`):
  - **The rules:** which serials name one device; which volumes report their device's own serial (one device on bus `sata`, not `usb`, `nvme`, `scsi`, nor a spanned volume); the program's confirmation, through an enclosure that passes the serial on too, and not for another serial, without a confirmed device, for a capacity that differs or a serial that names no device; when the operator compares; the records both ways; a manifest alone naming the device.
  - **The engine:**
    - a device taken out of its enclosure with a confirmed device verifies by its serial with no confirmation offered, records revision 2 with the carrier seen now, keeps its confirmed device, and the next verification matches; back into an enclosure that hides the serial, a read of the same serial verifies by it;
    - another serial, a serial of zeros, a capacity that differs, and a verification by root stop `MIGRATED`, naming relocation, recording nothing;
    - a device that holds other content FAILS, and nothing of the carrier is recorded;
    - the operator's comparison records the new carrier and the device; a confirmation of another device than the one seen, and one where the confirmed device is another, are refused;
    - a relocation into an enclosure ends the confirmed device; onto a SATA device, that device is the archive's, cached.
  - **The window:** the row, the notice, the fields and FULL verify without a dialog where the device is known by its serial; the comparison's notice, dialog and confirmation; another serial still a relocation's; Devices' words; the running notice; the switch on by default; in Chinese; the screenshot mode's pictures of a device attached otherwise show sample data alone.
  - **The command line end to end and the package test** were run on 2026-12-16, in a new build folder: the first build folder's `veriarchive-cli.exe` could not be written (access denied while nothing ran it, as an antivirus program does), so the command line was not linked there. Both passed.
- For the owner to try by hand: the archive whose device was taken out of its enclosure, verified on SATA on the computer that holds the repository now; and a registration behind an enclosure that hides the serial, with the switch on.

### Interface terms (decision 0017)

| English | 繁體中文 |
|---|---|
| Same device by its own serial, attached otherwise | 裝置本身的序號相符，連接方式與記錄中的不同 |
| X holds this archive's device: its own serial S matches. Once FULL verify passes, how it is attached now is recorded. | X 上是這個封存的裝置：裝置本身的序號 S 相符。完整驗證通過後，會記下它現在的連接方式。 |
| Serial: A (recorded), now S (the device's own) | 序號：A（記錄中）・這次 S（裝置本身的序號） |
| not as recorded: attached otherwise (root) | 與記錄中的不同：連接方式不同（根目錄） |
| The filesystem of this archive is on another device at X. If it is this archive's device attached otherwise, FULL verify first shows the serial it reports, for you to compare with the one on the device's label. | 這個封存的檔案系統在 X 的另一個裝置上。如果那是這個封存的裝置、只是連接方式不同，「完整驗證」會先顯示它回報的序號，請對照裝置標籤上的序號。 |
| X is attached otherwise than recorded | X 的連接方式與記錄中的不同 |
| ARCH records no serial of the device itself, and this device is attached otherwise than recorded. Compare the serial it reports with the serial on the device's label: is this the device of ARCH? | ARCH 沒有記錄裝置本身的序號，而這個裝置的連接方式與記錄中的不同。請將它回報的序號與裝置外殼標籤上的序號對照：這是 ARCH 的裝置嗎？ |
| Confirmed as the device of ARCH (how). Only once this FULL verify passes is how it is attached now recorded; whatever the result, the history records how it was confirmed. | 已確認是 ARCH 的裝置（…）。這次完整驗證通過之後，才會記下它現在的連接方式；無論結果如何，歷程都會記錄這次的確認方式。 |
| New carrier recorded: revision N records it (the device's serial matches); New carrier not recorded: the verification did not pass | 已記下新的載體：由版次 N 記錄（裝置本身的序號相符）；未記下新的載體：驗證未通過 |
| MIGRATED: attached otherwise (the device's serial matches) | 已遷移：連接方式與記錄中的不同（裝置本身的序號相符） |
| The filesystem belongs to X; the device's own serial matches, attached otherwise (MIGRATED) | 檔案系統屬於 X，裝置本身的序號相符，連接方式與記錄中的不同（已遷移） |
| attached otherwise, same device by its serial; attached otherwise, confirmed by the operator after comparing the device's serial | 連接方式已改變，裝置本身的序號相符；連接方式已改變，對照序號後由您確認 |
