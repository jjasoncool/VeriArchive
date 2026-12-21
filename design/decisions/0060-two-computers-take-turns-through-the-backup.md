---
status: accepted
date: 2026-12-18
amends: decision 0059 (the backup folder is also where a repository is updated from), HANDOFF §A5 (R-15: new revisions taken from a backup are named, as decision 0058's import), HANDOFF §B7 (a copy of the repository on a second computer, kept in step through the backup folder), HANDOFF §B16 (`repo update`), HANDOFF §B17 (Settings: Update from backup; registering, verifying and relocating ask first while the backup is newer)
---

# Two computers take turns through the backup

The owner verifies archives from two computers in turn. Each keeps a copy of the same repository (the same `repository_uuid`), and both back up to the same backup folder, such as a share on a NAS (decision 0059). What one records must reach the other without either losing anything, and without a way for whoever can write the backup folder to change what a repository already holds.

The owner chose (2026-12-18), as recommended: two computers in turn; a new revision taken from a backup is listed with its differences and taken only where named, as decision 0058's import; observations (SMART reads) do not count as anything recorded; a fork made of verifications alone is joined by itself; the window asks before new work while the backup is newer; only the latest repository put aside by an update is kept.

## Decision (operator, 2026-12-18)

1. **Where this computer stands.** The repository is compared with the witnesses in the backup folder (decision 0059, point 4) by `records_blake3` and the history chain. Records are the archives, revisions, verifications with their items and media evidence, and settings other than those of unfinished operations; SMART reads are observations and are left out. It is one of:
   - **up to date**: the repository holds exactly what the latest backup holds;
   - **the backup is newer**: the repository holds exactly what an earlier witness recorded, and nothing since;
   - **this computer is newer**: it holds the latest backup and more: a backup is due;
   - **verifications since, while the backup is newer**: without the verifications recorded since an earlier witness, the repository is exactly what that witness recorded, and the backup has more since;
   - **both changed**: anything else on both sides;
   - **another repository**: the backup is of another `repository_uuid`.
   Where the backup folder cannot be reached, or holds no backup, nothing is said beyond that.
2. **Update from the backup, forward only.** "Update from backup" in Settings, and `veriarchive-cli repo update`, take the backup into the repository where the backup is newer, as `git pull --ff-only` does: nothing the repository holds is changed or removed, only what the backup recorded since is added. First the backup is checked as sound (its database's integrity, its history chain, every manifest's recorded bytes), and what comes in is listed: each verification (its archive, computer, date and result); each new revision with what it changes against the newest this repository records (decision 0058); archives added or retired; and the SMART reads made here since that backup, which the update replaces. A new revision is taken only where named (`repo update --newer-revision`; in the window, a second button, "Update and take the new revisions"): whoever can write the backup folder could otherwise put a baseline there that hides a change. The repository is replaced by a copy of the backup's `data/`; the one it replaces is kept beside it as `<RepositoryRoot>.before-update-<UTC date and time>`, and only the latest such copy is kept.
3. **A fork of verifications alone is joined.** Where this computer recorded only verifications since an earlier witness and the backup is newer, the update takes the backup as in point 2 and then records this computer's verifications after it, in their order, with their items and media evidence: the chain is linked anew (R-90), as `git rebase` moves commits that were never pushed. They were never backed up, so no witness records them, and no witness breaks. A verification report saved here for one of them names its earlier `row_hash`: the update lists those runs, to save their reports again.
4. **Any other fork is the operator's.** Where both sides changed more than verifications (a registration, a relocation, a revision, a retirement), nothing is joined: two histories are never merged, which would rewrite the chain. The operator takes the backup (`repo update --take-backup`; in the window, "Take the backup"), which puts this computer's repository aside as in point 2, or keeps this computer's and replaces the backup with it (`repo backup --replace`, decision 0059), which leaves the other computer to decide in turn.
5. **Nothing unfinished.** An update, as a backup (decision 0059), is made only while no registration, verification or relocation is unfinished in the repository: their saved progress belongs to the computer that runs them. The job names them, to be finished or abandoned first.
6. **The window asks first.** As the window starts, the check of decision 0059 also says where this computer stands, in Settings' Repository group, and, where the backup is newer or both changed, in Archives. While the backup folder can be reached and the backup is newer (or both changed), starting a registration, a verification or a relocation first asks: Update from backup, Continue anyway (which makes a fork), or Cancel. The command line does not read the backup folder on every command: `repo update` tells where the repository stands and updates it.
7. **Who can write the backup folder.** Only additions come from the backup, and a new revision only where named; verifications taken from it are listed with the computer that recorded them. Whoever can write the backup folder can still add verifications that were never made: the user guides ask that only the operator can write it, and never whoever keeps the archive disks (decision 0058).

## Why

- Two computers in turn need one place where each finds what the other recorded; the backup folder is already that place, and its witnesses already tell what each copy holds.
- Forward only keeps decision 0059's promise that what a repository holds is never changed from outside: the backup can only add, and a baseline only where named.
- A fork of verifications alone is the common slip (verifying before updating). Its verifications were never backed up, so linking them anew breaks no witness, and nothing is lost.
- Anything else on both sides is a choice that only the operator can make; merging would rewrite the chain and the witnesses with it.
- Asking before new work keeps forks rare without stopping work: the update is one click, and Continue anyway stays.

Rejected alternatives:

- Merging both histories: it rewrites the chain, which every witness records.
- Taking a new revision from the backup without naming it: it reopens what decision 0058 closed.
- Counting SMART reads: opening Devices would make a fork of every visit.
- Reading the backup folder on every command: a network folder that is gone holds a command for seconds.

## Consequences

- HANDOFF §A5 (R-15), §B7, §B16 and §B17 name this record, with decision 0059.
- The user guides: two computers in turn (set up the second computer from a backup; update before working; what the states mean; what to do with a fork); the READMEs: a sentence beside the backup.
- Tests: each state; an update forward (what is listed, the repository replaced, the one replaced kept and the earlier one removed); a new revision refused unless named; a fork of verifications joined, the chain intact and every earlier witness still held; any other fork refused unless the backup is taken; an unsound backup refused; unfinished operations refuse an update and a backup; the end-to-end round of two repositories taking turns through one backup folder; the messages in both languages.
- Where a computer stands is told by the witnesses' `records_blake3` and the repository's base (the setting `backup:base`: what it held when it was last backed up or updated), as git keeps the commit a branch last pushed or pulled; a repository copied by hand, without a base, stands on the witness that it equals.
- Tried on 2026-12-18 with sample data (decision 0059's trial).
- Built with decision 0059 and numbered 1.3.7.
- Amended by decision 0061: the second computer may be set up by Initialise repository (`repo init`) and Update from backup (`repo update --from FOLDER`), a repository that records nothing taking the one backup in the folder whole, as well as by copying it by hand; every repository shows its records check code; Update from backup is offered wherever the backup folder holds a backup of the repository, saying where there is nothing to take, and its row says why where it is not offered.
