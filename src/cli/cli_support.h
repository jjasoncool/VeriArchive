#pragma once
// Shared pieces of the command-line interface: argument parsing, exit codes
// (HANDOFF §B16), repository opening, and text/JSON output.
#include "app/app_context.h"
#include "app/progress_estimate.h"
#include "app/text.h"
#include "app/typed_path.h" // IWYU pragma: export (paths and roots typed on the command line, as in the GUI)
#include "core/interfaces.h"
#include "core/engine/candidates.h"
#include "core/engine/compare_archives.h"
#include "core/engine/device_alerts.h"
#include "core/repository/archive_store.h"
#include "core/repository/repository.h"

#include <chrono>
#include <initializer_list>

#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace va::cli {

namespace exit_code {
inline constexpr int passed = 0;
inline constexpr int passed_with_warnings = 2;
inline constexpr int failed = 3;
inline constexpr int incomplete = 4;
inline constexpr int usage = 10;
inline constexpr int repository = 11;
inline constexpr int identity_decision = 12;
} // namespace exit_code

// Command line split into global options, the command words, and the
// command's own options. Every command accepts --json (§B16).
struct Arguments {
    bool json = false;
    std::optional<std::filesystem::path> config;
    std::optional<std::filesystem::path> repository;
    std::optional<std::string> language;          // --lang en | zh-TW
    app::Text text;                               // messages in the chosen language (decision 0017)
    std::vector<std::string> words;               // e.g. {"repo", "info"} or {"verify", "<uuid>"}
    std::map<std::string, std::string> values;    // e.g. {"--label", "ARCH-0001"}
    std::set<std::string> flags;                  // e.g. {"--full"}

    bool has(const std::string& flag) const { return flags.contains(flag); }
    std::optional<std::string> value(const std::string& option) const;
};

// Splits the command line. Known value options (--config, --lang, --label, ...)
// take the next word as their value; any other "--name" is a flag. On a usage
// error `error` is set (the first one only). The result still carries the
// --lang and --config that were read, so the error itself is shown in the
// chosen language (decision 0017).
Arguments parse_arguments(const std::vector<std::string>& raw, std::string& error);

// A command's failure: the exit code to return and a message for the user,
// written in English; report_failure() translates it for text output.
struct Failure {
    int code;
    std::string message;
};

// Everything a command needs: the resolved repository context and the
// platform services, created once here (the composition root, R-05).
struct Session {
    AppContext context;
    std::unique_ptr<IFileWriter> writer;
    // repo rebuild-index: the database put aside and made again (decision 0036).
    std::optional<ReplacedDatabase> replaced_database;
};

// Resolves and opens (or initialises) the repository per HANDOFF §B7.4;
// `rebuild`: for repo rebuild-index, which makes a database that is missing,
// empty, not a database or damaged again (decision 0036). Where the open fails
// once it has resolved RepositoryRoot, `resolved`, when given, is set to it
// (app::SessionFailure::repository), so that `repo info` names the copies of
// its database kept before upgrades there (decision 0032).
std::expected<Session, Failure> open_session(const Arguments& arguments, bool initialise, bool rebuild = false,
    std::optional<RepositoryLayout>* resolved = nullptr);

// A usage failure when the command received an option it does not accept.
std::optional<Failure> check_options(const Arguments& arguments,
    std::initializer_list<std::string_view> flags, std::initializer_list<std::string_view> values);

// Whether `word` on the command line names the archive `uuid`: the full uuid,
// or a prefix of at least 8 characters.
bool names_archive(const Uuid& uuid, const std::string& word);

// The archive a command names (see names_archive). A usage failure when no
// archive or more than one matches.
std::expected<Uuid, Failure> find_archive_uuid(ArchiveStore& store, const std::string& word);

// Operating system, host name and version for manifests and history.
HostInfo host_info();

// This program's version ("1.0.0"), as manifests and history record it.
std::string program_version();

// What a progress line counts: files read and hashed (register, verify,
// relocate), manifest entries compared (archive compare, which reads no
// file content and so reports no bytes), manifests read (repo
// rebuild-index), or one manifest's entries read and then its bytes copied
// (import, export).
enum class ProgressUnit { files, entries, manifests, manifest, copied_manifests };

// Progress on stderr, one line rewritten in place, at most five updates a
// second besides the one that completes the count; silent in --json mode. Hashing shows the share done by bytes, the
// speed and an estimate of the time left (app::ProgressEstimate).
class CliProgress final : public IProgressSink {
public:
    explicit CliProgress(const Arguments& arguments, ProgressUnit unit = ProgressUnit::files)
        : quiet_(arguments.json), text_(arguments.text), unit_(unit)
    {
    }
    ~CliProgress() override { finish(); }
    void on_progress(const Progress& progress) override;
    // Shows a message for a step that reports no progress of its own, such as
    // loading manifests; the next report replaces it.
    void show(const std::string& message);
    // Writes `line` on a line of its own above the progress, which the next
    // report shows again: something the operator should see while the
    // operation runs, such as a device alert (decision 0044).
    void say(const std::string& line);
    // What an operation is told of the devices it reads: the alert of each
    // device whose health alerts, said as above (decision 0044). Nothing in
    // --json mode, whose document gives each device's health.
    DevicesObserved device_alerts();
    void finish();

private:
    // Replaces the line shown with `line`, blanking what is left of a longer one.
    void write(const std::string& line);

    bool quiet_;
    app::Text text_;
    ProgressUnit unit_;
    // The engines report regularly (hashing five times a second), so a long
    // silence is a pause, such as the computer sleeping.
    app::ProgressEstimate estimate_{app::ProgressEstimate::Reports::regular};
    app::StatusLine line_;  // nothing is written to it in --json mode
    std::chrono::steady_clock::time_point last_{};
};

// Output helpers: text goes to stdout line by line; JSON is printed once and
// stays in English. Warnings and failures are translated for text output.
void print_json(const nlohmann::json& document);
void print_warning(const app::Text& text, const std::string& message);
// "note: ..." on stderr, as the notes of an open are said (decision 0032).
void print_note(const app::Text& text, const std::string& message);

// Two compared archives, or two revisions of one (decision 0058's import of a
// newer revision), as `archive compare` gives them: in --json, and as text on
// stdout (archive_commands.cpp).
nlohmann::json comparison_json(const ArchiveComparison& comparison);
void print_comparison(const app::Text& text, const ArchiveComparison& comparison);
int report_failure(const Arguments& arguments, const Failure& failure);

} // namespace va::cli
