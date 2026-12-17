---
status: accepted
date: 2026-12-16
amends: HANDOFF §B7.4 (R-83 step 3: where nothing is pinned and a complete repository is already where the first run would make it, every open opens it, pins it and says so once), HANDOFF §B16 (every command that opens the repository, not only `repo init`, opens and pins such a repository; "No repository configured" is left to a first run that finds none), HANDOFF §B17 (the window opens such a repository as it starts and shows Settings once with the note; Initialise repository only where none is found), HANDOFF Part C's M1 (the repository-resolution matrix), decision 0011 (what an init that finds a complete repository that nothing pins does, every open now does)
---

# A repository found where the first run would make it is opened

On 2026-12-16 the owner moved to 1.3.4 by unzipping it into a new folder and putting a copy of the old installation's `bin\data` into the new `bin`, without `bin\config.json`, which the zip does not carry. Nothing was pinned, so the window showed "No repository is open." with Initialise repository, which reads as making a new, empty repository; the owner asked whether it would read the existing one. It would, and did: an init that finds `repository.json` opens that repository and pins it (decision 0011). But nothing on the screen said so, and the question had one safe answer. The user guide warned of the case ("that copy of the program will not find your existing records"), while §B7.4 step 3's own place, `<executable_dir>/data`, was exactly where the repository was.

The owner's reasoning: a program that finds its repository where it would make one should open it by itself.

## Decision (operator, 2026-12-16)

1. **Found where the first run would make it.** Where nothing is pinned (no `--repository`, no `VERIARCHIVE_REPOSITORY`, no `config.repository`), every open first looks where §B7.4 step 3 would make the repository: `<executable_dir>/data` where that can be written, otherwise `<user_home>/VeriArchive`. Looking makes nothing: where the question whether `<executable_dir>/data` can be written makes that folder, an empty folder so made is taken away again. Where a complete repository is there (its `repository.json` gives a `repository_uuid`, decision 0011), the open opens it as `repo init` would: it upgrades its database where it is of an older version (decision 0032), refuses it on a network filesystem (step 4), and then pins it where step 3 pins, relative where it is in the config file's folder (decision 0019: `"data"` in the program's `config.json`), with its `last_repository_uuid` (step 5). `repo_selected_by` is the first run's, `first-run:exe-dir` or `first-run:home`; every later open is `pinned`.
2. **Said once.** The open says what it did in a note, as it says where the copy of an upgraded database is (decision 0032): "opened the repository found at P and remembered it in the config file C" (已開啟在 P 找到的儲存庫，並記錄在設定檔 C 中). The window shows its views and opens Settings once, with the note ("Note: ...", 附註：...); a command prints it on stderr (`note: ...`) and goes on. `repo rebuild-index` pins a repository it found as well, as soon as it has opened it to rebuild its index.
3. **Only there.** Nothing else is looked at: not the other of the two places (a repository in `<user_home>/VeriArchive` is not opened while `<executable_dir>/data` can be written), not the current directory (R-84), not any other folder. A folder there without a usable `repository.json` holds no complete repository: the first run stays as before (the window shows "No repository is open." with Initialise repository; a command exits `11`, "No repository configured; run repo init first"), and an init there finishes that repository or refuses it as before (decision 0011).
4. **A pin is never passed over.** A pinned repository that is unavailable stays an error, never a fallback (R-83): a repository is looked for only where nothing is pinned. A repository named with `--repository` or `VERIARCHIVE_REPOSITORY` is opened as before, and nothing is looked for.
5. **An open that fails pins nothing.** Where the found repository cannot be opened (a database that is damaged, missing or of a later version, decisions 0032 and 0036), or the pin cannot be written, the open fails with the message it gives today, naming the RepositoryRoot it found, and the config file is left as it was.

## Why

- At that place an init could only open the repository already there: the question had one safe answer, and asking it made the operator fear for their records.
- The repository is the record; the config file only remembers where it is. Decision 0019 made the program folder carry its own repository; this keeps it so when the folder has lost its config file, as a new version unzipped beside the old one has.
- Looking only where step 3 would make the repository never takes up a repository that the operator did not put there for this program, and a pin keeps its priority, so that a pinned repository that is gone is still an error.

Rejected alternatives:

- Only renaming the button where a repository is found ("Open this repository"): safe, but still a question with one answer, and the command line would still stop with exit `11`.
- Looking in both places, or on every drive: a repository found elsewhere may be another installation's, and two programs would then add to one history (decision 0019's consequences).
- Opening the found repository without pinning it: every start would look again and say so again, R-85 would show a first run for good, and step 5 would never record the repository's uuid.

## Consequences

- HANDOFF §B7.4 step 3, §B16, §B17 and Part C's M1 name this record.
- Moving to a new version in a new folder needs only `bin\data` put into the new folder's `bin`. Both user guides' update steps say so beside unzipping over the old folder, and their first use that a repository already in `bin\data` is opened with no button; both READMEs say it beside the zip's update; copying the folder rather than moving it leaves two repositories with separate histories from then on (decision 0019): keep one.
- The window's smoke tests name their repository with `VERIARCHIVE_REPOSITORY`, so they look for none.
- Tests, in the M1 repository-resolution matrix: nothing pinned and a complete repository in `<executable_dir>/data`: an open that is not `repo init` opens it, pins `"data"` with its uuid and is selected by `first-run:exe-dir`, and the next open is `pinned`; a rebuild of its index pins it too; the same in `<user_home>/VeriArchive` where the program's folder cannot be written, pinned in the user config file; a repository in `<user_home>/VeriArchive` while `<executable_dir>/data` can be written: not opened, and the probe of the program's folder leaves no `data` folder; a `data` folder without `repository.json`, or with one that cannot be read: no open, "No repository configured" as before, the folder as it was; a pin to a repository that is gone: an error, the found one not opened; `--repository` beside a found repository: the named one, nothing pinned; a found repository whose database cannot be opened: the open fails and no config file is written; the note in both languages.
- Tried on 2026-12-16 on a sample install (sample data): a repository made by a first run, its `data` folder put into a second install without `config.json`. `repo info` there gave the note, pinned `"data"` with the same `repository_uuid`, and the next `repo info` said `pinned`; the window opened it at once and showed Settings with the note; a third install with nothing in it still said "No repository configured" and was left without a `data` folder. All six ctest tests passed.
- The program is numbered 1.3.5.
