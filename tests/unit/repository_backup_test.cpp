#include "test_support.h"

#include "engine_fixture.h"

#include "app/app_context.h"
#include "app/backup.h"
#include "common/time.h"
#include "common/utf8.h"
#include "core/engine/repository_backup.h"

#include <sqlite3.h>

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <string>
#include <system_error>

// Decisions 0059 and 0060: the repository's backup, its witnesses, and two
// computers that take turns through it. SAMPLE DATA: every repository, folder,
// device and record here is made by the tests, in temporary folders.

namespace {

// A temporary folder of its own (a backup folder, or a second computer's).
struct Place {
    std::filesystem::path root;
    Place()
    {
        root = std::filesystem::temp_directory_path() /
               ("va-backup-SAMPLE-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
    }
    ~Place()
    {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
    Place(const Place&) = delete;
    Place& operator=(const Place&) = delete;
};

// A clock that moves a second each time it is read, so that every backup's
// witness has a name of its own.
std::function<va::Timestamp()> ticking()
{
    auto seconds = std::make_shared<int>(0);
    return [seconds]() { return std::format("2026-12-18T05:{:02}:{:02}Z", *seconds / 60, (*seconds)++ % 60); };
}

va::BackupServices services_of(test::EngineFixture& fixture, const va::RepositoryLayout& layout,
    const std::function<va::Timestamp()>& clock)
{
    return va::BackupServices{*fixture.repository.files, *fixture.repository.writer, fixture.media, layout,
        fixture.repository.context.repository_uuid, "0.1.0", {}, clock};
}

// A registered and verified archive in the fixture's repository.
va::Uuid registered_and_verified(test::EngineFixture& fixture)
{
    fixture.archive.add_file("a.txt", "a (sample data)");
    fixture.archive.add_file("photos/b.jpg", "b (sample data)");
    const auto registered = fixture.register_root(fixture.archive.root());
    CHECK(registered.has_value());
    CHECK(fixture.verify(fixture.archive.root()).has_value());
    return registered ? registered->archive_uuid : va::Uuid{};
}

std::size_t witness_count(test::EngineFixture& fixture, const std::filesystem::path& folder)
{
    return va::read_witnesses(*fixture.repository.files,
               va::backup_of(folder, fixture.repository.context.repository_uuid))
        .witnesses.size();
}

// A verification made on the computer of `layout`, recorded as a
// verification records one: its run and its media evidence (sample data).
void verified_on(const va::RepositoryLayout& layout, const std::string& repository_uuid, const va::Uuid& archive,
    const std::string& run_id)
{
    auto store = va::ArchiveStore::open(layout);
    CHECK(store.has_value());
    if (!store) {
        return;
    }
    const auto recorded = store->write_transaction([&]() -> std::expected<void, va::IoError> {
        va::VerifyRunRecord run;
        run.run_id = run_id;
        run.archive_uuid = archive;
        run.revision = 1;
        run.mode = "FULL";
        run.started = "2026-12-18T06:00:00Z";
        run.finished = "2026-12-18T06:00:01Z";
        run.result = "PASSED";
        run.host = "SAMPLE-COMPUTER";
        run.counts_json = "{}";
        if (auto appended = store->append_verify_run(run, repository_uuid); !appended) {
            return std::unexpected(appended.error());
        }
        return store->insert_evidence({archive, run_id, run.started, "{}", "MATCH", ""});
    });
    CHECK(recorded.has_value());
}

// The record of a verification that runs now (sample): never recorded, and
// it said it worked a moment ago, so Jobs lists it as unfinished.
std::string running_verification(const va::Uuid& archive, std::uint32_t revision)
{
    const auto now = va::current_timestamp();
    return std::format(
        R"({{"archive_uuid":"{}","revision":{},"started":"{}","updated":"{}"}})", archive, revision, now, now);
}

void sql_on(const std::filesystem::path& database, const char* sql)
{
    sqlite3* connection = nullptr;
    const auto name = database.u8string();
    sqlite3_open(reinterpret_cast<const char*>(name.c_str()), &connection);
    CHECK(sqlite3_exec(connection, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(connection);
}

std::size_t put_aside(const std::filesystem::path& root)
{
    std::size_t count = 0;
    const auto prefix = root.filename().string() + ".before-update-";
    for (const auto& entry : std::filesystem::directory_iterator(root.parent_path())) {
        if (entry.path().filename().string().starts_with(prefix)) {
            ++count;
        }
    }
    return count;
}

// The witness format is fixed (decision 0059, point 4): its keys in
// alphabetical order, one line, and read back as written.
void a_witness_has_a_fixed_form()
{
    va::Witness witness;
    witness.repository_uuid = "c0ffee00-0000-4000-8000-000000000059";
    witness.created = "2026-12-18T05:00:00Z";
    witness.app_version = "1.3.7";
    witness.records.runs = 2;
    witness.records.evidence = 3;
    witness.records.last_row_hash = "ab";
    witness.records.items_blake3 = "cd";
    witness.records.records_blake3 = "ef";
    witness.records.manifests = {{"c0ffee00-0000-4000-8000-000000000001", 1, "11", "22"}};
    const auto text = va::witness_json(witness);
    CHECK(text ==
          "{\"app_version\":\"1.3.7\",\"created\":\"2026-12-18T05:00:00Z\",\"evidence\":3,"
          "\"format\":\"veriarchive-witness\",\"items_blake3\":\"cd\",\"last_row_hash\":\"ab\","
          "\"manifests\":[{\"archive_uuid\":\"c0ffee00-0000-4000-8000-000000000001\",\"body_blake3\":\"22\","
          "\"header_blake3\":\"11\",\"revision\":1}],\"records_blake3\":\"ef\","
          "\"repository_uuid\":\"c0ffee00-0000-4000-8000-000000000059\",\"runs\":2,\"version\":1}\n");
    const auto read = va::parse_witness(text);
    CHECK(read && read->repository_uuid == witness.repository_uuid && read->created == witness.created &&
          read->records.runs == 2 && read->records.evidence == 3 && read->records.manifests == witness.records.manifests &&
          read->records.records_blake3 == "ef");
    CHECK(!va::parse_witness("{\"format\":\"veriarchive-witness\",\"version\":2}"));
    CHECK(!va::parse_witness("not a witness"));
}

// Decision 0059: a backup holds a complete repository, the config file, and a
// witness; the repository records it, and stands up to date with it.
void a_backup_holds_the_repository_and_leaves_a_witness()
{
    test::EngineFixture fixture;
    const auto archive = registered_and_verified(fixture);
    Place nas;
    {
        std::ofstream(fixture.repository.context.config_file) << "{}\n";
    }
    auto services = services_of(fixture, fixture.repository.context.repo, ticking());
    const auto made = va::back_up_repository(services, {nas.root, fixture.repository.context.config_file, false},
        test::not_cancelled(), test::no_progress());
    CHECK(made.has_value());
    if (!made) {
        std::cerr << "  backup: " << made.error().message << '\n';
        return;
    }
    const auto backup = va::backup_of(nas.root, fixture.repository.context.repository_uuid);
    CHECK(made->backup == backup && made->manifests == 1 && made->written.records.runs == 1);
    CHECK(std::filesystem::exists(backup / "data" / "repository.json"));
    CHECK(std::filesystem::exists(backup / "data" / "veriarchive.db"));
    CHECK(std::filesystem::exists(backup / "data" / "manifests" / archive / "r0001.vam"));
    CHECK(std::filesystem::exists(backup / "config.json"));
    CHECK(!std::filesystem::exists(backup / "data.new") && !std::filesystem::exists(backup / "data.old"));
    CHECK(witness_count(fixture, nas.root) == 1);
    const auto base = va::backup_base(fixture.store);
    CHECK(base && base->records_blake3 == made->written.records.records_blake3 && base->runs == 1);
    const auto standing = va::backup_standing(services, fixture.store, nas.root);
    CHECK(standing && standing->standing == va::Standing::UpToDate);
    // The backup's database is in the rollback-journal mode: WAL needs a local
    // file system, and a backup folder may be a network folder.
    {
        auto copy = va::ArchiveStore::open_read_only(va::RepositoryLayout{backup / "data"});
        CHECK(copy.has_value());
    }
    // Witnesses are never removed: a second backup adds one.
    CHECK(va::back_up_repository(services, {nas.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    CHECK(witness_count(fixture, nas.root) == 2);
}

// Decision 0059, point 2: where a backup may not go, and a network folder.
void a_backup_goes_only_where_it_is_safe()
{
    test::EngineFixture fixture;
    registered_and_verified(fixture);
    Place nas;
    auto services = services_of(fixture, fixture.repository.context.repo, ticking());
    const auto refused = [&](const std::filesystem::path& folder) {
        return va::backup_folder_refused(services, fixture.store, folder);
    };
    CHECK(!refused(nas.root));
    CHECK(refused("relative-SAMPLE").has_value());
    const auto inside = refused(fixture.repository.context.repo.root / "inside-SAMPLE");
    CHECK(inside && inside->starts_with("the backup folder lies inside the repository"));

    // Sample devices: the archive's volume, the repository's, and the backup
    // folder's, each a volume of its own.
    fixture.media.volume.devices.front().device_ref = "SAMPLE-ARCHIVE-DEVICE";
    auto repository_volume = test::fake_volume(fixture.repository.context.repo.root);
    repository_volume.filesystem_uuid = "5555666677778888";
    repository_volume.devices.front().device_ref = "SAMPLE-REPOSITORY-DEVICE";
    auto backup_volume = test::fake_volume(nas.root);
    backup_volume.filesystem_uuid = "9999aaaabbbbcccc";
    backup_volume.devices.front().device_ref = "SAMPLE-REPOSITORY-DEVICE";
    fixture.media.extra_volumes = {repository_volume, backup_volume};
    const auto beside_repository = refused(nas.root);
    CHECK(beside_repository && beside_repository->find("holds the repository") != std::string::npos);
    fixture.media.extra_volumes.back().devices.front().device_ref = "SAMPLE-ARCHIVE-DEVICE";
    const auto on_an_archive = refused(nas.root);
    CHECK(on_an_archive && on_an_archive->find("holds registered archives (ARCH-0001)") != std::string::npos);
    fixture.media.extra_volumes.back().devices.front().device_ref = "SAMPLE-OTHER-DEVICE";
    CHECK(!refused(nas.root));
    // A network folder is never the repository's device or an archive's.
    fixture.media.extra_volumes.back().devices.front().device_ref = "SAMPLE-ARCHIVE-DEVICE";
    services.on_network = [](const std::filesystem::path&) { return true; };
    CHECK(!refused(nas.root));
    // A network folder written as such is a whole path, though the C++
    // library on Windows does not count "\\server\share" as absolute.
    CHECK(!refused("//nas-SAMPLE/backup"));
    if (std::filesystem::path::preferred_separator == '\\') {
        CHECK(!refused(R"(\\nas-SAMPLE\backup)"));
        CHECK(!refused(va::path_from_utf8(R"(\\192.0.2.5\共用 SAMPLE\VeriArchive)")));
    }
    // Refused before anything is written.
    services.on_network = {};
    const auto made = va::back_up_repository(services, {nas.root, std::nullopt, false}, test::not_cancelled(),
        test::no_progress());
    CHECK(!made && made.error().kind == va::BackupFailure::Kind::Refused);
    CHECK(!std::filesystem::exists(va::backup_of(nas.root, fixture.repository.context.repository_uuid)));
}

// Decision 0059, point 3: an unfinished operation, a repository that is not
// sound, a backup the repository does not hold, and a stopped backup.
void a_backup_replaces_only_what_it_should()
{
    test::EngineFixture fixture;
    registered_and_verified(fixture);
    Place nas;
    auto services = services_of(fixture, fixture.repository.context.repo, ticking());
    const auto back_up = [&](bool replace, va::CancelToken& cancel) {
        return va::back_up_repository(services, {nas.root, std::nullopt, replace}, cancel, test::no_progress());
    };
    CHECK(back_up(false, test::not_cancelled()).has_value());

    const auto archive = fixture.store.archives()->front().archive_uuid;
    CHECK(fixture.store.set_setting("run:SAMPLE-RUN", running_verification(archive, 1)).has_value());
    const auto unfinished = back_up(false, test::not_cancelled());
    CHECK(!unfinished && unfinished.error().kind == va::BackupFailure::Kind::Unfinished &&
          unfinished.error().details ==
              std::vector<std::string>{"an unfinished verification of ARCH-0001 (run SAMPLE-RUN)"});
    CHECK(fixture.store.remove_setting("run:SAMPLE-RUN").has_value());

    // A stopped backup leaves the one before as it was.
    va::CancelToken stop;
    stop.cancel();
    const auto stopped = back_up(false, stop);
    CHECK(!stopped && stopped.error().kind == va::BackupFailure::Kind::Cancelled);
    const auto backup = va::backup_of(nas.root, fixture.repository.context.repository_uuid);
    CHECK(std::filesystem::exists(backup / "data" / "repository.json") && !std::filesystem::exists(backup / "data.new"));
    CHECK(witness_count(fixture, nas.root) == 1);

    // The repository now holds fewer verifications than the backup recorded
    // (sample data: its newest run removed): the backup is kept unless replaced.
    fixture.repository.execute("DELETE FROM verify_runs WHERE rowid = (SELECT MAX(rowid) FROM verify_runs)");
    const auto differs = back_up(false, test::not_cancelled());
    CHECK(!differs && differs.error().kind == va::BackupFailure::Kind::Differs && !differs.error().details.empty() &&
          differs.error().details.front().starts_with("this repository holds fewer verifications (0)"));
    const auto replaced = back_up(true, test::not_cancelled());
    CHECK(replaced && !replaced->replaced.empty());
    CHECK(witness_count(fixture, nas.root) == 2);

    // A repository whose chain is broken is never backed up.
    verified_on(fixture.repository.context.repo, fixture.repository.context.repository_uuid,
        fixture.store.archives()->front().archive_uuid, "SAMPLE-RUN-2");
    verified_on(fixture.repository.context.repo, fixture.repository.context.repository_uuid,
        fixture.store.archives()->front().archive_uuid, "SAMPLE-RUN-3");
    fixture.repository.execute("UPDATE verify_runs SET result = 'FAILED' WHERE run_id = 'SAMPLE-RUN-2'");
    const auto unsound = back_up(true, test::not_cancelled());
    CHECK(!unsound && unsound.error().kind == va::BackupFailure::Kind::Unsound);
}

// Decision 0060: two computers take turns through one backup folder. A is
// the fixture's repository; B a second computer's, set up from the backup.
void two_computers_take_turns()
{
    test::EngineFixture fixture;
    const auto archive = registered_and_verified(fixture);
    const auto& uuid = fixture.repository.context.repository_uuid;
    Place nas;
    Place computer_b;
    const auto clock = ticking();
    auto a = services_of(fixture, fixture.repository.context.repo, clock);
    const auto back_up_a = [&] {
        const auto made = va::back_up_repository(a, {nas.root, std::nullopt, false}, test::not_cancelled(),
            test::no_progress());
        CHECK(made.has_value());
        if (!made) {
            std::cerr << "  backup of A: " << made.error().message << '\n';
        }
    };
    back_up_a();
    const va::RepositoryLayout b_layout{computer_b.root / "data"};
    std::filesystem::copy(va::backup_of(nas.root, uuid) / "data", b_layout.root,
        std::filesystem::copy_options::recursive);
    auto b = services_of(fixture, b_layout, clock);
    const auto standing_of_b = [&] {
        auto store = va::ArchiveStore::open_read_only(b_layout);
        auto standing = va::backup_standing(b, *store, nas.root);
        CHECK(standing.has_value());
        return standing ? standing->standing : va::Standing::NoBackup;
    };
    const auto update_b = [&](va::UpdateRequest request) {
        request.folder = nas.root;
        return va::update_from_backup(b, request, test::not_cancelled(), test::no_progress());
    };
    CHECK(standing_of_b() == va::Standing::UpToDate);

    // A records more and backs up: the backup is newer; B updates, forward.
    verified_on(fixture.repository.context.repo, uuid, archive, "SAMPLE-A-1");
    CHECK(standing_of_b() == va::Standing::UpToDate);
    back_up_a();
    CHECK(standing_of_b() == va::Standing::BackupNewer);
    const auto plan = va::plan_update(b, {nas.root, false, false});
    CHECK(plan && plan->runs.size() == 1 && plan->runs.front().run.run_id == "SAMPLE-A-1" && plan->revisions.empty() &&
          plan->joined.empty());
    const auto updated = update_b({});
    CHECK(updated && updated->updated && std::filesystem::exists(updated->set_aside));
    CHECK(standing_of_b() == va::Standing::UpToDate);
    CHECK(put_aside(b_layout.root) == 1);

    // B verifies without updating while A records more: B's verification is
    // joined after the backup's, and no witness breaks.
    verified_on(fixture.repository.context.repo, uuid, archive, "SAMPLE-A-2");
    back_up_a();
    verified_on(b_layout, uuid, archive, "SAMPLE-B-1");
    CHECK(standing_of_b() == va::Standing::VerificationsSince);
    const auto joined = update_b({});
    CHECK(joined && joined->updated && joined->joined.size() == 1 && joined->joined.front().run_id == "SAMPLE-B-1");
    CHECK(put_aside(b_layout.root) == 1);
    {
        auto store = va::ArchiveStore::open_read_only(b_layout);
        const auto chain = store->check_history(uuid);
        CHECK(chain && !chain->first_broken_run && chain->runs == 4);
        for (const auto& [path, witness] : va::read_witnesses(*fixture.repository.files, va::backup_of(nas.root, uuid))
                 .witnesses) {
            const auto held = va::holds_witness(*store, *fixture.repository.files, b_layout, uuid, witness);
            CHECK(held && held->kind == va::WitnessDifference::Kind::Held);
        }
        const auto evidence = store->run_evidence("SAMPLE-B-1");
        CHECK(evidence && *evidence);
    }
    CHECK(standing_of_b() == va::Standing::ThisNewer);
    // B backs up, which A's next backup must hold.
    CHECK(va::back_up_repository(b, {nas.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    {
        const auto a_stands = va::backup_standing(a, fixture.store, nas.root);
        CHECK(a_stands && a_stands->standing == va::Standing::BackupNewer);
        const auto refused = va::back_up_repository(a, {nas.root, std::nullopt, false}, test::not_cancelled(),
            test::no_progress());
        CHECK(!refused && refused.error().kind == va::BackupFailure::Kind::Differs);
    }

    // A new revision comes in only where named (decision 0058's rule).
    Place nas_two;
    CHECK(va::back_up_repository(a, {nas_two.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    std::error_code error;
    std::filesystem::remove_all(b_layout.root, error);
    std::filesystem::copy(va::backup_of(nas_two.root, uuid) / "data", b_layout.root,
        std::filesystem::copy_options::recursive);
    fixture.archive.put(fixture.archive.root() / "a.txt", "a, changed by the operator (sample data)");
    va::RegisterRequest again;
    again.root = fixture.archive.root();
    again.new_revision = true;
    CHECK(fixture.register_root(again).has_value());
    CHECK(va::back_up_repository(a, {nas_two.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    const auto revisions_plan = va::plan_update(b, {nas_two.root, false, false});
    CHECK(revisions_plan && revisions_plan->revisions.size() == 1 && revisions_plan->revisions.front().revision == 2 &&
          revisions_plan->revisions.front().difference &&
          revisions_plan->revisions.front().difference->differences.size() == 1);
    va::UpdateRequest unnamed{nas_two.root, false, false};
    const auto not_named = va::update_from_backup(b, unnamed, test::not_cancelled(), test::no_progress());
    CHECK(!not_named && not_named.error().kind == va::BackupFailure::Kind::NewRevisions);
    va::UpdateRequest named{nas_two.root, true, false};
    const auto taken = va::update_from_backup(b, named, test::not_cancelled(), test::no_progress());
    CHECK(taken && taken->updated);
    {
        auto store = va::ArchiveStore::open_read_only(b_layout);
        const auto revision = store->revision(archive, 2);
        CHECK(revision && *revision);
    }

    // Both changed: nothing is joined unless the backup is taken.
    verified_on(fixture.repository.context.repo, uuid, archive, "SAMPLE-A-3");
    CHECK(va::back_up_repository(a, {nas_two.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    {
        auto store = va::ArchiveStore::open(b_layout);
        CHECK(store->insert_archive({"c0ffee00-0000-4000-8000-0000000000b2", "ARCH-0099", "2026-12-18T06:00:00Z", 0,
                                        "REGISTRATION_INCOMPLETE", "", ""})
                  .has_value());
        const auto standing = va::backup_standing(b, *store, nas_two.root);
        CHECK(standing && standing->standing == va::Standing::BothChanged);
    }
    const auto both = va::update_from_backup(b, unnamed, test::not_cancelled(), test::no_progress());
    CHECK(!both && both.error().kind == va::BackupFailure::Kind::Differs);
    va::UpdateRequest take{nas_two.root, true, true};
    const auto took = va::update_from_backup(b, take, test::not_cancelled(), test::no_progress());
    CHECK(took && took->updated);
    {
        auto store = va::ArchiveStore::open_read_only(b_layout);
        const auto sample = store->find_archive("c0ffee00-0000-4000-8000-0000000000b2");
        CHECK(sample && !*sample);
    }
    CHECK(put_aside(b_layout.root) == 1);

    // An unfinished operation here keeps the update off.
    verified_on(fixture.repository.context.repo, uuid, archive, "SAMPLE-A-4");
    CHECK(va::back_up_repository(a, {nas_two.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    {
        auto store = va::ArchiveStore::open(b_layout);
        CHECK(store->set_setting("run:SAMPLE-B-RUN", running_verification(archive, 2)).has_value());
    }
    const auto unfinished = va::update_from_backup(b, unnamed, test::not_cancelled(), test::no_progress());
    CHECK(!unfinished && unfinished.error().kind == va::BackupFailure::Kind::Unfinished);
    {
        auto store = va::ArchiveStore::open(b_layout);
        CHECK(store->remove_setting("run:SAMPLE-B-RUN").has_value());
    }
    // A backup that is not sound is never taken: it no longer holds what this
    // repository holds, and taken all the same, its copy is found not sound
    // before anything is replaced.
    sql_on(va::backup_of(nas_two.root, uuid) / "data" / "veriarchive.db",
        "UPDATE verify_runs SET result = 'FAILED' WHERE run_id = 'SAMPLE-A-3'");
    const auto changed = va::update_from_backup(b, unnamed, test::not_cancelled(), test::no_progress());
    CHECK(!changed && changed.error().kind == va::BackupFailure::Kind::Differs);
    const auto unsound = va::update_from_backup(b, take, test::not_cancelled(), test::no_progress());
    CHECK(!unsound && unsound.error().kind == va::BackupFailure::Kind::Unsound);
    CHECK(put_aside(b_layout.root) == 1);
}

// Decision 0059, point 3, and decision 0060, point 5: only what Jobs lists
// as unfinished keeps a backup off. A verification stopped halfway is listed
// until it is resumed or abandoned; once a later verification of its archive
// supersedes it, its record stays (decision 0022) but Jobs lists it no more,
// nothing could finish it, and a backup is made.
void only_what_jobs_lists_keeps_a_backup_off()
{
    test::EngineFixture fixture;
    fixture.archive.add_file("a.txt", "a (sample data)");
    fixture.archive.add_file("photos/b.jpg", "b (sample data)");
    CHECK(fixture.register_root(fixture.archive.root()).has_value());
    Place nas;
    auto services = services_of(fixture, fixture.repository.context.repo, ticking());
    const auto back_up = [&] {
        return va::back_up_repository(
            services, {nas.root, std::nullopt, false}, test::not_cancelled(), test::no_progress());
    };

    fixture.archive.node("photos/b.jpg").open_error =
        va::IoError{va::IoErrorKind::DeviceRemoved, 0, "unplugged (sample)"};
    const auto stopped = fixture.verify(fixture.archive.root());
    fixture.archive.node("photos/b.jpg").open_error.reset();
    CHECK(stopped && stopped->result == "INCOMPLETE");
    const auto run = stopped ? stopped->run_id : std::string();
    const auto kept_off = back_up();
    CHECK(!kept_off && kept_off.error().kind == va::BackupFailure::Kind::Unfinished &&
          kept_off.error().details ==
              std::vector<std::string>{"an unfinished verification of ARCH-0001 (run " + run + ")"});

    const auto later = fixture.verify(fixture.archive.root());
    CHECK(later && later->result == "PASSED");
    const auto record = fixture.store.setting("run:" + run);
    CHECK(record && !record->empty());
    CHECK(back_up().has_value());
}

// Decision 0061: a repository that records nothing yet, as `repo init`
// makes one, takes the one backup in the backup folder whole by an update,
// as `git pull` into a repository just made takes the remote's history: the
// same records and records check code, the backup's repository_uuid, up to
// date with the backup. It is never backed up itself, which would add a
// second repository's backup beside the one it takes; a folder that holds
// several backups is not guessed; a repository that records anything never
// takes another one.
void an_empty_repository_takes_the_backup_by_an_update()
{
    test::EngineFixture fixture;
    registered_and_verified(fixture);
    Place nas;
    auto a = services_of(fixture, fixture.repository.context.repo, ticking());
    CHECK(va::back_up_repository(a, {nas.root, std::nullopt, false}, test::not_cancelled(), test::no_progress())
              .has_value());
    const auto uuid = fixture.repository.context.repository_uuid;
    const auto here = fixture.store.records_digest();
    CHECK(here.has_value());
    if (!here) {
        return;
    }
    CHECK(va::records_check_code(here->records_blake3) ==
          here->records_blake3.substr(0, 4) + " " + here->records_blake3.substr(4, 4) + " " +
              here->records_blake3.substr(8, 4) + " " + here->records_blake3.substr(12, 4));

    // Computer B: a repository just made, with a uuid of its own.
    test::TestRepository computer_b;
    auto b = va::BackupServices{*computer_b.files, *computer_b.writer, fixture.media, computer_b.context.repo,
        computer_b.context.repository_uuid, "0.1.0", {}, ticking()};
    CHECK(computer_b.context.repository_uuid != uuid);
    {
        auto store = va::ArchiveStore::open_read_only(computer_b.context.repo);
        const auto standing = va::backup_standing(b, *store, nas.root);
        CHECK(standing && standing->standing == va::Standing::BackupNewer && standing->takes_repository_uuid == uuid &&
              standing->latest && standing->latest->records.records_blake3 == here->records_blake3);
    }
    // It is not backed up: that would leave two repositories' backups.
    const auto nothing = va::back_up_repository(b, {nas.root, std::nullopt, false}, test::not_cancelled(),
        test::no_progress());
    CHECK(!nothing && nothing.error().kind == va::BackupFailure::Kind::Refused);
    CHECK(!std::filesystem::exists(va::backup_of(nas.root, computer_b.context.repository_uuid)));

    const auto plan = va::plan_update(b, {nas.root, false, false});
    CHECK(plan && plan->standing.takes_repository_uuid == uuid && plan->archives_added.size() == 1 &&
          plan->runs.size() == 1);
    // Everything it takes is new: no revision has to be named.
    const auto taken = va::update_from_backup(b, {nas.root, false, false}, test::not_cancelled(), test::no_progress());
    CHECK(taken && taken->updated && taken->repository_uuid == uuid);
    {
        auto store = va::ArchiveStore::open_read_only(computer_b.context.repo);
        CHECK(store.has_value());
        if (store) {
            const auto there = store->records_digest();
            CHECK(there && there->records_blake3 == here->records_blake3);
            b.repository_uuid = uuid;
            const auto standing = va::backup_standing(b, *store, nas.root);
            CHECK(standing && standing->standing == va::Standing::UpToDate);
            CHECK(store->check_history(uuid) && !store->check_history(uuid)->first_broken_run);
        }
    }

    // A repository that records anything never takes another one.
    test::TestRepository computer_c;
    auto c = va::BackupServices{*computer_c.files, *computer_c.writer, fixture.media, computer_c.context.repo,
        computer_c.context.repository_uuid, "0.1.0", {}, ticking()};
    {
        auto store = va::ArchiveStore::open(computer_c.context.repo);
        CHECK(store->insert_archive({"c0ffee00-0000-4000-8000-0000000000c1", "ARCH-0098", "2026-12-21T06:00:00Z", 0,
                                        "REGISTERED", "", ""})
                  .has_value());
    }
    {
        auto store = va::ArchiveStore::open_read_only(computer_c.context.repo);
        const auto standing = va::backup_standing(c, *store, nas.root);
        CHECK(standing && standing->standing == va::Standing::NoBackup && standing->takes_repository_uuid.empty());
    }

    // Several repositories' backups in one folder: which to take is not guessed.
    std::filesystem::copy(va::backup_of(nas.root, uuid), nas.root / "VeriArchive backup c0ffee00",
        std::filesystem::copy_options::recursive);
    test::TestRepository computer_d;
    auto d = va::BackupServices{*computer_d.files, *computer_d.writer, fixture.media, computer_d.context.repo,
        computer_d.context.repository_uuid, "0.1.0", {}, ticking()};
    {
        auto store = va::ArchiveStore::open_read_only(computer_d.context.repo);
        const auto standing = va::backup_standing(d, *store, nas.root);
        CHECK(standing && standing->standing == va::Standing::NoBackup);
    }
}

// The backup folder the config file remembers: a relative one belongs to the
// config file's folder; a whole one, a network folder included, is taken as
// written.
void a_remembered_backup_folder_is_taken_as_written()
{
    va::AppContext context;
    context.config_file = std::filesystem::temp_directory_path() / "SAMPLE-config" / "config.json";
    CHECK(!va::app::backup_folder(context));
    context.config.backup_folder = "backups-SAMPLE";
    CHECK(va::app::backup_folder(context) == context.config_file.parent_path() / "backups-SAMPLE");
    context.config.backup_folder = "//nas-SAMPLE/backup";
    CHECK(va::app::backup_folder(context) == std::filesystem::path("//nas-SAMPLE/backup"));
    if (std::filesystem::path::preferred_separator == '\\') {
        context.config.backup_folder = R"(\\nas-SAMPLE\backup)";
        CHECK(va::app::backup_folder(context) == std::filesystem::path(R"(\\nas-SAMPLE\backup)"));
    }
}

} // namespace

void repository_backup_tests()
{
    a_witness_has_a_fixed_form();
    a_backup_holds_the_repository_and_leaves_a_witness();
    a_backup_goes_only_where_it_is_safe();
    a_backup_replaces_only_what_it_should();
    two_computers_take_turns();
    a_remembered_backup_folder_is_taken_as_written();
    only_what_jobs_lists_keeps_a_backup_off();
    an_empty_repository_takes_the_backup_by_an_update();
}
