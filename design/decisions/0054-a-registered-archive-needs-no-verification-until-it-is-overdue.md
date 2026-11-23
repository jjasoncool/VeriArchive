---
status: accepted
date: 2026-11-19
amends: HANDOFF §B17 (Archives shows a registered archive without a verification as "Registered, not verified yet", with when it was registered; its missing verification needs attention, and it is among those that Verify the attached archives that need it verifies, only once it is OVERDUE), decision 0046 (point 3: the result of a row and of the details' banner for an archive without a verification), decision 0049 (point 2: which archives need attention, and the tile's name; point 3: which archives the one-click verification verifies; point 5: the report's words for an archive without a FULL verification)
---

# A registered archive needs no verification until it is OVERDUE

The owner registered a 18.9 TiB volume, which read every file of it, and the window then listed the archive as "Never verified" (從未驗證), counted it among those that need attention, and offered a FULL verification of it at once, which would read the whole volume again. The owner took the registration for the verification, asked why the list still said never verified, started the FULL verification and stopped it after 3 seconds, as it made no sense (2026-11-19).

The owner's reasoning holds: at its registration, what the media holds is the baseline, as the registration read it and changes no file. And the engine already counts so: an archive without a verification is OVERDUE once a limit of the policy has passed since its registration (`ArchiveStatus`, R-105). Only the window said otherwise, since decision 0049: "never FULL verified" needed attention on the day of the registration.

## Decision (operator, 2026-11-19)

1. **A registered archive without a verification is "Registered, not verified yet"** (已註冊，尚未驗證): the result in its row and the heading of its details' banner, in no colour, as before. Its row says when it was registered ("Registered 3 days ago") where a verified one says "Last FULL verify 3 days ago". The banner says when it was registered, that the registration read the content and recorded it as the baseline, that a verification later tells whether the media still holds it, and after how many days without one the archive is OVERDUE: the shorter of the policy's two limits, which both count from the registration and of which the shorter fires first (180 days as the policy is first written). A verification that stopped (INCOMPLETE) reached no result and changes none of this.
2. **That it has no verification needs no attention, and the one-click verification leaves it out, until it is OVERDUE.** A device alert or a manifest that cannot be used needs attention as for any archive. The overview counts as needing attention an archive that is OVERDUE, whose row shows FAILED, with a device alert, or whose manifest cannot be used. Verify the attached archives that need it verifies those OVERDUE or last FAILED. FULL verify of its details is offered as before: the operator may verify whenever they like.
3. **The tile is "Not FULL verified yet"** (尚未完整驗證), and holds what it held: the archives without a FULL verification that reached a result. It is a group to look at, not one to act on. The cross-check's report says "A: not FULL verified yet" likewise.
4. **"Never verified" stays for an archive that is not registered**: one whose first registration has not finished, which has no baseline yet, and a retired one that was never verified. The details' empty Recent verifications and History's empty list of one archive say "Not verified yet." (尚未驗證。).
5. No change to the command line, the engine, the manifests, the database or `--json`: `archive list` says "never verified" as before, and the limits count as before.
6. **The version is 1.3.2.** The repository's schema stays at version 4.

## Why

A registration and a FULL verification read the same bytes; the difference is what they are compared with, and at the registration there is nothing yet to compare with. Calling the archive never verified an hour later was true of the history and false of what the operator knows: nothing told them that the day's reading counted for anything, and the overview asked for the same reading again. The policy's limits already say how long content may go without being read again, and counting them from the registration is what the engine does; the window now says what the engine counts.

The window says "registered, not verified yet", not "verified", because the history holds no verification and a report of one cannot be made: the claim "the media held this content" is recorded only by a verification (§A6), and the registration's own record is the manifest.

Rejected alternatives:

- Recording the registration as a FULL verification that PASSED: the history would hold a run that compared nothing, which a verification report and a cross-check's report would then cite as evidence.
- A second, shorter limit for the first verification after a registration (30 days): a third number in the policy for a reading that the limits already ask for; the owner chose the limits as they are.
- Removing the tile: the operator can still want to see which archives have no FULL verification.

## Consequences

- HANDOFF §B17: points 1 to 4.
- The user guides: the overview's count, the one-click verification, the tile's name, the row's result and line.
- Tests: the row's result and line and the banner of a registered archive without a verification, with a stopped verification, and of one whose first registration has not finished; the overview's count and the archives the one-click verification covers, before and once OVERDUE; the new texts in Chinese. The pictures of the user guides that show the tile or a sample archive without a verification (`02-archive-list.png` at least) show the earlier words until they are taken again (`tools/screenshots`).

### Interface terms (decision 0017)

| English | 繁體中文 |
|---|---|
| Registered, not verified yet | 已註冊，尚未驗證 |
| Registered 3 days ago | 3 天前註冊 |
| Not FULL verified yet | 尚未完整驗證 |
| Not verified yet. | 尚未驗證。 |
