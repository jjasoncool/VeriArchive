# VeriArchive

English | [繁體中文](README.zh-TW.md)

## License

VeriArchive is licensed under the GNU General Public License, version 3 only
(`GPL-3.0-only`). See [LICENSE](LICENSE) for the full terms.
Third-party components retain their respective licenses.

**VeriArchive is a verification tool for archive disks.** It records integrity evidence when a
disk is registered, and later proves whether the archived files were modified, corrupted, deleted,
or added to. It detects; it never repairs, restores, or backs up an archive (it backs up only its
own records). Windows and Linux, one codebase.

- **Register** a folder or volume: every file is read once and its BLAKE3 and SHA-256 are stored
  in a manifest (`.vam`), the baseline.
- **Verify** later: the media is identified (filesystem and device identity), every registered
  byte is re-read from the disk (bypassing the cache) and compared with the baseline.
- Results always carry their mode and date: "Last FULL verify: PASSED on …" — never a bare status.
- Verification history is hash-chained. Checking the chain (`repo verify-history`) detects a
  recorded run that was changed or removed, but not the removal of the newest runs, nor runs
  changed with the chain computed again; history signatures, which would detect those, are not
  part of this version.
- A **verification report** says what one run found as one self-contained HTML file (no script
  and nothing loaded from elsewhere; a light and a dark style, and A4 printing), with the archive's
  runs, the state of the history chain when it was made and the run's hash in it, saved from the
  run's result page or by `veriarchive-cli report` (decision 0048). It is not signed: the
  repository stays the record.

VeriArchive detects accidental corruption and unintended change. Tamper evidence (signed
manifests) is not part of this version.

## Why VeriArchive

VeriArchive is a verification tool, not a backup or sync tool: it answers one question, whether
an archive disk still holds exactly what was registered, and keeps the proof.

Archive disks often sit on a shelf for years between uses. Meanwhile their content can change
without anyone noticing: sectors decay, a USB enclosure fails, a file is deleted or overwritten by
mistake, a sync tool replaces it. Found only when the data is needed, such damage is often too old
to repair from a copy.

VeriArchive records each file's fingerprints when a disk is registered, reads the whole disk again
at each FULL verification and compares, and keeps a dated, hash-chained record of every run: which
disk, on which day, which files were still intact and which had changed. It finds and proves; it
does not repair, and it makes no backups of your archives: it backs up only its own records.

A change made on purpose to the files on a disk is found like any other. Whoever can reach only
the archive disks cannot change an archive without its next verification saying so, as long as the
repository and its backups are not on those disks: VeriArchive warns when an archive is registered
on the device that holds the repository, and Settings says so for as long as it holds; a revision
found on a disk that the repository does not record is never taken in unless named (decision 0058).
But whoever can also change the repository can change the records too: this version cannot prove
that the records themselves were not altered. So keep the repository away from the archive disks,
and back it up (see "Backing up the repository").

## A real verification

The screenshot below shows a FULL verification of a real archive, using the Traditional Chinese
interface. All 144,621 entries, totalling 9.2 TiB, were read and matched the baseline in
11 h 56 min, at an average of 214 MiB/s. The chart shows read speed across the archive's content.

The device had been moved to another enclosure after registration. Before verification, its own
serial was read to confirm that it was the same device.

![The FULL verification of a real archive: passed](docs/real/full-verification.png)

## Screenshots

The pages of the graphical interface, showing sample data made by
[`tools/screenshots/`](tools/screenshots/README.md).

| Archives | Verifying an archive |
|---|---|
| ![Archives](docs/images/en/02-archive-list.png) | ![Verifying an archive](docs/images/en/04-verify.png) |
| **A verification's result** | **Register Archive** |
| ![A verification's result](docs/images/en/09-result.png) | ![Register Archive](docs/images/en/03-register.png) |
| **Devices** | **Jobs** |
| ![Devices](docs/images/en/10-devices.png) | ![Jobs](docs/images/en/08-jobs.png) |
| **History** | **Cross-check** |
| ![History](docs/images/en/05-history.png) | ![Cross-check](docs/images/en/06-compare.png) |
| **Relocate to a new carrier** | **Settings** |
| ![Relocate to a new carrier](docs/images/en/11-relocate.png) | ![Settings](docs/images/en/01-settings.png) |

## Documentation

- [`docs/user-guide.md`](docs/user-guide.md) / [`docs/user-guide.zh-TW.md`](docs/user-guide.zh-TW.md):
  how to use VeriArchive (English / 繁體中文): the graphical interface step by step, with
  screenshots, and the command line.
- [`design/HANDOFF.md`](design/HANDOFF.md): the specification (principles, contracts, milestones).
- [`design/decisions/`](design/decisions/): decisions that amend the specification.
- [`GLOSSARY.md`](GLOSSARY.md): the words used in code, documents and output.
- [`design/REVIEW_STATUS.md`](design/REVIEW_STATUS.md): what is implemented and what still needs
  verification on real hardware and CI.

## Build

Windows commands run in an **MSYS2 UCRT64** shell. Dependencies: GCC ≥ 14, CMake ≥ 3.28, Ninja,
SQLite ≥ 3.40, OpenSSL 3, GLib ≥ 2.72, GTK4 ≥ 4.14 and libadwaita ≥ 1.5 (for the GUI). BLAKE3 and nlohmann/json are
downloaded at configure time when not installed.

Install the dependencies for your operating system below. These lists match the CI configuration
in `.gitlab-ci.yml`; keep CI and both READMEs in sync when changing dependencies.

```sh
# Windows, in the MSYS2 UCRT64 shell
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja \
    mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-openssl \
    mingw-w64-ucrt-x86_64-glib2 mingw-w64-ucrt-x86_64-gtk4 mingw-w64-ucrt-x86_64-libadwaita
# Ubuntu 24.04
sudo apt-get install build-essential cmake ninja-build pkg-config ca-certificates git \
    libsqlite3-dev libssl-dev libglib2.0-dev libgtk-4-dev libadwaita-1-dev
# Fedora
sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config git \
    sqlite-devel openssl-devel glib2-devel gtk4-devel libadwaita-devel
```

Then build and test:

```sh
cmake --preset windows-ucrt64-debug        # or linux-debug
cmake --build --preset windows-ucrt64-debug
ctest --preset windows-ucrt64-debug
```

Release presets are `windows-ucrt64-release` and `linux-release`. CI runs on GitLab
(`.gitlab-ci.yml`): Windows UCRT64, Ubuntu 24.04 and Fedora.

### Windows package

A self-contained Windows build (programs, every DLL they need, GTK resources and the licenses of
every library they use, bundled or compiled in) runs on machines without MSYS2:

```sh
cmake --preset windows-ucrt64-release
cmake --build --preset windows-ucrt64-release
cd build/windows-ucrt64-release && cpack   # VeriArchive-<version>-windows-x86_64.zip
```

The zip holds `bin`, `lib` and `share` at its root, with no folder of its own, so unzipping a new
version into the program folder updates it whatever the version number (decision 0038).
`cmake --install build/windows-ucrt64-release --prefix <folder> --component VeriArchive` installs
the same tree into a folder. Installing into a folder that holds an earlier install updates it in
place; files the install does not write, such as `bin/config.json` and the repository in
`bin/data`, are left as they are. Unzipped into a new folder instead, the program opens the
repository moved into its `bin/data` where nothing pins one (decision 0057). The
`veriarchive_package` test checks that the installed tree
runs with only Windows on `PATH` and never imports `msys-2.0.dll` (R-121), also after a second
install over the first, and that the zip unzips into an installed folder as such an update. It
also checks that the device identity reader, the one program that runs with administrator
permission, is in `bin` and imports only Windows' own DLLs, none that `bin` holds (it is linked
statically, decision 0047).

### Editor (clangd)

`.clangd` reads the compile database in `build/dev-clangd`. Make it on each machine (it is not
committed) with the host's debug preset:

```sh
cmake --preset windows-ucrt64-debug -B build/dev-clangd -DCMAKE_EXPORT_COMPILE_COMMANDS=ON   # or linux-debug
```

The Windows presets name the compiler by its target (`x86_64-w64-mingw32-g++`, the same program as
`g++`), so clangd knows the MinGW headers without further settings.

## Command line

```sh
veriarchive-cli repo init                       # create the repository (first run)
veriarchive-cli repo info
veriarchive-cli media list                      # volumes and the disks behind them
veriarchive-cli register K:\Backups\2026        # baseline a folder or volume root
veriarchive-cli verify --full K:\Backups\2026   # re-read and compare everything
veriarchive-cli verify --full <archive_uuid>    # find the archive on attached disks
veriarchive-cli archive list                    # last FULL verify, last verify, OVERDUE
veriarchive-cli archive compare <uuid_a> <uuid_b>   # does copy B hold what archive A holds?
veriarchive-cli history <uuid>
veriarchive-cli repo verify-history             # check the history hash chain, and the witnesses
veriarchive-cli repo backup --to \\nas\backup     # back up the repository (later: repo backup)
veriarchive-cli repo update                     # take what another computer backed up
veriarchive-cli repo update --from \\nas\backup   # after repo init: take another computer's repository
veriarchive-cli report <run_id> --out run.html  # the verification report of one run, as HTML
veriarchive-cli export-sha256sums <uuid> --out sums.txt   # sha256sum -c, run in the archive's root
```

More: `register --new-revision | --force-new-archive | --copy-of UUID | --write-media-copy |
--resume`, `verify --full ... --resume RUN_ID`,
`archive show | retire | relocate [--resume] | abandon-registration | abandon-relocation`, `export`, `import`,
`repo rebuild-index`, `repo backup [--replace] [--copy-witnesses]`, `repo update [--from FOLDER] [--newer-revision] [--take-backup]`.
Every command accepts `--json`. Exit codes: 0 passed, 2 passed with warnings, 3 failed, 4
incomplete, 10 usage, 11 repository, 12 needs an operator decision.

`archive compare` compares the manifests of two registered archives, typically an archive and its
copy on other media, entry by entry: presence, type and content (BLAKE3 and SHA-256), not metadata.
It reads no media and records nothing; the result is IDENTICAL (exit 0), IDENTICAL_WITH_WARNINGS
(2) or DIFFERENT (3). It compares what each registration read; a FULL verify of each archive
proves that its disk still holds it (decision 0020).

The repository location is resolved explicitly (`--repository`, `VERIARCHIVE_REPOSITORY`), then
from the pinned config, and only on first initialisation falls back to `<program>/data` or
`~/VeriArchive`. A configured location that is unavailable is an error, never a fallback. A
repository inside the config file's folder is pinned relative to it, so a portable program
folder with its `data` can be moved as a whole (decision 0019). Back up the repository: losing it
loses the verification history (see "Backing up the repository").

## Backing up the repository

The repository holds the only copy of the verification history: losing it loses every record of
what was verified and when. VeriArchive backs it up itself (decision 0059): in Settings, choose a
backup folder and press **Back up now**, or run `veriarchive-cli repo backup --to FOLDER` (the folder
is remembered; afterwards `repo backup` is enough). The window runs the backup as a job and stays
open.

- **Where.** A folder on another physical disk than the repository, or a network folder (NAS). A
  folder on the repository's own disk, or on a disk that holds a registered archive (retired ones
  included), is refused: one failure would take both, and whoever holds an archive disk must not
  hold its records too.
- **What.** `VeriArchive backup <id>` in that folder holds `data` (a complete copy of the
  repository), `config.json` (the config file) and `witnesses`. Only the latest backup is kept, and
  it is replaced only when the repository is sound and holds everything the backup holds. No backup
  is made while a registration, verification or relocation is unfinished.
- **Witnesses.** Every backup leaves a small witness file that is never removed: what the
  repository held then (its verifications, their hashes, every manifest). As the window starts, and
  with `repo verify-history`, VeriArchive checks that the repository still holds every witness, and
  names an older copy, a repository restored from an older backup, another repository, or a record
  that was changed.
- **Reminder.** Settings shows the last backup; Archives reminds you while something recorded is in
  no backup and the last backup is 30 days old or more, or there is none.

To restore, close the window, put the repository folder aside, and copy the backup's `data` folder
into the program's `bin` as `data` (with the backup's `config.json` beside it, where you changed the
policy). The program opens it as it starts (decision 0057) and checks the witnesses.

### Two computers

Two computers can take turns with one repository through one backup folder, such as a share on a
NAS (decision 0060). Set up the second computer from a backup, as `git init` and `git pull` do:
start the second program, press **Initialise repository**, choose the same backup folder in
Settings and press **Update from backup** (`repo init`, then `repo update --from FOLDER`); a
repository that records nothing yet takes the backup whole. Compare the **records check code** it
shows with the one Settings shows on the first computer (decision 0061). Or copy the backup's
`data` into the second program's `bin` by hand and choose the same backup folder there. Then, on each computer, update
from the backup before you work (Settings: **Update from backup**, or `repo update`) and back up
when you are done.

- An update only adds what the other computer recorded; nothing that this computer holds is
  changed or removed. The repository it replaces is kept beside it (`data.before-update-<time>`);
  only the latest such copy is kept.
- A new revision (a new baseline) comes in only where you take it explicitly
  (`repo update --newer-revision`; in the window, **Update and take the new revisions**), after its
  differences are listed.
- Verifications made on this computer before it was updated are joined after the backup's: their
  verification reports should be saved again, as the update says.
- Where both computers registered, relocated or retired something, nothing is merged: take the
  backup (`repo update --take-backup`; this computer's repository is put aside), or replace the
  backup with this computer's (`repo backup --replace`).
- While the backup is newer, the window asks before it registers, verifies or relocates.

Only you should be able to write the backup folder: whoever can write it can add verifications that
were never made.

## Graphical interface

`veriarchive-gui` uses GTK4 and libadwaita (decision 0046) and has five pages:

- **Archives**: view the status overview, filter the archive list and see where each archive is
  attached. The selected archive's details offer verification, cross-checking, new revisions,
  export, relocation and retirement, with a header that stays visible while scrolling.
  You can also verify all attached archives that need verification at once.
- **Devices**: view attached devices, their health, SMART data, volumes and archives.
- **Jobs**: view this window's jobs and unfinished operations started from any window or the CLI.
- **History**: view all archives' recorded runs and their result pages. For runs that reached a
  result, save a verification report from the result page.
- **Settings**: view the repository and the verification policy, and change the interface language.

Register Archive and Cross-check use dialogs (decision 0049). A cross-check treats neither archive
as the original, and its report lists each archive's last FULL verification.

Registration, verification, cross-checking, relocation and export run as jobs with progress
indicators. Stop ends a job. Interrupted registrations, verifications and relocations can be
resumed or abandoned on the Jobs page.

After a device moves to another USB enclosure, you must confirm that it is the same device before
a FULL verification, either by reading its own serial or by confirming it yourself. A device
whose own serial the archive knows is recognised however it is attached: taken out of its
enclosure and attached on SATA, it is FULL verified with no question (decision 0056). The
confirmation is recorded in the hash-chained history; the new enclosure or way of attaching is
recorded only if verification passes (decision 0047).

The GUI runs without administrator privileges. Only when you request the device's own serial
behind its enclosure, or SMART data from attached devices, does it start the device identity
reader (`veriarchive-device-identity.exe`, Windows only). Windows asks for administrator permission
each time. The reader reads the identity and SMART data of all attached devices, not their files.

The repository keeps each SMART reading. Devices and Archives flag devices whose latest reading
reports an alert, such as reallocated or pending sectors. Settings also offers an option to read
SMART at the start of each FULL verification and record it with the run (decision 0052).
The CLI never requests administrator permission.

Only the command line shows every revision of an archive (`archive show`), imports manifests
(`import`), writes a list for `sha256sum -c` (`export-sha256sums`), rebuilds the index
(`repo rebuild-index`), registers over a lost manifest (`register --lost-manifest`), chooses the
reading strategy (`--io hdd|ssd`) and writes `--json`.

## Interface language

The CLI and the GUI speak English and Traditional Chinese (decision 0017): `--lang en|zh-TW`,
then `VERIARCHIVE_LANG`, then `"language"` in the config file (the GUI's Settings page sets it),
then the system's display language. `--json` output and exit codes are always English.
