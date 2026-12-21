---
status: accepted
date: 2026-12-21
amends: decision 0060 (a second computer is set up by Initialise repository and Update from backup, not only by copying the backup by hand; Update from backup is offered wherever the backup folder holds a backup of the repository), decision 0059 (a repository that records nothing is not backed up; a backup and an update show their progress), HANDOFF §B7 (a repository just made takes a backup whole), HANDOFF §B16 (`repo update --from FOLDER`; `repo info` shows the records check code), HANDOFF §B17 (Settings: the records check code; Update from backup offered wherever a backup is there, saying why where it is not, and reading at once)
---

# A repository that records nothing takes the backup by an update

Decision 0060 lets two computers take turns with one repository through one backup folder, as git lets two clones take turns through one remote: Back up now is a push that only fast-forwards, Update from backup a pull that only fast-forwards. It set up the second computer by hand, copying the backup's `data` into the second program's `bin`, and offered Update from backup only where the backup held something to take.

The owner asked (2026-12-21) for git's way on the second computer: `git init`, name the remote, `git pull`. In VeriArchive: Initialise repository, choose the backup folder, Update from backup; and Update from backup to be offered whenever the backup folder holds a backup, as `git pull` says "Already up to date" rather than refusing. A first try made a separate Take from backup... button where no repository is open; the owner rejected it (one more button for what Update from backup should do), and found that reading and copying a large repository over a network showed nothing for minutes, so that it seemed not to work.

The owner chose: a repository just initialised takes the backup through Update from backup; the records check code is shown for the operator to compare, without requiring a confirmation; Update from backup is offered once a backup folder is set and holds a backup, with the most basic safeguards; every step that takes a while shows that it works; numbered with decision 0060's fixes, 1.3.8.

## Decision (operator, 2026-12-21)

1. **A repository that records nothing takes the backup whole.** A repository that records nothing yet (no archive, revision, verification or media evidence, as `repo init` and Initialise repository make one) stands behind the one backup in its backup folder, of whichever repository: Settings says that an update takes it whole, and Update from backup takes it, its `repository_uuid` with it, as `git pull` into a repository just made takes the remote's history. The repository replaced, empty, is kept beside it as any update keeps one. Its revisions are all new to it: none has to be named (decision 0060, point 2, guards a baseline that a repository holds; this one holds none). A folder that holds the backups of several repositories is not guessed from: Update from backup is not offered, its row saying why. A repository that records anything never takes another repository.
2. **Never backed up while it records nothing.** Back up now and `repo backup` refuse a repository that records nothing yet ("there is nothing to back up; ... update from the backup"): its backup would put a second repository's backup beside the one it is to take.
3. **The records check code.** Settings (Backup group) and `repo info` show the repository's records check code: the first 16 hexadecimal digits of `records_blake3` (decision 0059's witness), in four groups of four. An update that takes a repository whole lists what the backup holds (its archives, its verifications) with the backup's code, to be compared with the code that the computer that made the backup shows; `repo update` prints the code after any update. Two computers that show the same code hold the same records. Comparing it is the operator's: nothing asks for it.
4. **Update from backup is offered wherever a backup is there.** Settings offers Update from backup once a backup folder is set and holds a backup of the repository (or, point 1, the one backup a repository that records nothing takes), whatever the repository's standing; where there is nothing to take, it says so. Where it is not offered, its row says why: no backup folder is chosen, the folder is being checked or read, it cannot be read now, it holds no backup of this repository, or the backup there is of another repository. `repo update --from FOLDER` names the backup folder, which is then remembered, as `repo backup --to FOLDER` names it.
5. **Every step shows that it works.** Update from backup says at once that it reads the backup folder, as a toast and in its row, until the update's question comes. A backup, an update and the take of point 1 count the bytes of the database and the manifests copied (the database copied a few megabytes at a time, all in one read of it, so still of one moment), and say each step that counts nothing ("Checking the repository...", "Reading the backup...", "Checking the copy of the repository..."), in the window's job and on the command line. The backup's database is no longer checked over the network before it is copied: its copy is checked before anything is replaced, so it is read once rather than twice.
6. **Copying by hand stays.** Copying a backup's `data` into a program's `bin` by hand still works (decision 0057 opens it as it starts).

## Security

- Whoever can write the backup folder decides what a repository that records nothing takes from it: every baseline it takes comes from there, so a revision written there to hide a change would make a changed disk pass on that computer. Copying by hand is no different, and checks nothing before the repository is used.
- An update checks what it takes: every manifest against its record, the copy's database whole and its history chain intact, before anything is replaced. The witnesses lie in the same folder, so they tell of damage and of a careless change, not of one made with care.
- The records check code tells a careful change: the same 16 digits on the computer that made the backup and on the one that took it say that the second holds exactly the first's records. 64 bits make a backup written to show another repository's code out of reach.
- The threat the owner guards against stays whoever can reach only the archive disks (decision 0058). The user guides ask that only the operator can write the backup folder.

## Why

- git is the model the owner chose for two computers (decision 0060): init, then pull, is how a repository just made gets its history, and it needs no button of its own.
- A repository that records nothing has nothing an update could lose, nor a baseline a new revision could replace; one that records anything takes another repository's history never, as its own records would be lost.
- A button greyed out without a word, and minutes of silence while a network folder is read, read as broken.

Rejected alternatives:

- A separate Take from backup... button where no repository is open (built first): one more way to do what Update from backup does after Initialise repository.
- Requiring the operator to confirm the records check code: the owner chose to show it only.
- Taking the first of several backups in a folder: which repository is meant is not guessed.

## Consequences

- HANDOFF §B7, §B16 and §B17 name this record.
- GLOSSARY: Records check code; Update from backup also takes a repository whole into one that records nothing.
- The user guides and READMEs: a second computer set up by Initialise repository and Update from backup; the records check code; Update from backup in every standing; `repo update --from FOLDER`.
- Tests: a repository that records nothing stands behind the one backup of another repository, is not backed up, and takes it by an update with the same records and records check code, up to date after; a repository that records anything does not; a folder with several backups is not guessed from; a changed backup refused, and its copy found not sound where taken all the same; the end-to-end `repo init` and `repo update` with the same records check code and `repository_uuid`, then up to date; the messages in both languages.
- Tried on 2026-12-21 with sample data: a repository just made took the repository through a network path to this computer (`\\localhost\C$\...`) with `repo update --from`, with the same records check code and `repository_uuid` as the computer that made the backup; its backup was refused before.
- Numbered 1.3.8, with the fixes of decisions 0059 and 0060 found in use (a network backup folder; the unfinished operations judged as Jobs lists them).
