// What the cross-check dialog offers and its job reports
// (src/gui/compare_choices.*, decisions 0020, 0046 and 0049): B's list with
// the copies of A first, the B it starts with, the A=B refusal, the report cut
// to its listed differences, its words for a difference that take neither
// archive for the original, each archive's last FULL verification beside it,
// the toast, and the cross-check report as a file (decision 0055). Every
// archive below is sample data
// made up for the test (ARCH-SAMPLE-* labels, c0ffee00-... uuids, sample
// paths); none is of a real archive.
#include "test_support.h"

#include "gui/compare_choices.h"

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace {

using va::app::Language;
using va::app::Text;
using namespace std::chrono_literals;

// The time the reports are worded at (sample).
const auto now = std::chrono::sys_seconds{std::chrono::sys_days{std::chrono::year{2026} / 11 / 6}} + 10h;

// A sample FULL verification of `revision` that ended at 2026-11-02 08:00 UTC.
va::VerifyRunRecord full_run(std::uint32_t revision, std::string result)
{
    va::VerifyRunRecord run;
    run.run_id = "c0ffee00-0000-4000-9000-0000000000a1";
    run.revision = revision;
    run.mode = "FULL";
    run.started = "2026-11-02T07:00:00Z";
    run.finished = "2026-11-02T08:00:00Z";
    run.result = std::move(result);
    return run;
}

const va::Uuid original = "c0ffee00-0000-4000-8000-000000000c01";
const va::Uuid backup = "c0ffee00-0000-4000-8000-000000000c02";
const va::Uuid unrelated = "c0ffee00-0000-4000-8000-000000000c03";
const va::Uuid source = "c0ffee00-0000-4000-8000-000000000c04";

va::ArchiveStatus status(const va::Uuid& uuid, std::string label, std::optional<va::Uuid> copy_of)
{
    va::ArchiveStatus shown;
    shown.archive.archive_uuid = uuid;
    shown.archive.label = label;
    shown.archive.current_revision = 1;
    shown.archive.status = "REGISTERED";
    va::ManifestHeader header;
    header.archive_uuid = uuid;
    header.label = std::move(label);
    header.copy_of = std::move(copy_of);
    shown.header = std::move(header);
    return shown;
}

// In Archives' order: the original (itself a copy of `source`), an unrelated
// archive, its backup, and the source.
std::vector<va::ArchiveStatus> statuses()
{
    return {
        status(original, "ARCH-SAMPLE-1", source),
        status(unrelated, "ARCH-SAMPLE-2", std::nullopt),
        status(backup, "ARCH-SAMPLE-3", original),
        status(source, "ARCH-SAMPLE-4", std::nullopt),
    };
}

void copies_come_first()
{
    const auto all = statuses();
    // The archives recorded as its copies and the one it is a copy of, in
    // Archives' order, then the others, A itself included.
    CHECK(va::gui::copy_candidates(all, original) == (std::vector<va::Uuid>{backup, source, original, unrelated}));
    CHECK(va::gui::copy_candidates(all, unrelated) == (std::vector<va::Uuid>{original, unrelated, backup, source}));
    CHECK(va::gui::copy_candidates(all, backup) == (std::vector<va::Uuid>{original, unrelated, backup, source}));

    // B starts as a copy of A, or as the B asked for where it is not A.
    CHECK(va::gui::default_copy(all, original) == backup);
    CHECK(va::gui::default_copy(all, original, unrelated) == unrelated);
    CHECK(va::gui::default_copy(all, original, original) == backup);
    CHECK(va::gui::default_copy(all, unrelated) == original);
    CHECK(va::gui::default_copy(all, backup) == original);
    CHECK(!va::gui::default_copy({status(original, "ARCH-SAMPLE-1", std::nullopt)}, original));
}

void the_same_archive_is_refused()
{
    const Text english;
    const Text chinese(Language::TraditionalChinese);
    CHECK(va::gui::comparison_refusal(english, original, original) ==
          "A and B are the same archive; choose another archive as B.");
    CHECK(va::gui::comparison_refusal(chinese, original, original) == "A 與 B 是同一個封存；請選擇另一個封存作為 B。");
    CHECK(va::gui::comparison_refusal(english, original, std::nullopt) == "Choose the two archives to cross-check.");
    CHECK(!va::gui::comparison_refusal(english, original, backup));
}

void the_report_lists_at_most_its_differences()
{
    va::ArchiveComparison comparison;
    comparison.archive_a = original;
    comparison.archive_b = backup;
    comparison.label_a = "ARCH-SAMPLE-1";
    comparison.label_b = "ARCH-SAMPLE-3";
    comparison.revision_a = 1;
    comparison.revision_b = 2;
    comparison.created_a = "2026-11-01T08:00:00Z";
    comparison.created_b = "2026-11-02T08:00:00Z";
    comparison.entries_a = 2600;
    comparison.entries_b = 100;
    comparison.result = "DIFFERENT";
    for (int index = 0; index < 2500; ++index) {
        comparison.differences.push_back({"sample/file-" + std::to_string(index) + ".dat", "", "Missing", ""});
    }
    comparison.counts = {{"Missing", 2500}};
    const auto& shown = comparison;
    CHECK(va::gui::listed_differences == 2000);

    const Text english;
    const auto report = va::gui::comparison_report(english, shown, {}, {}, now);
    CHECK(report.starts_with("Cross-check: DIFFERENT\n"));
    CHECK(report.contains("\nA: ARCH-SAMPLE-1 (" + original + ") revision 1, recorded "));
    CHECK(report.contains("\nB: ARCH-SAMPLE-3 (" + backup + ") revision 2, recorded "));
    // Neither archive is taken for the original: an entry only A has.
    CHECK(report.contains("Differences: 2500  Only in A 2500\n"));
    CHECK(report.contains("Only in A  sample/file-1999.dat\n") && !report.contains("sample/file-2000.dat"));
    CHECK(report.contains("... and 500 more differences, not listed here\nSave report... lists every difference.\n"));
    CHECK(report.contains("\nA: not FULL verified yet\nB: not FULL verified yet\n"));
    CHECK(va::gui::comparison_report(Text(Language::TraditionalChinese), shown, {}, {}, now)
              .contains("\nA：尚未完整驗證\nB：尚未完整驗證\n"));
    // Different contents: no word on what the media hold.
    CHECK(!report.contains("To show that the media hold this content"));
    CHECK(report.contains("A cross-check compares what each registration read; it reads no media."));

    const Text chinese(Language::TraditionalChinese);
    CHECK(va::gui::comparison_report(chinese, shown, {}, {}, now).starts_with("核對完整性：不同\n"));
    CHECK(va::gui::comparison_failure_report(english, {"Cancelled", "the comparison was cancelled"}) ==
          "Not compared: the comparison was cancelled\n");
}

void differences_take_no_side()
{
    const Text english;
    const Text chinese(Language::TraditionalChinese);
    CHECK(va::gui::difference_words(english, "Missing") == "Only in A");
    CHECK(va::gui::difference_words(english, "New") == "Only in B");
    CHECK(va::gui::difference_words(english, "Modified") == "Differs");
    CHECK(va::gui::difference_words(chinese, "Missing") == "只在 A");
    CHECK(va::gui::difference_words(chinese, "New") == "只在 B");
    CHECK(va::gui::difference_words(chinese, "Modified") == "兩邊不同");
}

// Decision 0049: each archive's last FULL verification beside a cross-check,
// and what they show together where the two hold the same content.
void the_report_says_what_the_media_held()
{
    va::ArchiveComparison comparison;
    comparison.archive_a = original;
    comparison.archive_b = backup;
    comparison.label_a = "ARCH-SAMPLE-1";
    comparison.label_b = "ARCH-SAMPLE-3";
    comparison.revision_a = 1;
    comparison.revision_b = 2;
    comparison.created_a = "2026-11-01T08:00:00Z";
    comparison.created_b = "2026-11-02T08:00:00Z";
    comparison.entries_a = 6;
    comparison.entries_b = 6;
    comparison.same = 6;
    comparison.result = "IDENTICAL";
    const auto& shown = comparison;
    const Text english;
    const Text chinese(Language::TraditionalChinese);

    // Both passed a FULL verification of the revision cross-checked, neither
    // OVERDUE: both media held it then.
    const va::gui::VerifiedSide a{full_run(1, "PASSED"), false};
    const va::gui::VerifiedSide b{full_run(2, "PASSED_WITH_WARNINGS"), false};
    auto report = va::gui::comparison_report(english, shown, a, b, now);
    CHECK(report.contains("A and B hold the same entries, each with the same type and content.\n"));
    CHECK(report.contains("\nA: FULL VERIFY PASSED, 4 days ago, "));
    CHECK(report.contains("\nB: FULL VERIFY PASSED_WITH_WARNINGS, 4 days ago, "));
    CHECK(report.contains("Both media held this content at their last FULL verifications, neither of which is "
                          "overdue.\n"));
    CHECK(va::gui::comparison_report(chinese, shown, a, b, now).contains("\nA：完整驗證 通過，4 天前，"));

    // B's last FULL verification is of an earlier revision, and A is
    // OVERDUE: a FULL verification of each would show it.
    const va::gui::VerifiedSide stale_a{full_run(1, "PASSED"), true};
    const va::gui::VerifiedSide earlier_b{full_run(1, "PASSED"), false};
    report = va::gui::comparison_report(english, shown, stale_a, earlier_b, now);
    CHECK(report.contains("\nA: FULL VERIFY PASSED, 4 days ago, ") && report.contains(" · OVERDUE\n"));
    CHECK(report.contains("\nB: no FULL verification of revision 2 yet; the last, of revision 1: FULL VERIFY PASSED, "
                          "4 days ago, "));
    CHECK(report.contains("To show that the media hold this content, FULL verify ARCH-SAMPLE-1 and ARCH-SAMPLE-3.\n"));
    CHECK(va::gui::comparison_report(chinese, shown, stale_a, earlier_b, now)
              .contains("要證明媒體保有這些內容，請完整驗證 ARCH-SAMPLE-1 與 ARCH-SAMPLE-3。\n"));

    // A FAILED one shows nothing; one side never verified is named alone.
    const va::gui::VerifiedSide failed_a{full_run(1, "FAILED"), false};
    report = va::gui::comparison_report(english, shown, failed_a, b, now);
    CHECK(report.contains("To show that the media hold this content, FULL verify ARCH-SAMPLE-1.\n"));
    report = va::gui::comparison_report(english, shown, a, {}, now);
    CHECK(report.contains("\nB: not FULL verified yet\n"));
    CHECK(report.contains("To show that the media hold this content, FULL verify ARCH-SAMPLE-3.\n"));
}

// Decision 0055: the report as one HTML file, in the words of the report
// shown, and the name proposed for it. Sample data.
void the_report_is_saved_as_a_page()
{
    va::ArchiveComparison comparison;
    comparison.archive_a = original;
    comparison.archive_b = backup;
    comparison.label_a = "ARCH-SAMPLE-1";
    comparison.label_b = "ARCH-SAMPLE-3";
    comparison.revision_a = 1;
    comparison.revision_b = 2;
    comparison.created_a = "2026-11-01T08:00:00Z";
    comparison.created_b = "2026-11-02T08:00:00Z";
    comparison.entries_a = 6;
    comparison.entries_b = 6;
    comparison.same = 6;
    comparison.result = "IDENTICAL";
    const Text english;
    const Text chinese(Language::TraditionalChinese);
    const va::app::ReportMade made{"2026-11-06T10:00:00Z", "SAMPLE-PC", "9.9.9"};
    const va::gui::VerifiedSide a{full_run(1, "PASSED"), false};

    // The same: a whole page in the report's frame, the result in words in a
    // banner of its tone, both archives, and what the media held.
    const auto same = comparison;
    auto page = va::gui::comparison_report_html(english, same, a, {}, made);
    CHECK(page.starts_with("<!doctype html>\n<html lang=\"en\">") && page.ends_with("</main>\n</body>\n</html>\n"));
    CHECK(page.contains("<meta name=\"generator\" content=\"VeriArchive 9.9.9\">"));
    CHECK(page.contains("<title>Cross-check report · ARCH-SAMPLE-1 and ARCH-SAMPLE-3</title>"));
    CHECK(!page.contains("<script") && !page.contains("http"));
    CHECK(page.contains("<header class=\"banner tone-success\">") && page.contains("Cross-check: IDENTICAL</h1>"));
    CHECK(page.contains("<p>A and B hold the same entries, each with the same type and content.</p>"));
    CHECK(page.contains("<dd class=\"code\">" + original + "</dd>") && page.contains("<dd class=\"code\">" + backup + "</dd>"));
    CHECK(page.contains("<p class=\"dim\">No differences.</p>") && !page.contains("<table>"));
    CHECK(page.contains("<p>A: FULL VERIFY PASSED, 4 days ago, ") && page.contains("<p>B: not FULL verified yet</p>"));
    CHECK(page.contains("To show that the media hold this content, FULL verify ARCH-SAMPLE-3.</p>"));
    CHECK(page.contains(" on the computer SAMPLE-PC by VeriArchive 9.9.9.</p>"));
    CHECK(page.contains("A cross-check is not recorded in the repository: this file is the only record of this one"));
    // The same cross-check and the same time of making give the same bytes.
    CHECK(page == va::gui::comparison_report_html(english, same, a, {}, made));
    page = va::gui::comparison_report_html(chinese, same, a, {}, made);
    CHECK(page.contains("<html lang=\"zh-TW\">") && page.contains("核對完整性：相同</h1>") &&
          page.contains("<p class=\"kind\">VeriArchive・核對完整性報告</p>"));

    // Different: each difference in a table, every value escaped; every
    // difference, also beyond what the report shown lists.
    comparison.result = "DIFFERENT";
    comparison.same = 4;
    comparison.differences = {{"sample/<b>&\"one\".dat", "", "Missing", ""}, {"sample/two.dat", "stream", "Modified", ""}};
    comparison.counts = {{"Missing", 1}, {"Modified", 1}};
    auto different = comparison;
    page = va::gui::comparison_report_html(english, different, a, {}, made);
    CHECK(page.contains("<header class=\"banner tone-error\">") && page.contains("Cross-check: DIFFERENT</h1>"));
    CHECK(page.contains("<td class=\"code\">sample/&lt;b&gt;&amp;&quot;one&quot;.dat</td>") && !page.contains("<b>"));
    CHECK(page.contains(">Only in A</span>") && page.contains(">Differs</span>") &&
          page.contains("<td class=\"code\">sample/two.dat:stream</td>"));
    // How many of each, each in its pill, parted so that HTML keeps them apart.
    CHECK(page.contains("<p><span class=\"pill tone-error\">Only in A</span> 1 · "
                        "<span class=\"pill tone-error\">Differs</span> 1</p>"));
    // Different contents: no word on what the media hold.
    CHECK(!page.contains("To show that the media hold this content"));
    auto many = different;
    for (int index = 0; index < 2500; ++index) {
        many.differences.push_back({"sample/file-" + std::to_string(index) + ".dat", "", "New", ""});
    }
    page = va::gui::comparison_report_html(english, many, a, {}, made);
    CHECK(page.contains("<div class=\"value\">2502</div>"));
    CHECK(page.contains("<td class=\"code\">sample/file-2499.dat</td>") && !page.contains("not listed here"));

    // Entries whose content cannot be compared, IDENTICAL_WITH_WARNINGS: in
    // the warning tone, as the banner and the verification report have them.
    auto warned = comparison;
    warned.result = "IDENTICAL_WITH_WARNINGS";
    warned.same = 5;
    warned.differences = {{"sample/unread.dat", "", "Unbaselined", ""}};
    warned.counts = {{"Unbaselined", 1}};
    page = va::gui::comparison_report_html(english, warned, a, {}, made);
    CHECK(page.contains("<header class=\"banner tone-warning\">") &&
          page.contains("<td><span class=\"pill tone-warning\">Unbaselined</span></td>") &&
          !page.contains("pill tone-error"));
    // None of them differs: their count and their list are "Not proven the
    // same" (decision 0055, point 6), on the page and in the report shown.
    CHECK(page.contains("<div class=\"name\">Not proven the same</div>") &&
          page.contains("<h2>Not proven the same</h2>") && !page.contains("<h2>Differences</h2>"));
    CHECK(va::gui::comparison_report_html(chinese, warned, a, {}, made).contains("<h2>未證明相同</h2>"));
    CHECK(va::gui::comparison_report(english, warned, a, {}, now).contains("\nNot proven the same: 1  Unbaselined 1\n"));
    CHECK(va::gui::comparison_report(chinese, warned, a, {}, now).contains("\n未證明相同：1"));
    CHECK(page.contains("<h2>Differences</h2>") == false &&
          va::gui::comparison_report_html(english, different, a, {}, made).contains("<h2>Differences</h2>"));

    // The file the job keeps (JobShown::file): that page and that name.
    const auto file = va::gui::comparison_job_file(std::make_shared<const va::ArchiveComparison>(many), a, {});
    CHECK(file && file.page(chinese, made) == va::gui::comparison_report_html(chinese, many, a, {}, made));
    CHECK(file.name(english, made) == va::gui::comparison_report_file_name(english, many, made));
    CHECK(!va::gui::JobFile{});

    // The name proposed: both labels, the date it is made on and the result.
    const auto name = va::gui::comparison_report_file_name(english, same, made);
    CHECK(name.starts_with("ARCH-SAMPLE-1 and ARCH-SAMPLE-3 cross-check report 2026-11-0") &&
          name.ends_with(" IDENTICAL.html"));
    CHECK(va::gui::comparison_report_file_name(chinese, different, made).ends_with(" 不同.html"));
    CHECK(va::gui::comparison_report_file_name(chinese, same, made)
              .starts_with("ARCH-SAMPLE-1 與 ARCH-SAMPLE-3 核對完整性報告 2026-11-0"));
    auto slashed = same;
    slashed.label_a = "ARCH/SAMPLE:1";
    CHECK(va::gui::comparison_report_file_name(english, slashed, made).starts_with("ARCH_SAMPLE_1 and "));
}

void toasts_say_the_result()
{
    const Text english;
    const Text chinese(Language::TraditionalChinese);
    CHECK(va::gui::compared_toast(english, "Cross-check ARCH-SAMPLE-1 and ARCH-SAMPLE-3", "IDENTICAL") ==
          "Cross-check ARCH-SAMPLE-1 and ARCH-SAMPLE-3: IDENTICAL");
    CHECK(va::gui::compared_toast(chinese, "核對 ARCH-SAMPLE-1 與 ARCH-SAMPLE-3 的完整性", "DIFFERENT") ==
          "核對 ARCH-SAMPLE-1 與 ARCH-SAMPLE-3 的完整性：不同");
    CHECK(va::gui::not_compared_toast(chinese, "核對 A 與 B 的完整性", true) == "核對 A 與 B 的完整性：已停止");
    CHECK(va::gui::not_compared_toast(chinese, "核對 A 與 B 的完整性", false) == "核對 A 與 B 的完整性：未能核對");
}

} // namespace

void compare_choices_tests()
{
    copies_come_first();
    the_same_archive_is_refused();
    the_report_lists_at_most_its_differences();
    the_report_is_saved_as_a_page();
    differences_take_no_side();
    the_report_says_what_the_media_held();
    toasts_say_the_result();
}
