cmake_minimum_required(VERSION 3.28)

project(VeriArchive VERSION 1.3.7 LANGUAGES C CXX)

include(CTest)
option(VERIARCHIVE_ALLOW_NONBASELINE_TOOLCHAIN "Allow local, non-release toolchain checks" OFF)
if(WIN32 AND NOT VERIARCHIVE_ALLOW_NONBASELINE_TOOLCHAIN)
    if(NOT CMAKE_CXX_COMPILER MATCHES "[Uu][Cc][Rr][Tt]64")
        message(FATAL_ERROR "Windows baseline requires MSYS2 UCRT64. For local diagnostics only, set VERIARCHIVE_ALLOW_NONBASELINE_TOOLCHAIN=ON.")
    endif()
endif()
find_package(nlohmann_json 3.12 QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    FetchContent_Declare(nlohmann_json
        URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz)
    FetchContent_MakeAvailable(nlohmann_json)
endif()
find_package(SQLite3 3.40 REQUIRED)
# From CMake 4.3, FindSQLite3 names its target SQLite3::SQLite3 and marks the
# old name, SQLite::SQLite3, deprecated. Older versions (3.28) define only the
# old name, so the new one is made an alias of it.
if(NOT TARGET SQLite3::SQLite3)
    add_library(SQLite3::SQLite3 ALIAS SQLite::SQLite3)
endif()
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)
find_package(BLAKE3 1.5 CONFIG QUIET)
if(NOT BLAKE3_FOUND)
    # Official BLAKE3 C implementation with SIMD dispatch (§B15), pinned by hash.
    include(FetchContent)
    FetchContent_Declare(blake3
        URL https://github.com/BLAKE3-team/BLAKE3/archive/refs/tags/1.8.2.tar.gz
        URL_HASH SHA256=6b51aefe515969785da02e87befafc7fdc7a065cd3458cf1141f29267749e81f
        SOURCE_SUBDIR c)
    # BLAKE3 1.8.2 asks for CMake 3.9, for which CMake 3.31 and later warn
    # "Compatibility with CMake < 3.10 will be removed". BLAKE3 alone is
    # configured with the policies of CMake 3.10 instead (CMake 4.0 and later
    # read CMAKE_POLICY_VERSION_MINIMUM), so that warning does not arise and no
    # warning is turned off. BLAKE3 uses neither policy 3.10 added (CMP0070,
    # CMP0071), so it is built as before. Turning deprecation warnings off
    # around it would not do: CMAKE_WARN_DEPRECATED does not govern this one,
    # and FetchContent_MakeAvailable runs with the diagnostics (CMake 4.4
    # cmake_diagnostic) in force where FetchContent was included.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    FetchContent_MakeAvailable(blake3)
    unset(CMAKE_POLICY_VERSION_MINIMUM)
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0>=2.72)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/core/repository/schema.sql" VERIARCHIVE_SCHEMA_SQL)
configure_file(src/core/repository/schema_sql.h.in generated/schema_sql.h @ONLY)
# configure_file depends on its template only: CMake runs again, and the
# header takes the schema, also when schema.sql alone changes.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/core/repository/schema.sql)

add_library(veriarchive_common
    src/common/archive_path.cpp
    src/common/canonical_json.cpp
    src/common/hex.cpp
    src/common/shell_argument.cpp
    src/common/unicode.cpp
    src/common/config.cpp
    src/common/time.cpp
    src/common/utf8.cpp
    src/common/uuid.cpp
    src/common/whole_path.cpp)
add_library(VeriArchive::common ALIAS veriarchive_common)
target_include_directories(veriarchive_common PUBLIC src)
target_compile_features(veriarchive_common PUBLIC cxx_std_23)
target_link_libraries(veriarchive_common
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE PkgConfig::GLIB)

add_library(veriarchive_core
    src/core/engine/abandon_registration.cpp
    src/core/engine/abandon_relocation.cpp
    src/core/engine/abandon_verification.cpp
    src/core/engine/add_chunk_hashes.cpp
    src/core/engine/archive_status.cpp
    src/core/engine/attached.cpp
    src/core/engine/compare_archives.cpp
    src/core/engine/candidates.cpp
    src/core/engine/carrier_confirmation.cpp
    src/core/engine/comparison.cpp
    src/core/engine/device_alerts.cpp
    src/core/engine/item_rules.cpp
    src/core/engine/read_speed.cpp
    src/core/engine/rebuild_index.cpp
    src/core/engine/recorded_manifest.cpp
    src/core/engine/register_engine.cpp
    src/core/engine/registration_attempt.cpp
    src/core/engine/relocate_engine.cpp
    src/core/engine/repository_backup.cpp
    src/core/engine/retire_archive.cpp
    src/core/engine/sha256sums.cpp
    src/core/engine/transfer.cpp
    src/core/engine/verify_engine.cpp
    src/core/engine/volume_watch.cpp
    src/core/hash/hash_pipeline.cpp
    src/core/hash/hashers.cpp
    src/core/identity/filesystem_id.cpp
    src/core/identity/identity_text.cpp
    src/core/identity/matcher.cpp
    src/core/identity/volume_json.cpp
    src/core/manifest/entry.cpp
    src/core/manifest/manifest.cpp
    src/core/manifest/manifest_reader.cpp
    src/core/manifest/manifest_writer.cpp
    src/core/merkle/merkle.cpp
    src/core/repository/archive_store.cpp
    src/core/repository/repository.cpp
    src/core/repository/sqlite_raii.cpp
    src/core/scan/scanner.cpp
    src/core/smart/smart_data.cpp
    src/core/write_file.cpp)
add_library(VeriArchive::core ALIAS veriarchive_core)
target_include_directories(veriarchive_core PUBLIC src PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_features(veriarchive_core PUBLIC cxx_std_23)
target_link_libraries(veriarchive_core
    PUBLIC VeriArchive::common SQLite3::SQLite3
    PRIVATE BLAKE3::blake3 OpenSSL::Crypto)

add_library(veriarchive_platform)
add_library(VeriArchive::platform ALIAS veriarchive_platform)
target_include_directories(veriarchive_platform PUBLIC src)
target_compile_features(veriarchive_platform PUBLIC cxx_std_23)
target_link_libraries(veriarchive_platform PUBLIC VeriArchive::core)

if(WIN32)
    target_sources(veriarchive_platform PRIVATE
        src/platform/windows/device_health_status.cpp
        src/platform/windows/device_id_descriptor.cpp
        src/platform/windows/device_identity_helper_win.cpp
        src/platform/windows/device_identity_reader.cpp
        src/platform/windows/device_watch_win.cpp
        src/platform/windows/file_writer_win.cpp
        src/platform/windows/fs_access_win.cpp
        src/platform/windows/interrupt_win.cpp
        src/platform/windows/keep_awake_win.cpp
        src/platform/windows/long_path.cpp
        src/platform/windows/media_enumerator_win.cpp
        src/platform/windows/platform_services_win.cpp
        src/platform/windows/process_table_win.cpp
        src/platform/windows/reader_reads.cpp
        src/platform/windows/root_kind.cpp
        src/platform/windows/subst_drive.cpp
        src/platform/windows/win_util.cpp
    )
    # user32: the hidden window that hears of the session's end (interrupt_win.cpp),
    # and the window in front, which the start of the device identity reader
    # names. shell32, ole32: that start, with administrator permission
    # (device_identity_helper_win.cpp).
    target_link_libraries(veriarchive_platform PRIVATE mpr user32 shell32 ole32)

    # The device identity reader (decision 0047): a program of its own, the
    # only one that runs with administrator permission, which its manifest
    # asks Windows for; the window starts it on the operator's request to read
    # a device's own identity behind its enclosure (ATA IDENTIFY DEVICE). It
    # links nothing of VeriArchive but device_identity_reader.cpp, which the
    # window's side and the unit tests share, and it is linked statically, so
    # that the elevated program loads no DLL from the program's folder: only
    # Windows' own.
    add_executable(veriarchive_device_identity
        src/platform/windows/helper/main.cpp
        src/platform/windows/device_identity_reader.cpp
        src/platform/windows/helper/veriarchive-device-identity.rc)
    set_target_properties(veriarchive_device_identity PROPERTIES
        OUTPUT_NAME veriarchive-device-identity WIN32_EXECUTABLE TRUE)
    # Its version information (veriarchive-device-identity.rc) carries the
    # project's version.
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/device_identity_reader_version.h"
        CONTENT "#define VERIARCHIVE_VERSION_TEXT \"@PROJECT_VERSION@\"
#define VERIARCHIVE_VERSION_NUMBERS @PROJECT_VERSION_MAJOR@,@PROJECT_VERSION_MINOR@,@PROJECT_VERSION_PATCH@,0
" @ONLY)
    # The resource compiler tells the build nothing of what its file includes:
    # name the version header, so that a new version number builds the
    # version information again.
    set_source_files_properties(src/platform/windows/helper/veriarchive-device-identity.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/generated/device_identity_reader_version.h")
    target_include_directories(veriarchive_device_identity PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_features(veriarchive_device_identity PRIVATE cxx_std_23)
    target_link_libraries(veriarchive_device_identity PRIVATE nlohmann_json::nlohmann_json)
    target_link_options(veriarchive_device_identity PRIVATE -municode -static)
elseif(UNIX AND NOT APPLE)
    target_sources(veriarchive_platform PRIVATE
        src/platform/linux/device_health_linux.cpp
        src/platform/linux/device_identity_helper_linux.cpp
        src/platform/linux/device_watch_linux.cpp
        src/platform/linux/file_writer_linux.cpp
        src/platform/linux/fs_access_linux.cpp
        src/platform/linux/interrupt_linux.cpp
        src/platform/linux/keep_awake_linux.cpp
        src/platform/linux/media_enumerator_linux.cpp
        src/platform/linux/mountinfo.cpp
        src/platform/linux/platform_services_linux.cpp
        src/platform/linux/posix_util.cpp
        src/platform/linux/process_table_linux.cpp
        src/platform/linux/udisks_health.cpp
        src/platform/linux/vpd.cpp
    )
    # GDBus: the inhibitor lock that keeps the computer awake (keep_awake_linux.cpp)
    # and the health that udisks2 reads of a drive (device_health_linux.cpp).
    pkg_check_modules(GIO_UNIX REQUIRED IMPORTED_TARGET gio-unix-2.0>=2.72)
    target_link_libraries(veriarchive_platform PRIVATE PkgConfig::GIO_UNIX)
else()
    message(FATAL_ERROR "VeriArchive currently supports Windows and Linux only")
endif()

# Composition-root helpers shared by the CLI and the GUI (R-05).
add_library(veriarchive_app
    src/app/adding_chunk_hashes.cpp
    src/app/archive_roots.cpp
    src/app/attached_devices.cpp
    src/app/backup.cpp
    src/app/device_alerts.cpp
    src/app/smart_words.cpp
    src/app/enclosure_words.cpp
    src/app/history.cpp
    src/app/local_time.cpp
    src/app/plain_words.cpp
    src/app/progress_estimate.cpp
    src/app/refusal_in_window.cpp
    src/app/relocation_report.cpp
    src/app/retirement_report.cpp
    src/app/run_report_html.cpp
    src/app/run_result.cpp
    src/app/run_words.cpp
    src/app/unfinished_operations.cpp
    src/app/session.cpp
    src/app/text.cpp
    src/app/text_zh_tw.cpp
    src/app/typed_path.cpp
    src/app/verify_report.cpp)
add_library(VeriArchive::app ALIAS veriarchive_app)
target_compile_features(veriarchive_app PUBLIC cxx_std_23)
target_link_libraries(veriarchive_app PUBLIC VeriArchive::platform)

add_executable(veriarchive_cli
    src/cli/archive_commands.cpp
    src/cli/cli.cpp
    src/cli/cli_support.cpp
    src/cli/export_commands.cpp
    src/cli/media_commands.cpp
    src/cli/register_commands.cpp
    src/cli/report_commands.cpp
    src/cli/verify_commands.cpp
    src/cli/repo_commands.cpp)
set_target_properties(veriarchive_cli PROPERTIES OUTPUT_NAME veriarchive-cli)
if(WIN32)
    target_sources(veriarchive_cli PRIVATE src/cli/main_win.cpp src/platform/windows/veriarchive.rc)
    target_link_options(veriarchive_cli PRIVATE -municode)
endif()
if(UNIX AND NOT APPLE)
    target_sources(veriarchive_cli PRIVATE src/cli/main_linux.cpp)
endif()
target_compile_features(veriarchive_cli PRIVATE cxx_std_23)
target_compile_definitions(veriarchive_cli PRIVATE VERIARCHIVE_VERSION="${PROJECT_VERSION}")
target_link_libraries(veriarchive_cli PRIVATE VeriArchive::app)

# GTK4 GUI built with libadwaita (M5, decisions 0016 and 0046). Built when GTK4
# is available; it then needs libadwaita too, so an image with GTK4 but without
# libadwaita fails here instead of quietly building no GUI.
pkg_check_modules(GTK4 IMPORTED_TARGET gtk4>=4.14)
option(VERIARCHIVE_BUILD_GUI "Build the GTK4 GUI" ${GTK4_FOUND})
if(VERIARCHIVE_BUILD_GUI)
    pkg_check_modules(LIBADWAITA REQUIRED IMPORTED_TARGET libadwaita-1>=1.5)
    add_executable(veriarchive_gui
        src/gui/archive_actions.cpp
        src/gui/archive_detail.cpp
        src/gui/archive_rows.cpp
        src/gui/archives_page.cpp
        src/gui/backup_actions.cpp
        src/gui/compare_choices.cpp
        src/gui/compare_dialog.cpp
        src/gui/device_reads.cpp
        src/gui/device_rows.cpp
        src/gui/smart_rows.cpp
        src/gui/devices_page.cpp
        src/gui/devices_poll.cpp
        src/gui/displayed_identity.cpp
        src/gui/enclosure_dialog.cpp
        src/gui/enclosure_flow.cpp
        src/gui/ended_notification.cpp
        src/gui/export_dialog.cpp
        src/gui/gui_app.cpp
        src/gui/gui_support.cpp
        src/gui/history_page.cpp
        src/gui/history_rows.cpp
        src/gui/job_queue.cpp
        src/gui/job_words.cpp
        src/gui/jobs.cpp
        src/gui/jobs_page.cpp
        src/gui/main.cpp
        src/gui/off_thread.cpp
        src/gui/operations_poll.cpp
        src/gui/progress_wording.cpp
        src/gui/report.cpp
        src/gui/result_page.cpp
        src/gui/run_result.cpp
        src/gui/register_choices.cpp
        src/gui/register_wizard.cpp
        src/gui/relocate_dialog.cpp
        src/gui/retire_dialog.cpp
        src/gui/screenshots.cpp
        src/gui/settings_page.cpp
        src/gui/unfinished_actions.cpp
        src/gui/verification.cpp
        src/gui/window.cpp
        src/gui/window_words.cpp)
    set_target_properties(veriarchive_gui PROPERTIES OUTPUT_NAME veriarchive-gui WIN32_EXECUTABLE TRUE)
    target_compile_features(veriarchive_gui PRIVATE cxx_std_23)
    # The GUI uses no API newer than the oldest CI image has (Ubuntu 24.04:
    # GTK 4.14, libadwaita 1.5): a newer call warns here, where the headers are
    # newer, before that image fails to compile it.
    target_compile_definitions(veriarchive_gui PRIVATE
        VERIARCHIVE_VERSION="${PROJECT_VERSION}"
        VERIARCHIVE_WITHOUT_SESSION_BUS=$<BOOL:${WIN32}>
        GDK_VERSION_MIN_REQUIRED=GDK_VERSION_4_14
        GDK_VERSION_MAX_ALLOWED=GDK_VERSION_4_14
        ADW_VERSION_MIN_REQUIRED=ADW_VERSION_1_5
        ADW_VERSION_MAX_ALLOWED=ADW_VERSION_1_5)
    # libintl: the GUI resets GTK's translation cache when the language changes.
    find_package(Intl REQUIRED)
    target_link_libraries(veriarchive_gui PRIVATE VeriArchive::app PkgConfig::GTK4 PkgConfig::LIBADWAITA Intl::Intl)
    if(WIN32)
        target_sources(veriarchive_gui PRIVATE src/platform/windows/veriarchive.rc)
        # The window starts the device identity reader from its own folder.
        add_dependencies(veriarchive_gui veriarchive_device_identity)
    endif()
endif()

# Installation and packaging (cmake --install --component VeriArchive, cpack).
# Only the VeriArchive component is packaged, so install rules of fetched
# dependencies (BLAKE3 headers and libraries) stay out. On Windows the install
# tree is made self-contained: DLLs, GTK resources and licenses (R-121).
install(TARGETS veriarchive_cli RUNTIME DESTINATION bin COMPONENT VeriArchive)
if(VERIARCHIVE_BUILD_GUI)
    install(TARGETS veriarchive_gui RUNTIME DESTINATION bin COMPONENT VeriArchive)
endif()
if(WIN32)
    install(TARGETS veriarchive_device_identity RUNTIME DESTINATION bin COMPONENT VeriArchive)
endif()
install(FILES docs/user-guide.md docs/user-guide.zh-TW.md
    DESTINATION share/doc/VeriArchive COMPONENT VeriArchive)
install(FILES LICENSE DESTINATION share/licenses/VeriArchive COMPONENT VeriArchive)
# The guides show their screenshots from images/ beside them.
install(DIRECTORY docs/images DESTINATION share/doc/VeriArchive COMPONENT VeriArchive)
# The licenses of the code compiled into the programs (decision 0038):
# nlohmann/json (MIT) and BLAKE3 (CC0 1.0, or Apache 2.0 with or without the
# LLVM exceptions). packaging/licenses holds the texts of the versions fetched
# above, 3.12.0 and 1.8.2; a new version brings its own.
install(DIRECTORY packaging/licenses/ DESTINATION share/licenses COMPONENT VeriArchive)
if(WIN32)
    get_filename_component(VERIARCHIVE_MINGW_PREFIX "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(VERIARCHIVE_MINGW_PREFIX "${VERIARCHIVE_MINGW_PREFIX}" DIRECTORY)
    find_program(VERIARCHIVE_OBJDUMP objdump HINTS "${VERIARCHIVE_MINGW_PREFIX}/bin" REQUIRED)
    install(FILES packaging/windows/NOTICE.txt DESTINATION share/doc/VeriArchive COMPONENT VeriArchive)
    # The package's own short README, in English and Chinese, beside the
    # guides: what the program is, how to start it, where the records are
    # (decision 0038). The repository's README.md is for developers.
    install(FILES packaging/windows/package-readme.md DESTINATION share/doc/VeriArchive
        RENAME README.md COMPONENT VeriArchive)
    install(FILES packaging/windows/package-readme.zh-TW.md DESTINATION share/doc/VeriArchive
        RENAME README.zh-TW.md COMPONENT VeriArchive)
    install(CODE "set(VERIARCHIVE_MINGW_PREFIX \"${VERIARCHIVE_MINGW_PREFIX}\")
set(VERIARCHIVE_OBJDUMP \"${VERIARCHIVE_OBJDUMP}\")
set(VERIARCHIVE_RUNTIME_SCAN_DIR \"${CMAKE_CURRENT_BINARY_DIR}/runtime-scan\")" COMPONENT VeriArchive)
    install(SCRIPT packaging/windows/install_runtime.cmake COMPONENT VeriArchive)
endif()

set(CPACK_PACKAGE_NAME "VeriArchive")
set(CPACK_PACKAGE_VENDOR "VeriArchive")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Integrity verification for archive media")
set(CPACK_GENERATOR ZIP)
if(WIN32)
    set(CPACK_PACKAGE_FILE_NAME "VeriArchive-${PROJECT_VERSION}-windows-x86_64")
else()
    set(CPACK_PACKAGE_FILE_NAME "VeriArchive-${PROJECT_VERSION}-linux-x86_64")
endif()
# The zip holds no top-level folder: bin, lib and share sit at its root, so
# that unzipping a new version into the program folder replaces the programs
# there whatever its version number; the zip's name keeps the version
# (decision 0038).
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
# CPack installs this project's VeriArchive component alone (build folder,
# project, component, subfolder). Its component mode would do the same, but
# stages the files two folders deeper (<component>/<package file name>/),
# where paths in deep build folders reach 260 characters, more than
# glib-compile-schemas (install_runtime.cmake) can open.
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${PROJECT_NAME};VeriArchive;/")
include(CPack)

if(BUILD_TESTING)
    add_executable(veriarchive_tests
        tests/unit/test_main.cpp
        tests/unit/abandon_registration_test.cpp
        tests/unit/add_chunk_hashes_test.cpp
        tests/unit/archive_actions_test.cpp
        tests/unit/archive_rows_test.cpp
        tests/unit/attached_test.cpp
        tests/unit/attached_devices_test.cpp
        tests/unit/archive_path_test.cpp
        tests/unit/archive_status_test.cpp
        tests/unit/compare_archives_test.cpp
        tests/unit/compare_choices_test.cpp
        tests/unit/archive_store_test.cpp
        tests/unit/canonical_json_test.cpp
        tests/unit/carrier_confirmation_test.cpp
        tests/unit/config_test.cpp
        tests/unit/device_health_test.cpp
        tests/unit/device_identity_test.cpp
        tests/unit/device_rows_test.cpp
        tests/unit/device_watch_test.cpp
        tests/unit/displayed_identity_test.cpp
        tests/unit/enclosure_flow_test.cpp
        tests/unit/ended_notification_test.cpp
        tests/unit/file_writer_test.cpp
        tests/unit/fs_access_test.cpp
        tests/unit/hash_pipeline_test.cpp
        tests/unit/hash_test.cpp
        tests/unit/history_rows_test.cpp
        tests/unit/identity_test.cpp
        tests/unit/interrupt_test.cpp
        tests/unit/job_queue_test.cpp
        tests/unit/job_words_test.cpp
        tests/unit/keep_awake_test.cpp
        tests/unit/local_time_test.cpp
        tests/unit/progress_estimate_test.cpp
        tests/unit/manifest_test.cpp
        tests/unit/merkle_test.cpp
        tests/unit/plain_words_test.cpp
        tests/unit/progress_wording_test.cpp
        tests/unit/read_speed_test.cpp
        tests/unit/register_choices_test.cpp
        tests/unit/run_report_html_test.cpp
        tests/unit/run_result_test.cpp
        tests/unit/platform_test.cpp
        tests/unit/unicode_test.cpp
        tests/unit/vpd_test.cpp
        tests/unit/verify_engine_test.cpp
        tests/unit/rebuild_index_test.cpp
        tests/unit/unfinished_operations_test.cpp
        tests/unit/register_engine_test.cpp
        tests/unit/relocate_test.cpp
        tests/unit/repository_backup_test.cpp
        tests/unit/repository_test.cpp
        tests/unit/retire_archive_test.cpp
        tests/unit/scanner_test.cpp
        tests/unit/session_test.cpp
        tests/unit/sha256sums_test.cpp
        tests/unit/smart_test.cpp
        tests/unit/subst_drive_test.cpp
        tests/unit/text_test.cpp
        tests/unit/transfer_test.cpp
        tests/unit/typed_path_test.cpp
        tests/unit/window_words_test.cpp)
    # The platform layer's own names for failed calls (Win32 errors, errno),
    # and a sparse sample file made as each system makes one (R-48).
    if(WIN32)
        target_sources(veriarchive_tests PRIVATE tests/unit/platform_errors_win.cpp tests/unit/sparse_file_win.cpp
            tests/unit/device_identity_win_test.cpp tests/unit/device_watch_win_test.cpp)
        # The window's side of the device identity reader is tested with the
        # reader of this build, started without administrator permission.
        add_dependencies(veriarchive_tests veriarchive_device_identity)
        target_compile_definitions(veriarchive_tests PRIVATE
            VERIARCHIVE_TEST_DEVICE_IDENTITY_READER="$<TARGET_FILE:veriarchive_device_identity>")
    elseif(UNIX AND NOT APPLE)
        target_sources(veriarchive_tests PRIVATE tests/unit/platform_errors_linux.cpp
            tests/unit/sparse_file_linux.cpp)
    endif()
    target_compile_features(veriarchive_tests PRIVATE cxx_std_23)
    target_link_libraries(veriarchive_tests PRIVATE VeriArchive::platform VeriArchive::app)
    if(WIN32)
        # interrupt_test.cpp sends the session's end to the hidden window;
        # keep_awake_test.cpp asks the system's execution state (powrprof).
        target_link_libraries(veriarchive_tests PRIVATE user32 powrprof)
    endif()
    target_compile_definitions(veriarchive_tests PRIVATE
        VERIARCHIVE_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden")
    if(NOT (UNIX AND NOT APPLE))
        # Pure C++ parsers; tested on every OS although only Linux uses them.
        target_sources(veriarchive_tests PRIVATE src/platform/linux/mountinfo.cpp src/platform/linux/udisks_health.cpp
            src/platform/linux/vpd.cpp)
    endif()
    if(NOT WIN32)
        # Pure C++ path handling and parsing; tested on every OS although only Windows uses it.
        target_sources(veriarchive_tests PRIVATE src/platform/windows/device_health_status.cpp
            src/platform/windows/device_id_descriptor.cpp src/platform/windows/device_identity_reader.cpp
            src/platform/windows/reader_reads.cpp
            src/platform/windows/long_path.cpp src/platform/windows/root_kind.cpp
            src/platform/windows/subst_drive.cpp)
    endif()
    # The GUI's choice of the media identity it shows, the body of its
    # notification that an operation ended, the queue of its jobs and what it
    # says of them, what the window says around its pages, what Archives says
    # of each archive, what History lists, what the result page of a run says,
    # what Register Archive and the comparison dialog offer and say, what
    # Devices and Archives say of the devices attached now, how a job's
    # progress is worded, what the relocation, export and retirement of an
    # archive offer and say, and what FULL verify asks of an archive whose
    # device is seen behind another enclosure and what a read of a device's own
    # serial tells (decision 0047), are plain C++ without GTK, so they are
    # tested also where the GUI is not built.
    target_sources(veriarchive_tests PRIVATE src/gui/archive_actions.cpp src/gui/archive_rows.cpp src/gui/compare_choices.cpp
        src/gui/device_reads.cpp src/gui/device_rows.cpp src/gui/smart_rows.cpp src/gui/displayed_identity.cpp src/gui/enclosure_flow.cpp
        src/gui/ended_notification.cpp src/gui/history_rows.cpp
        src/gui/job_queue.cpp src/gui/job_words.cpp src/gui/progress_wording.cpp src/gui/register_choices.cpp src/gui/report.cpp
        src/gui/run_result.cpp src/gui/window_words.cpp)
    add_test(NAME veriarchive_unit COMMAND veriarchive_tests)
    if(VERIARCHIVE_BUILD_GUI AND WIN32 AND NOT EXISTS "$ENV{SystemRoot}/System32/opengl32.dll")
        # GTK4 needs OpenGL, which Windows Server Core (CI containers) lacks.
        message(STATUS "GUI smoke tests skipped: this Windows has no opengl32.dll (Server Core)")
    elseif(VERIARCHIVE_BUILD_GUI AND WIN32)
        # Builds every GUI view without showing the window (decision 0016), then
        # rebuilds it in the other language and back (decision 0017). APPDATA
        # keeps the config and the failure log out of the developer's profile.
        # It also draws a result page's read speed chart of sample data in the
        # light and the dark style, into PNGs in gui-smoke-chart-<language>.
        foreach(language en zh-TW)
            add_test(NAME veriarchive_gui_smoke_${language} COMMAND veriarchive_gui)
            set_tests_properties(veriarchive_gui_smoke_${language} PROPERTIES
                ENVIRONMENT "VERIARCHIVE_GUI_SMOKE_TEST=1;VERIARCHIVE_LANG=${language};VERIARCHIVE_REPOSITORY=${CMAKE_CURRENT_BINARY_DIR}/no-repository;APPDATA=${CMAKE_CURRENT_BINARY_DIR}/gui-smoke-appdata;VERIARCHIVE_GUI_SMOKE_CHART=${CMAKE_CURRENT_BINARY_DIR}/gui-smoke-chart-${language}"
                FAIL_REGULAR_EXPRESSION "CRITICAL|WARNING")
        endforeach()
    endif()
    if(WIN32)
        # The device identity reader (decision 0047), started without
        # administrator permission: with __COMPAT_LAYER=RunAsInvoker Windows
        # starts it as the test runs, where it would otherwise refuse to (a
        # program started as the test starts it never brings up a question).
        # It refuses arguments it does not take, a result file that is there,
        # and one that a junction leads elsewhere, and for a device number that
        # no device has writes the error. No device that is there is opened.
        add_test(NAME veriarchive_device_identity_reader
            COMMAND ${CMAKE_COMMAND}
                -DREADER=$<TARGET_FILE:veriarchive_device_identity>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/device-identity-reader
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/device_identity_reader.cmake)
        # R-121: the installed package runs with only Windows on PATH, also
        # after a second install over the first; its zip unzips into the
        # program folder (decision 0038).
        add_test(NAME veriarchive_package
            COMMAND ${CMAKE_COMMAND}
                -DBUILD_DIR=${CMAKE_BINARY_DIR}
                -DPREFIX=${CMAKE_CURRENT_BINARY_DIR}/package-test
                -DOBJDUMP=${VERIARCHIVE_OBJDUMP}
                -DMINGW_PREFIX=${VERIARCHIVE_MINGW_PREFIX}
                -DVERSION=${PROJECT_VERSION}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/check_package.cmake)
    endif()
    # The sqlite3 program, where there is one (MSYS2's sqlite3 package has it),
    # makes a repository of an older schema version for the end-to-end test
    # of the upgrade (decision 0032) and damages the index of a sample
    # repository for that of a lost manifest (decision 0028); without it,
    # those parts are left out.
    find_program(VERIARCHIVE_SQLITE3 sqlite3)
    add_test(NAME veriarchive_cli_e2e
        COMMAND ${CMAKE_COMMAND}
            -DCLI=$<TARGET_FILE:veriarchive_cli>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/e2e
            -DVERSION=${PROJECT_VERSION}
            -DSQLITE3=${VERIARCHIVE_SQLITE3}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/cli_e2e.cmake)
    # The test chooses the language through its config file and --lang.
    set_tests_properties(veriarchive_cli_e2e PROPERTIES ENVIRONMENT_MODIFICATION "VERIARCHIVE_LANG=unset:")
endif()

if(MSVC)
    foreach(target veriarchive_common veriarchive_core veriarchive_platform veriarchive_app veriarchive_cli veriarchive_gui
            veriarchive_device_identity veriarchive_tests)
        if(TARGET ${target})
            target_compile_options(${target} PRIVATE /W4 /permissive-)
        endif()
    endforeach()
else()
    foreach(target veriarchive_common veriarchive_core veriarchive_platform veriarchive_app veriarchive_cli veriarchive_gui
            veriarchive_device_identity veriarchive_tests)
        if(TARGET ${target})
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endforeach()
endif()