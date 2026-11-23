#include "gui/compare_choices.h"

#include "app/local_time.h"
#include "app/plain_words.h"
#include "common/time.h"
#include "gui/archive_rows.h"

#include <algorithm>
#include <format>

namespace va::gui {
namespace {

constexpr const char* note = "A cross-check compares what each registration read; it reads no media.";

// What the report says of one archive's last FULL verification, against the
// revision cross-checked: its result with its mode, how long ago and when;
// that it is OVERDUE; or that there is none of that revision yet.
std::string verified_line(const app::Text& text, const std::string& name, std::uint32_t revision,
    const VerifiedSide& side, std::chrono::sys_seconds now)
{
    if (!side.last_full) {
        return text.format("{}: not FULL verified yet", name);
    }
    const auto& run = *side.last_full;
    const auto age = age_words(text, run.finished, now);
    const auto when = app::local_time(run.finished, text);
    std::string line =
        run.revision == revision
            ? text.format("{}: {}, {}, {}", name, result_with_mode(text, run), age, when)
            : text.format("{}: no FULL verification of revision {} yet; the last, of revision {}: {}, {}, {}", name,
                  revision, run.revision, result_with_mode(text, run), age, when);
    if (side.overdue) {
        line = text.format("{} · {}", line, text("OVERDUE"));
    }
    return line;
}

// Whether a FULL verification shows that the media of an archive held the
// revision cross-checked: one of that revision passed, and is not OVERDUE.
bool media_shown(const VerifiedSide& side, std::uint32_t revision)
{
    return side.last_full && side.last_full->revision == revision && !side.overdue &&
           result_tone(side.last_full->result) != Tone::Error && side.last_full->result != "INCOMPLETE";
}

// Whether `status` is recorded as a copy of `reference`, or `reference` as a
// copy of it.
bool copy_of_each_other(const ArchiveStatus& status, const ArchiveStatus* reference)
{
    const auto& uuid = status.archive.archive_uuid;
    if (!reference || uuid == reference->archive.archive_uuid) {
        return false;
    }
    const auto records = [](const ArchiveStatus& copy, const Uuid& original) {
        return copy.header && copy.header->copy_of && *copy.header->copy_of == original;
    };
    return records(status, reference->archive.archive_uuid) || records(*reference, uuid);
}

} // namespace

std::vector<Uuid> copy_candidates(const std::vector<ArchiveStatus>& statuses, const Uuid& reference)
{
    const auto found = std::ranges::find(statuses, reference,
        [](const ArchiveStatus& status) -> const Uuid& { return status.archive.archive_uuid; });
    const ArchiveStatus* a = found != statuses.end() ? &*found : nullptr;
    std::vector<Uuid> copies;
    std::vector<Uuid> others;
    for (const auto& status : statuses) {
        (copy_of_each_other(status, a) ? copies : others).push_back(status.archive.archive_uuid);
    }
    copies.insert(copies.end(), others.begin(), others.end());
    return copies;
}

std::optional<Uuid> default_copy(
    const std::vector<ArchiveStatus>& statuses, const Uuid& reference, const std::optional<Uuid>& wanted)
{
    const auto listed = copy_candidates(statuses, reference);
    if (wanted && *wanted != reference && std::ranges::find(listed, *wanted) != listed.end()) {
        return wanted;
    }
    // The copies come first: the first archive other than A is a copy of A
    // where it has one.
    for (const auto& archive : listed) {
        if (archive != reference) {
            return archive;
        }
    }
    return std::nullopt;
}

std::optional<std::string> comparison_refusal(
    const app::Text& text, const std::optional<Uuid>& reference, const std::optional<Uuid>& copy)
{
    if (!reference || !copy) {
        return text("Choose the two archives to cross-check.");
    }
    if (*reference == *copy) {
        return text("A and B are the same archive; choose another archive as B.");
    }
    return std::nullopt;
}

VerifiedSide verified_side(const ArchiveStatus& status)
{
    return {status.last_full, status.full_overdue || status.any_overdue};
}

std::string difference_words(const app::Text& text, const std::string& status)
{
    if (status == "Missing") {
        return text("Only in A");
    }
    if (status == "New") {
        return text("Only in B");
    }
    if (status == "Modified") {
        return text("Differs");
    }
    return text(status);
}

std::string comparison_report(const app::Text& text, const ArchiveComparison& comparison, const VerifiedSide& a,
    const VerifiedSide& b, std::chrono::sys_seconds now)
{
    const auto differences = comparison.differences.size();
    const auto listed = std::min(differences, listed_differences);
    std::string body = text.format("Cross-check: {}", text(comparison.result)) + "\n";
    const bool same = comparison.result == "IDENTICAL" || comparison.result == "IDENTICAL_WITH_WARNINGS";
    if (comparison.result == "IDENTICAL") {
        body += text("A and B hold the same entries, each with the same type and content.") + "\n";
    } else if (comparison.result == "IDENTICAL_WITH_WARNINGS") {
        body += text("No entry differs, but the entries listed below are not proven the same.") + "\n";
    }
    body += "\n" +
            text.format("A: {} ({}) revision {}, recorded {}", comparison.label_a, comparison.archive_a,
                comparison.revision_a, app::local_time(comparison.created_a, text)) +
            "\n" +
            text.format("B: {} ({}) revision {}, recorded {}", comparison.label_b, comparison.archive_b,
                comparison.revision_b, app::local_time(comparison.created_b, text)) +
            "\n" +
            text.format("Entries: {} in A, {} in B, {} the same", comparison.entries_a, comparison.entries_b,
                comparison.same) +
            "\n" +
            // None of the entries of IDENTICAL_WITH_WARNINGS differs: their
            // content is not proven the same (decision 0055, point 6).
            (comparison.result == "IDENTICAL_WITH_WARNINGS" ? text.format("Not proven the same: {}", differences)
                                                            : text.format("Differences: {}", differences));
    for (const auto& [status, count] : comparison.counts) {
        body += "  " + difference_words(text, status) + " " + std::to_string(count);
    }
    body += "\n";
    if (!comparison.differences.empty()) {
        body += "\n";
        for (std::size_t index = 0; index < listed; ++index) {
            const auto& difference = comparison.differences[index];
            // "path:stream" names an alternate data stream, as Windows writes it.
            body += difference_words(text, difference.status) + "  " + difference.path +
                    (difference.stream.empty() ? "" : ":" + difference.stream) +
                    (difference.detail.empty()
                            ? ""
                            : "  " + text.parenthesized(text(app::item_detail_words(difference.detail)))) +
                    "\n";
        }
        if (differences > listed) {
            const auto more = differences - listed;
            // Two calls: the compiler checks each literal template against its value.
            body += (more == 1 ? text.format("... and {} more difference, not listed here", more)
                               : text.format("... and {} more differences, not listed here", more)) +
                    "\n" + text("Save report... lists every difference.") + "\n";
        }
    }
    // Decision 0049: whether each archive's media held the content
    // cross-checked, as its last FULL verification tells.
    body += "\n" + text("The last FULL verification of each, which tells whether its media held this content then:") +
            "\n" + verified_line(text, "A", comparison.revision_a, a, now) + "\n" +
            verified_line(text, "B", comparison.revision_b, b, now) + "\n";
    if (same) {
        std::vector<std::string> unshown;
        if (!media_shown(a, comparison.revision_a)) {
            unshown.push_back(comparison.label_a);
        }
        if (!media_shown(b, comparison.revision_b)) {
            unshown.push_back(comparison.label_b);
        }
        if (unshown.empty()) {
            body += text("Both media held this content at their last FULL verifications, neither of which is "
                         "overdue.") +
                    "\n";
        } else {
            const auto names = unshown.size() == 1 ? unshown.front() : text.format("{} and {}", unshown[0], unshown[1]);
            body += text.format("To show that the media hold this content, FULL verify {}.", names) + "\n";
        }
    }
    body += "\n" + text(note) + "\n";
    return body;
}

namespace {

// What the report says the result means, as comparison_report says it;
// nothing for DIFFERENT, whose differences say it.
std::string result_meaning(const app::Text& text, const std::string& result)
{
    if (result == "IDENTICAL") {
        return text("A and B hold the same entries, each with the same type and content.");
    }
    if (result == "IDENTICAL_WITH_WARNINGS") {
        return text("No entry differs, but the entries listed below are not proven the same.");
    }
    return {};
}

// The tone of a difference's pill, as the verification report tones the same
// statuses: what makes a cross-check DIFFERENT (an entry only in A, only in
// B, or that differs in content or type) in the error tone; an entry whose
// content cannot be compared (Unbaselined, MetadataMismatch), which makes it
// IDENTICAL_WITH_WARNINGS, in the warning tone.
app::Tone difference_tone(const std::string& status)
{
    return status == "Missing" || status == "New" || status == "Modified" || status == "TypeChanged"
               ? app::Tone::Error
               : app::Tone::Warning;
}

// A difference's words in a pill of its tone.
std::string difference_pill(const app::Text& text, const std::string& status)
{
    return std::string("<span class=\"pill tone-") + app::report_tone_name(difference_tone(status)) + "\">" +
           app::html_escaped(difference_words(text, status)) + "</span>";
}

// What the page calls the entries it lists: none of those of
// IDENTICAL_WITH_WARNINGS differs, their content is not proven the same
// (decision 0055, point 6); otherwise differences.
std::string listed_words(const app::Text& text, const std::string& result)
{
    return result == "IDENTICAL_WITH_WARNINGS" ? text("Not proven the same") : text("Differences");
}

app::Tone report_tone(const std::string& result)
{
    return result == "IDENTICAL"                 ? app::Tone::Success
           : result == "IDENTICAL_WITH_WARNINGS" ? app::Tone::Warning
                                                 : app::Tone::Error;
}

// <tag class="..."> words </tag> on a line of its own, the words escaped.
std::string element(std::string_view tag, std::string_view class_name, std::string_view words)
{
    std::string html = "<" + std::string(tag);
    if (!class_name.empty()) {
        html += " class=\"" + std::string(class_name) + "\"";
    }
    return html + ">" + app::html_escaped(words) + "</" + std::string(tag) + ">\n";
}

// One archive of the cross-check: its label, uuid, revision and when that
// revision was recorded, and how many entries it has.
std::string archive_fields(const app::Text& text, const std::string& heading, const std::string& label,
    const Uuid& uuid, std::uint32_t revision, const std::string& created, std::uint64_t entries)
{
    std::string html = element("h3", "", heading) + "<dl class=\"fields\">\n";
    const auto field = [&](const std::string& name, const std::string& value, bool code = false) {
        html += "<dt>" + app::html_escaped(name) + "</dt>" + element("dd", code ? "code" : "", value);
    };
    field(text("Archive"), label);
    field(text("Archive UUID"), uuid, true);
    field(text("Revision"), std::to_string(revision));
    field(text("Revision recorded"), app::local_time(created, text));
    field(text("Entries"), std::to_string(entries));
    return html + "</dl>\n";
}

} // namespace

std::string comparison_report_html(const app::Text& text, const ArchiveComparison& comparison,
    const VerifiedSide& a, const VerifiedSide& b, const app::ReportMade& made)
{
    const auto tone = report_tone(comparison.result);
    const auto both = text.format("{} and {}", comparison.label_a, comparison.label_b);
    // How long ago each FULL verification was, as of when the file is made.
    const auto now = parse_timestamp(made.at).value_or(std::chrono::sys_seconds{});

    std::string body = std::string("<header class=\"banner tone-") + app::report_tone_name(tone) + "\">\n";
    body += element("p", "kind", text.format("VeriArchive · {}", text("Cross-check report")));
    body += std::string("<h1><span class=\"mark\" aria-hidden=\"true\">") + app::report_tone_mark(tone) + "</span> " +
            app::html_escaped(text.format("Cross-check: {}", text(comparison.result))) + "</h1>\n";
    body += element("p", "archive", both);
    if (const auto meaning = result_meaning(text, comparison.result); !meaning.empty()) {
        body += element("p", "", meaning);
    }
    body += "</header>\n<div class=\"metrics\">\n";
    const auto metric = [&](const std::string& name, std::uint64_t value) {
        body += "<div class=\"metric\">" + element("div", "value", std::to_string(value)) + element("div", "name", name) +
                "</div>\n";
    };
    metric(text("Entries in A"), comparison.entries_a);
    metric(text("Entries in B"), comparison.entries_b);
    metric(text("The same in both"), comparison.same);
    metric(listed_words(text, comparison.result), comparison.differences.size());
    body += "</div>\n<section class=\"archives\">\n" + element("h2", "", text("Archives"));
    body += archive_fields(text, text("Archive A"), comparison.label_a, comparison.archive_a, comparison.revision_a,
        comparison.created_a, comparison.entries_a);
    body += archive_fields(text, text("Archive B"), comparison.label_b, comparison.archive_b, comparison.revision_b,
        comparison.created_b, comparison.entries_b);
    body += "</section>\n<section class=\"items\">\n" + element("h2", "", listed_words(text, comparison.result));
    if (comparison.differences.empty()) {
        body += element("p", "dim", text("No differences."));
    } else {
        // How many of each, each in its pill (HTML would fold the spaces that
        // part them in the report shown).
        std::string counts;
        for (const auto& [status, count] : comparison.counts) {
            counts += (counts.empty() ? "" : " · ") + difference_pill(text, status) + " " + std::to_string(count);
        }
        body += "<p>" + counts + "</p>\n";
        body += "<table>\n<thead><tr><th scope=\"col\">" + app::html_escaped(text("Status")) +
                "</th><th scope=\"col\">" + app::html_escaped(text("Path")) + "</th><th scope=\"col\">" +
                app::html_escaped(text("Detail")) + "</th></tr></thead>\n<tbody>\n";
        // Every difference: the file is the whole list (decision 0055).
        for (const auto& difference : comparison.differences) {
            // "path:stream" names an alternate data stream, as Windows writes it.
            body += "<tr><td>" + difference_pill(text, difference.status) + "</td><td class=\"code\">" +
                    app::html_escaped(difference.path + (difference.stream.empty() ? "" : ":" + difference.stream)) +
                    "</td><td>" +
                    app::html_escaped(
                        difference.detail.empty() ? std::string{} : text(app::item_detail_words(difference.detail))) +
                    "</td></tr>\n";
        }
        body += "</tbody>\n</table>\n";
    }
    // Decision 0049: whether each archive's media held the content
    // cross-checked, as its last FULL verification tells.
    body += "</section>\n<section class=\"media\">\n" + element("h2", "", text("Last FULL verifications"));
    body += element("p", "dim",
        text("The last FULL verification of each, which tells whether its media held this content then:"));
    body += element("p", "", verified_line(text, "A", comparison.revision_a, a, now));
    body += element("p", "", verified_line(text, "B", comparison.revision_b, b, now));
    if (comparison.result == "IDENTICAL" || comparison.result == "IDENTICAL_WITH_WARNINGS") {
        std::vector<std::string> unshown;
        if (!media_shown(a, comparison.revision_a)) {
            unshown.push_back(comparison.label_a);
        }
        if (!media_shown(b, comparison.revision_b)) {
            unshown.push_back(comparison.label_b);
        }
        if (unshown.empty()) {
            body += element("p", "tone-success",
                text("Both media held this content at their last FULL verifications, neither of which is overdue."));
        } else {
            const auto names = unshown.size() == 1 ? unshown.front() : text.format("{} and {}", unshown[0], unshown[1]);
            body += element("p", "tone-warning",
                text.format("To show that the media hold this content, FULL verify {}.", names));
        }
    }
    body += element("p", "dim", text(note)) + "</section>\n<footer>\n";
    // Two calls: the compiler checks each literal template against its values.
    body += element("p", "",
        made.computer.empty()
            ? text.format("Made {} by VeriArchive {}.", app::local_time(made.at, text), made.version)
            : text.format("Made {} on the computer {} by VeriArchive {}.", app::local_time(made.at, text),
                  made.computer, made.version));
    body += element("p", "",
        text("A cross-check is not recorded in the repository: this file is the only record of this one, and says "
             "what the manifests in the repository held when it was made. The file itself is not signed, so it "
             "cannot show a change made to it afterwards; to check it, cross-check the two archives again and "
             "compare the two reports."));
    body += "</footer>\n";
    return app::report_document(text, text.format("Cross-check report · {}", both), made.version, body);
}

std::string comparison_report_file_name(
    const app::Text& text, const ArchiveComparison& comparison, const app::ReportMade& made)
{
    std::string date;
    if (const auto at = parse_timestamp(made.at)) {
        const auto day = app::local_date(*at);
        date = std::format("{:04}-{:02}-{:02}", static_cast<int>(day.year()), static_cast<unsigned>(day.month()),
            static_cast<unsigned>(day.day()));
    }
    return app::report_file_name_of(text.format("{} and {} cross-check report {} {}", comparison.label_a,
        comparison.label_b, date, text(comparison.result)));
}

JobFile comparison_job_file(
    std::shared_ptr<const ArchiveComparison> comparison, const VerifiedSide& a, const VerifiedSide& b)
{
    JobFile file;
    file.page = [comparison, a, b](const app::Text& text, const app::ReportMade& made) {
        return comparison_report_html(text, *comparison, a, b, made);
    };
    file.name = [comparison](const app::Text& text, const app::ReportMade& made) {
        return comparison_report_file_name(text, *comparison, made);
    };
    return file;
}

std::string comparison_failure_report(const app::Text& text, const CompareFailure& failure)
{
    std::string body = text.format("Not compared: {}", text(failure.message)) + "\n";
    // Cancelling is the user's choice, not a fault of an archive or the repository.
    if (failure.failure_class != "Cancelled") {
        body += text.format("Failure: {}", text(app::failure_class_words(failure.failure_class))) + "\n";
    }
    return body;
}

std::string compared_toast(const app::Text& text, const std::string& title, const std::string& result)
{
    return text.format("{}: {}", title, text(result));
}

std::string not_compared_toast(const app::Text& text, const std::string& title, bool stopped)
{
    return stopped ? text.format("{}: {}", title, text("stopped")) : text.format("{}: {}", title, text("not compared"));
}

} // namespace va::gui
