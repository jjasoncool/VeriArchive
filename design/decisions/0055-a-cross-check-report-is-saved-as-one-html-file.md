---
status: accepted
date: 2026-11-19
amends: HANDOFF §B17 (the details of a cross-check's job have Save report..., which saves its report as one HTML file), decision 0048 (the frame and style of the verification report are those of every report file; a cross-check has a report file of its own), decision 0049 (point 5: the cross-check's report can be saved; the entries of a cross-check with warnings are "Not proven the same")
---

# A cross-check report is saved as one HTML file

A cross-check's report shows in the details of its job and nowhere else: it is not recorded in the repository, and is gone once the window closes or the ended jobs are cleared. The owner cross-checks a copy with its original to have proof that the two hold the same content, and wrote such a report by hand before (2026-10-15). The owner asked whether a cross-check needs a report (2026-11-19), and chose the file, saved when the cross-check has ended, over recording cross-checks in the history.

## Decision (operator, 2026-11-19)

1. **Save report... in the details of a cross-check's job**, once it ended with a result (IDENTICAL, IDENTICAL_WITH_WARNINGS, DIFFERENT), beside View result's place and Close. Like View result, it closes the details first, so that the toast that says how the save ended, with Open, shows on the window and not under them. It asks where to save as the verification report does (decision 0048): the save dialog proposes "ARCH-0001 and ARCH-0002 cross-check report 2026-11-19 IDENTICAL.html" (both labels, the local date the file is made on, the result) in the folder the last report went to, and asks before it replaces a file. A cross-check that was stopped or could not run has no report to save.
2. **The file says what the report shown says, in the same words**, as one self-contained HTML file in the frame and style of the verification report (`app::report_document`: UTF-8, its language set, one inline style for the screen, light and dark, and for A4 printing; no script, nothing loaded; every value escaped): the result in a banner of its tone with what it means; how many entries A and B have, how many are the same and how many differ; A and B each with its label, uuid, revision, when that revision was recorded and its entries; every difference in a table, each in a pill of its tone as the verification report tones the same statuses (Only in A, Only in B and Differs, which make the result DIFFERENT, in the error tone; an entry whose content cannot be compared, which makes it IDENTICAL_WITH_WARNINGS, in the warning tone), under how many there are of each: the report shown lists at most 2 000 and says that Save report... lists every one (operator, 2026-11-19: the list on screen may be cut, and that the file is whole is what it is saved for); each archive's last FULL verification, as Archives listed it when the cross-check started and worded as of when the file is made, and what they show together (decision 0049); that a cross-check reads no media.
3. **The file is the only record of the cross-check, and says so.** Its footer says when, on which computer and by which version it was made, that a cross-check is not recorded in the repository, that the file is not signed, and that it is checked by cross-checking the two archives again. The same cross-check and the same time of making give the same bytes.
4. **Never into the root of an attached archive**, as the verification report (decision 0048): refused in a message, as the latest read of the attached devices found the roots, and again as the folder's volume is when the file is written.
5. No change to the command line, the engine, the manifests, the database or `--json`: `archive compare --json` gives every difference, as before.
6. **The entries of a cross-check that found the same with warnings are "Not proven the same"** (未證明相同; operator, 2026-11-23), not "Differences": the report shown says "Not proven the same: 2", and the file's count and the heading of its list say so too. None of them differs; their content cannot be compared (Unbaselined, MetadataMismatch), so it is not proven the same, as the result's own words say. A DIFFERENT cross-check keeps "Differences". The command line, whose report names neither, is unchanged.
7. **The version is 1.3.3.** The repository's schema stays at version 4.

## Why

A verification is recorded, so its report can be made again at any time; a cross-check is not, so a report that cannot be saved is lost with the window. What the owner wants of a cross-check is something to keep and to hand on: that the copy held what the original held, and what each medium last showed. The report shown already says all of it; the file is that report on paper.

Saving it when it ended, without a record in the repository, needs no change of the database and no new chain of evidence: a cross-check compares manifests that the repository holds, so it can be made again from the same revisions and gives the same result. The file says that it is the only record, so that nobody takes it for a copy of something the repository keeps.

Rejected alternatives:

- Recording cross-checks in the history, so that their reports can be made again: a new table and a place in the history chain for something that the manifests reproduce; the owner chose the simpler way first.
- Cutting the file's list as the report shown is cut (first written so, changed by the operator the same day): the list on screen is cut so that the window stays usable, and a file that is cut as well leaves no complete list outside the command line. The cost is taken: the job keeps every difference until the ended jobs are cleared, and a cross-check of two unrelated archives with millions of entries makes a file of hundreds of megabytes that a browser opens slowly.
- A report of a cross-check that was stopped or refused: it reached no result, as an INCOMPLETE verification has no report (decision 0048).

## Consequences

- HANDOFF §B17: points 1 to 4.
- The user guides: Save report... of a cross-check, in "Cross-checking an archive and its copy".
- `app::report_document`, `report_tone_name`, `report_tone_mark` and `report_file_name_of` are what the two report files share; the verification report's bytes are unchanged.
- Tests: the page of a cross-check that found the same and of one that found differences (its frame, the banner's tone and words, both archives, the differences escaped, every one of 2 502, the media, the footer, the same bytes for the same input, in Chinese), and the name proposed. The smoke test makes the file of a sample cross-check with more differences than the report shown lists, and of one whose entries cannot be compared, as its job keeps it, in the window's language, and checks them (2026-11-23: its page, light and dark, was looked at in a browser). That the button shows for an ended cross-check, the save dialog and the refusal in an archive's root are reviewed, not tested; not yet tried by hand in the window.

### Interface terms (decision 0017)

| English | 繁體中文 |
|---|---|
| Cross-check report | 核對完整性報告 |
| Save the cross-check report | 儲存核對完整性報告 |
| Entries in A, Entries in B, The same in both, Differences | A 的項目數、B 的項目數、兩邊相同、差異 |
| Revision recorded | 版次的記錄時間 |
| No differences. | 沒有差異。 |
| Not proven the same (the entries of IDENTICAL_WITH_WARNINGS) | 未證明相同 |
| Last FULL verifications | 最近一次的完整驗證 |
