// Decisions 0059 and 0060 in the window: the check of the backup folder (as the
// window starts, after a backup or an update, or on request), the choice of
// the backup folder, Back up now and Update from backup as jobs, Archives'
// banner, and the question before new work while the backup is newer.
#include "gui/gui_app.h"

#include "app/backup.h"
#include "app/local_time.h"
#include "common/time.h"
#include "common/utf8.h"
#include "gui/off_thread.h"
#include "platform/file_writer.h"

#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace va::gui {
namespace {

// The backup is newer than the repository, or both changed: Update from
// backup is offered, and new work is asked about first.
bool backup_ahead(const GuiState& state)
{
    const auto& check = state.backup_check;
    if (!check.standing) {
        return false;
    }
    const auto standing = check.standing->standing;
    return standing == Standing::BackupNewer || standing == Standing::VerificationsSince ||
           standing == Standing::BothChanged;
}

// The banner's button: what it does is kept on the banner.
enum class BannerAction { None, Update, BackUp };

std::string joined_lines(const app::Text& text, const std::vector<std::string>& lines)
{
    std::string joined;
    for (const auto& line : lines) {
        joined += "\n" + text(line);
    }
    return joined;
}

// What a check read, off the window's thread.
struct CheckRead {
    Report failure;
    std::string repository_uuid;
    std::filesystem::path folder;
    bool reached = false;
    std::optional<BackupStanding> standing;
    std::vector<std::string> differences;
};

// What Update from backup would take, read off the window's thread.
struct PlanRead {
    Report failure;
    std::string repository_uuid;
    std::filesystem::path folder;
    std::optional<UpdatePlan> plan;
};

// What Choose... read of the folder chosen, off the window's thread.
struct FolderRead {
    Report failure;
    std::filesystem::path chosen;
    std::optional<std::string> refused;
    std::optional<std::filesystem::path> before;
    std::size_t witnesses_before = 0;
    Timestamp latest_before;
};

void remember_folder(GuiState& state, const std::filesystem::path& folder, bool copy_from_before,
    const std::optional<std::filesystem::path>& before)
{
    if (!state.session) {
        return;
    }
    auto& session = *state.session;
    if (copy_from_before && before) {
        app::BackupPlatform platform;
        auto services = app::backup_services(session.context, platform, *session.writer, state.host.app_version);
        const auto copied = app::copy_witnesses(services, *before, folder);
        if (!copied) {
            show_message(state, [cause = copied.error().message](const app::Text& text) {
                return text.format("The witnesses could not be copied: {}", text(cause));
            });
            return;
        }
        show_toast(state, state.text.format("Copied {} witnesses into the new backup folder", *copied));
    }
    if (auto remembered = app::remember_backup_folder(session.context, *session.writer, folder); !remembered) {
        show_message(state, [cause = remembered.error().message](const app::Text& text) {
            return text.format("The backup folder could not be remembered: {}", text(cause));
        });
        return;
    }
    state.backup_check = {};
    check_backup(state);
}

// The summary of what an update takes, for its question.
std::string plan_summary(const app::Text& text, const UpdatePlan& plan, const std::filesystem::path& folder)
{
    std::string body = app::standing_message(text, plan.standing, folder);
    // Decision 0061: a repository that records nothing takes the backup whole:
    // what it holds, and the code to compare with the computer that made it.
    if (!plan.standing.takes_repository_uuid.empty()) {
        std::string archives;
        for (const auto& label : plan.archives_added) {
            archives += (archives.empty() ? "" : ", ") + label;
        }
        body += "\n\n" + text.format("Archives: {}", archives.empty() ? text("none") : archives);
        body += "\n" + text.format("Verifications recorded: {}", plan.runs.size());
        if (plan.standing.latest) {
            body += "\n\n" + app::records_check_code_line(text, plan.standing.latest->records.records_blake3) + "\n" +
                    text("Compare the records check code with the one that Settings (or repo info) shows on the "
                         "computer that made the backup: the same code, the same records.");
        }
        return body;
    }
    if (!plan.runs.empty()) {
        body += "\n\n" + text.format("Verifications in the backup that this repository does not hold: {}",
                             plan.runs.size());
        std::size_t shown = 0;
        for (const auto& incoming : plan.runs) {
            if (++shown > 8) {
                body += "\n" + text.format("and {} more", plan.runs.size() - 8);
                break;
            }
            body += "\n" + text.format("{} on {}, {}: {}", incoming.label,
                               incoming.run.host.empty() ? text("unknown computer") : incoming.run.host,
                               app::local_time(
                                   incoming.run.finished.empty() ? incoming.run.started : incoming.run.finished, text),
                               text(incoming.run.result));
        }
    }
    for (const auto& label : plan.archives_added) {
        body += "\n" + text.format("Archive added: {}", label);
    }
    for (const auto& label : plan.archives_retired) {
        body += "\n" + text.format("Archive retired: {}", label);
    }
    for (const auto& revision : plan.revisions) {
        std::string what;
        if (revision.difference) {
            for (const auto& [status, count] : revision.difference->counts) {
                what += (what.empty() ? "" : ", ") + text(status) + " " + std::to_string(count);
            }
            if (what.empty()) {
                what = text("no entry differs");
            }
        } else if (!revision.unlisted.empty()) {
            what = text.format("what it changes cannot be listed: {}", text(revision.unlisted));
        }
        body += "\n" + (revision.new_archive
                            ? text.format("New revision {} of {}, a new archive", revision.revision, revision.label)
                            : text.format("New revision {} of {}: {}", revision.revision, revision.label, what));
    }
    if (!plan.revisions.empty()) {
        body += "\n" + text("A new revision is a new baseline: one written to hide a change would make a changed disk "
                            "pass. Take it only where you know where it came from.");
    }
    if (!plan.joined.empty()) {
        body += "\n\n" + text.format("{} verifications of this repository are joined after the backup's; save their "
                                     "verification reports again.",
                             plan.joined.size());
    }
    if (plan.smart_reads_replaced > 0) {
        body += "\n" + text.format("{} SMART reads made here since the backup are replaced by the backup's.",
                           plan.smart_reads_replaced);
    }
    body += "\n\n" + text("The repository as it is now is kept beside it.");
    return body;
}

void run_update(GuiState& state, const UpdateRequest& request)
{
    if (!state.session) {
        return;
    }
    if (state.jobs.active() || state.job.running()) {
        tell(state.window, state.text,
            state.text("Wait for the jobs to end, or stop them, before updating from the backup: the update "
                       "replaces the repository's folder."));
        return;
    }
    struct Ended {
        bool updated = false;
        bool stopped = false;
        std::string taken_uuid;   // decision 0061: the repository taken whole
    };
    auto ended = std::make_shared<Ended>();
    JobSpec job;
    job.title = [](const app::Text& text) { return text("Update from backup"); };
    job.counting = Counting::Bytes;
    job.work = [&state, request, context = state.session->context, version = state.host.app_version,
                   ended](JobContext& run) -> Report {
        run.tone = JobTone::Error;
        app::BackupPlatform platform;
        auto writer = platform::make_file_writer();
        auto services = app::backup_services(context, platform, *writer, version);
        const auto outcome = update_from_backup(services, request, run.cancel, run.progress);
        if (!outcome) {
            if (outcome.error().kind == BackupFailure::Kind::Cancelled) {
                run.tone = JobTone::Stopped;
                ended->stopped = true;
            }
            return [message = outcome.error().message, details = outcome.error().details](const app::Text& text) {
                return text.format("Not updated: {}", text(message)) + joined_lines(text, details);
            };
        }
        run.tone = JobTone::Success;
        ended->updated = outcome->updated;
        if (outcome->updated && outcome->repository_uuid != context.repository_uuid) {
            ended->taken_uuid = outcome->repository_uuid;
        }
        return [taken = *outcome](const app::Text& text) {
            if (!taken.updated) {
                return text("Nothing to take: this repository holds what the backup holds.");
            }
            auto said = text.format("Updated the repository from the backup; the repository as it was is kept at {}.",
                path_to_utf8(taken.set_aside));
            if (!taken.joined.empty()) {
                std::string runs;
                for (const auto& run : taken.joined) {
                    runs += (runs.empty() ? "" : ", ") + run.run_id;
                }
                said += "\n" + text.format("Joined {} verifications of this repository after the backup's; their "
                                           "hashes in the history chain changed, so save their verification reports "
                                           "again: {}",
                                   taken.joined.size(), runs);
            }
            return said;
        };
    };
    job.done = [&state, ended](std::uint64_t id, const Report&) {
        guarded(
            [&] {
                show_toast(state,
                    ended->updated ? state.text("Updated from the backup")
                                   : (ended->stopped ? state.text("Update from backup: stopped")
                                                     : state.text("Not updated from the backup")),
                    ToastAction{state.text("Details"), [id](GuiState& state) { open_job_details(state, id); }});
                // Decision 0061: this repository took another one whole, whose
                // uuid it has now: opened again, as it starts.
                if (!ended->taken_uuid.empty() && state.session) {
                    auto writer = platform::make_file_writer();
                    if (auto recorded = app::record_taken_repository(state.session->context, *writer, ended->taken_uuid);
                        !recorded) {
                        show_message(state, [cause = recorded.error().message](const app::Text& text) {
                            return text.format("Warning: {}",
                                text.format("the config file could not record the repository taken: {}", text(cause)));
                        });
                    }
                    open_repository_session(state, false);
                    return;
                }
                // What the views show was read from the repository replaced.
                state.history_check.reset();
                refresh_archives(state);
                refresh_history(state);
                refresh_settings(state);
                check_backup(state);
            },
            [&](const Report& error) { show_archives_status(state, error); });
    };
    const auto& text = state.text;
    const auto title = job.title(text);
    const auto id = state.jobs.start(text, std::move(job));
    job_changed(state, id);
    show_toast(state, text.format("{}: started", title),
        ToastAction{text("Details"), [id](GuiState& state) { open_job_details(state, id); }}, ToastKind::Started);
}

} // namespace

void check_backup(GuiState& state)
{
    auto& check = state.backup_check;
    if (!state.session || check.reading) {
        return;
    }
    const auto folder = app::backup_folder(state.session->context);
    if (!folder) {
        check = {};
        check.done = true;
        refresh_settings(state);
        show_backup_banner(state);
        return;
    }
    check.reading = true;
    check.folder = folder;
    read_off_thread<CheckRead>(
        state,
        [context = state.session->context, folder = *folder, version = state.host.app_version]() {
            CheckRead read;
            read.repository_uuid = context.repository_uuid;
            read.folder = folder;
            std::error_code error;
            if (!std::filesystem::is_directory(folder, error)) {
                return read;
            }
            read.reached = true;
            app::BackupPlatform platform;
            auto writer = platform::make_file_writer();
            auto services = app::backup_services(context, platform, *writer, version);
            auto store = ArchiveStore::open_read_only(context.repo);
            if (!store) {
                read.failure = [cause = store.error().message](const app::Text& text) {
                    return text.format("The backup could not be checked: {}", text(cause));
                };
                return read;
            }
            auto standing = backup_standing(services, *store, folder);
            if (!standing) {
                read.failure = [cause = standing.error().message](const app::Text& text) {
                    return text.format("The backup could not be checked: {}", text(cause));
                };
                return read;
            }
            read.standing = std::move(*standing);
            if (auto witnesses = app::check_witnesses(services, *store, folder)) {
                read.differences = std::move(witnesses->differences);
            }
            return read;
        },
        [](GuiState& state, CheckRead& read) {
            auto& check = state.backup_check;
            check.reading = false;
            // A check of the repository open before says nothing of this one.
            if (!state.session || state.session->context.repository_uuid != read.repository_uuid) {
                return;
            }
            check.done = true;
            check.folder = read.folder;
            check.reached = read.reached;
            check.standing = std::move(read.standing);
            check.differences = std::move(read.differences);
            check.failure = std::move(read.failure);
            refresh_settings(state);
            show_backup_banner(state);
            show_history_chain(state);
        });
}

void show_backup_banner(GuiState& state)
{
    GtkWidget* banner = state.archives_page.backup_banner;
    if (!banner) {
        return;
    }
    const auto& text = state.text;
    auto action = BannerAction::None;
    std::string title;
    if (state.session && backup_ahead(state)) {
        action = BannerAction::Update;
        title = state.backup_check.standing->standing == Standing::BothChanged
                    ? text("Both this repository and its backup changed since they were last the same: see Update "
                           "from backup.")
                    : text("The backup is newer than this repository: update from it before you work here.");
    } else if (state.session) {
        if (auto store = ArchiveStore::open_read_only(state.session->context.repo)) {
            const auto last = app::last_backup(*store, current_timestamp());
            if (last.due) {
                action = BannerAction::BackUp;
                title = last.base ? text.format("Back up the repository: {}", app::last_backup_line(text, last))
                                  : text("This repository was never backed up: back it up.");
            }
        }
    }
    g_object_set_data(G_OBJECT(banner), "backup-action", GINT_TO_POINTER(static_cast<int>(action)));
    if (action == BannerAction::None) {
        adw_banner_set_revealed(ADW_BANNER(banner), FALSE);
        return;
    }
    adw_banner_set_title(ADW_BANNER(banner), title.c_str());
    adw_banner_set_button_label(ADW_BANNER(banner),
        action == BannerAction::Update ? text("Update from backup").c_str() : text("Back up now").c_str());
    adw_banner_set_revealed(ADW_BANNER(banner), TRUE);
}

GtkWidget* make_backup_banner(GuiState& state)
{
    GtkWidget* banner = adw_banner_new("");
    adw_banner_set_use_markup(ADW_BANNER(banner), FALSE);
    g_signal_connect(banner, "button-clicked", G_CALLBACK(+[](AdwBanner* banner, gpointer data) {
        auto& state = *static_cast<GuiState*>(data);
        const auto action =
            static_cast<BannerAction>(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(banner), "backup-action")));
        guarded(
            [&] {
                if (action == BannerAction::Update) {
                    start_update_from_backup(state);
                } else if (action == BannerAction::BackUp) {
                    start_backup(state, false);
                }
            },
            [&](const Report& report) { show_message(state, report); });
    }), &state);
    return banner;
}

void choose_backup_folder(GuiState& state)
{
    if (!state.window || !state.session) {
        return;
    }
    GtkFileDialog* chooser = gtk_file_dialog_new();
    gtk_file_dialog_set_title(chooser,
        state.text("Choose the backup folder: on another device than the repository and the archives, or a network "
                   "folder")
            .c_str());
    gtk_file_dialog_select_folder(chooser, state.window, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            auto& state = *static_cast<GuiState*>(data);
            GFile* folder = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(source), result, nullptr);
            g_object_unref(source);
            if (!folder) {
                return;  // cancelled
            }
            gchar* path = g_file_get_path(folder);
            g_object_unref(folder);
            if (!path || !state.window || !state.session) {
                g_free(path);
                return;
            }
            const auto chosen = path_from_utf8(path);
            g_free(path);
            const auto before = app::backup_folder(state.session->context);
            read_off_thread<FolderRead>(
                state,
                [context = state.session->context, chosen, before, version = state.host.app_version]() {
                    FolderRead read;
                    read.chosen = chosen;
                    read.before = before;
                    app::BackupPlatform platform;
                    auto writer = platform::make_file_writer();
                    auto services = app::backup_services(context, platform, *writer, version);
                    auto store = ArchiveStore::open_read_only(context.repo);
                    if (!store) {
                        read.failure = [cause = store.error().message](const app::Text& text) {
                            return text.format("The backup folder could not be checked: {}", text(cause));
                        };
                        return read;
                    }
                    read.refused = backup_folder_refused(services, *store, chosen);
                    if (before && before->lexically_normal() != chosen.lexically_normal()) {
                        const auto found = read_witnesses(*platform.files, backup_of(*before, context.repository_uuid));
                        read.witnesses_before = found.witnesses.size();
                        if (!found.witnesses.empty()) {
                            read.latest_before = found.witnesses.back().second.created;
                        }
                    }
                    return read;
                },
                [](GuiState& state, FolderRead& read) {
                    if (read.failure) {
                        show_message(state, read.failure);
                        return;
                    }
                    if (read.refused) {
                        tell(state.window, state.text,
                            state.text.format("This folder cannot hold the backup: {}", state.text(*read.refused)));
                        return;
                    }
                    if (read.witnesses_before == 0) {
                        remember_folder(state, read.chosen, false, read.before);
                        return;
                    }
                    const auto& text = state.text;
                    ask(state.window, text("Copy the witnesses?"),
                        text.format("The backup folder before, {}, holds {} witnesses, the latest of {}. A witness is "
                                    "checked only where it is: copy them into the new folder to keep checking them.",
                            path_to_utf8(*read.before), read.witnesses_before, app::local_time(read.latest_before, text)),
                        {{"keep", text("Don't copy")}, {"copy", text("Copy the witnesses")}},
                        [&state, chosen = read.chosen, before = read.before](const std::string& id) {
                            guarded([&] { remember_folder(state, chosen, id == "copy", before); },
                                [&](const Report& report) { show_message(state, report); });
                        });
                });
        },
        &state);
}

void start_backup(GuiState& state, bool replace)
{
    if (!state.session) {
        show_message(state, fixed_message("Open a repository first (Settings)."));
        return;
    }
    const auto folder = app::backup_folder(state.session->context);
    if (!folder) {
        choose_backup_folder(state);
        return;
    }
    struct Ended {
        bool backed_up = false;
        bool stopped = false;
        bool differs = false;
        std::string message;
        std::vector<std::string> details;
    };
    auto ended = std::make_shared<Ended>();
    JobSpec job;
    job.title = [](const app::Text& text) { return text("Back up the repository"); };
    job.counting = Counting::Bytes;
    job.work = [&state, folder = *folder, replace, context = state.session->context,
                   version = state.host.app_version, ended](JobContext& run) -> Report {
        run.tone = JobTone::Error;
        app::BackupPlatform platform;
        auto writer = platform::make_file_writer();
        auto services = app::backup_services(context, platform, *writer, version);
        const auto outcome =
            back_up_repository(services, BackupRequest{folder, context.config_file, replace}, run.cancel, run.progress);
        if (!outcome) {
            const auto& failure = outcome.error();
            if (failure.kind == BackupFailure::Kind::Cancelled) {
                run.tone = JobTone::Stopped;
                ended->stopped = true;
            }
            if (failure.kind == BackupFailure::Kind::Differs) {
                run.tone = JobTone::Warning;
                ended->differs = true;
            }
            ended->message = failure.message;
            ended->details = failure.details;
            return [message = failure.message, details = failure.details](const app::Text& text) {
                return text.format("Not backed up: {}", text(message)) + joined_lines(text, details);
            };
        }
        run.tone = outcome->replaced.empty() ? JobTone::Success : JobTone::Warning;
        ended->backed_up = true;
        return [made = *outcome](const app::Text& text) {
            auto said = text.format("Backed up the repository into {}: {} manifests, {} verifications.",
                            path_to_utf8(made.backup), made.manifests, made.written.records.runs) +
                        "\n" + text.format("Witness: {}", path_to_utf8(made.witness));
            for (const auto& replaced : made.replaced) {
                said += "\n" + text.format("Replaced a backup that this repository did not hold: {}", text(replaced));
            }
            return said;
        };
    };
    job.done = [&state, ended](std::uint64_t id, const Report&) {
        guarded(
            [&] {
                const auto& text = state.text;
                show_toast(state,
                    ended->backed_up ? text("Repository backed up")
                                     : (ended->stopped ? text("Backup: stopped") : text("Not backed up")),
                    ToastAction{text("Details"), [id](GuiState& state) { open_job_details(state, id); }});
                refresh_settings(state);
                check_backup(state);
                if (ended->differs) {
                    ask(state.window, text("The backup differs from this repository"),
                        text(ended->message) + joined_lines(text, ended->details),
                        {{"keep", text("Keep the backup")}, {"replace", text("Replace the backup anyway"), true}},
                        [&state](const std::string& id) {
                            if (id == "replace") {
                                guarded([&] { start_backup(state, true); },
                                    [&](const Report& report) { show_message(state, report); });
                            }
                        });
                }
            },
            [&](const Report& error) { show_archives_status(state, error); });
    };
    const auto& text = state.text;
    const auto title = job.title(text);
    const auto id = state.jobs.start(text, std::move(job));
    job_changed(state, id);
    show_toast(state, text.format("{}: started", title),
        ToastAction{text("Details"), [id](GuiState& state) { open_job_details(state, id); }}, ToastKind::Started);
}

void start_update_from_backup(GuiState& state)
{
    if (!state.session) {
        show_message(state, fixed_message("Open a repository first (Settings)."));
        return;
    }
    const auto folder = app::backup_folder(state.session->context);
    if (!folder) {
        choose_backup_folder(state);
        return;
    }
    if (state.backup_check.planning) {
        return;
    }
    // Reading the backup over a network takes a while: said at once, and in
    // Settings until it is done.
    state.backup_check.planning = true;
    refresh_settings(state);
    show_toast(state, state.text("Reading the backup folder..."), std::nullopt, ToastKind::Started);
    read_off_thread<PlanRead>(
        state,
        [context = state.session->context, folder = *folder, version = state.host.app_version]() {
            PlanRead read;
            read.repository_uuid = context.repository_uuid;
            read.folder = folder;
            app::BackupPlatform platform;
            auto writer = platform::make_file_writer();
            auto services = app::backup_services(context, platform, *writer, version);
            auto plan = plan_update(services, UpdateRequest{folder, false, false});
            if (!plan) {
                read.failure = [cause = plan.error().message](const app::Text& text) {
                    return text.format("The backup could not be read: {}", text(cause));
                };
                return read;
            }
            read.plan = std::move(*plan);
            return read;
        },
        [](GuiState& state, PlanRead& read) {
            state.backup_check.planning = false;
            refresh_settings(state);
            dismiss_toast(state);
            if (!state.session || state.session->context.repository_uuid != read.repository_uuid) {
                return;
            }
            if (read.failure) {
                show_message(state, read.failure);
                return;
            }
            const auto& text = state.text;
            const auto& plan = *read.plan;
            const auto standing = plan.standing.standing;
            if (standing != Standing::BackupNewer && standing != Standing::VerificationsSince &&
                standing != Standing::BothChanged) {
                tell(state.window, text, app::standing_message(text, plan.standing, read.folder));
                return;
            }
            std::vector<Answer> answers{{"cancel", text("Cancel")}};
            UpdateRequest request{read.folder, !plan.revisions.empty(), standing == Standing::BothChanged};
            if (standing == Standing::BothChanged) {
                answers.push_back({"update", text("Take the backup"), true});
            } else if (!plan.revisions.empty()) {
                answers.push_back({"update", text("Update and take the new revisions")});
            } else {
                answers.push_back({"update", text("Update from backup")});
            }
            ask(state.window, text("Update from backup"), plan_summary(text, plan, read.folder), std::move(answers),
                [&state, request](const std::string& id) {
                    if (id == "update") {
                        guarded([&] { run_update(state, request); },
                            [&](const Report& report) { show_message(state, report); });
                    }
                });
        });
}

void before_new_records(GuiState& state, std::function<void(GuiState&)> go_on)
{
    if (!backup_ahead(state) || !state.window) {
        go_on(state);
        return;
    }
    const auto& text = state.text;
    const auto& check = state.backup_check;
    ask(state.window, text("The backup is newer than this repository"),
        app::standing_message(text, *check.standing, check.folder.value_or(std::filesystem::path{})) + "\n\n" +
            text("Continuing records here what the backup does not hold: the two then differ, and one has to be "
                 "chosen later."),
        {{"cancel", text("Cancel")}, {"continue", text("Continue anyway")}, {"update", text("Update from backup")}},
        [&state, go_on = std::move(go_on)](const std::string& id) {
            guarded(
                [&] {
                    if (id == "update") {
                        start_update_from_backup(state);
                    } else if (id == "continue") {
                        go_on(state);
                    }
                },
                [&](const Report& report) { show_message(state, report); });
        });
}

} // namespace va::gui
