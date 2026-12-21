cmake_minimum_required(VERSION 3.21)
project(luna-files LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Concurrent DBus Network MultimediaWidgets PdfWidgets)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
add_subdirectory(vendor)
add_compile_options(-Wall -Wextra)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LLHTTP REQUIRED IMPORTED_TARGET libllhttp)
pkg_check_modules(TSM REQUIRED IMPORTED_TARGET libtsm>=4.1)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-unix-2.0)
add_library(explorer STATIC
    src/catalog.cpp
    src/filechooser.cpp
    src/fileportal.cpp
    src/control.cpp
    src/app_properties.cpp
    src/desktop.cpp
    src/operations.cpp
    src/fileprogress.cpp
    src/archives.cpp
    src/seven.cpp
    src/archive_dialog.cpp
    src/language.cpp
    src/skin.cpp
    src/explorer.cpp
    src/filepane.cpp
    src/remotedrives.cpp
    src/toolbar.cpp
    src/navigation.cpp
    src/addressedit.cpp
    src/commands.cpp
    src/components.cpp
    src/sidebar.cpp
    src/reorderbuttons.cpp
    src/preview.cpp
    src/documents.cpp
    src/pictures.cpp
    src/conversion.cpp
    src/conversion_dialog.cpp
    src/image_host.cpp
    src/syncthing.cpp
    src/privacy.cpp
    src/age.cpp
    src/cryptomator.cpp
    src/cryptomator_panel.cpp
    src/veracrypt.cpp
    src/veracrypt_panel.cpp
    src/mihomo.cpp
    src/mihomo_settings.cpp
    src/mihomo_activity.cpp
    src/tailscale.cpp
    src/tailscale_settings.cpp
    src/clamav.cpp
    src/clamav_agent.cpp
    src/clamav_config.cpp
    src/clamav_scan.cpp
    src/clamav_threats.cpp
    src/virustotal.cpp
    src/mole.cpp
    src/updates.cpp
    src/package_browser.cpp
    src/appimage_dialog.cpp
    src/terminal.cpp
    src/diskusage.cpp
    src/treemap.cpp
    src/disktree.cpp
    src/localsend.cpp
    src/localsend_profile.cpp
    src/localsend_web.cpp
    src/localsend_panel.cpp
    src/receive.cpp
    src/send.cpp
)
target_include_directories(explorer PUBLIC src)
target_link_libraries(explorer PUBLIC Qt6::Widgets Qt6::Concurrent Qt6::DBus Qt6::Network
    Qt6::MultimediaWidgets Qt6::PdfWidgets OpenSSL::Crypto PkgConfig::LLHTTP
    PkgConfig::TSM PRIVATE PkgConfig::GIO archive_static
    # The archive and codec registries are populated by static constructors.
    -Wl,--whole-archive seven -Wl,--no-whole-archive)

# Syncthing can also open its local GUI in the system browser.
find_package(Qt6 6.8 QUIET COMPONENTS WebEngineWidgets)
if(TARGET Qt6::WebEngineWidgets)
    target_link_libraries(explorer PUBLIC Qt6::WebEngineWidgets)
endif()

# Avoid interposing bundled codec symbols on Qt and its loadable plugins.
target_link_options(explorer INTERFACE "LINKER:--exclude-libs,libarchive.a:libfilters.a:liblzma.a:libseven.a")

# Import the requesting application's xdg-foreign parent when available.
find_package(KF6WindowSystem QUIET)
if(TARGET KF6::WindowSystem)
    target_link_libraries(explorer PRIVATE KF6::WindowSystem)
    target_compile_definitions(explorer PRIVATE LUNA_WINDOWSYSTEM)
endif()

file(GLOB artwork CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" art/*.png)
file(GLOB catalogs CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" i18n/*.json)
qt_add_resources(explorer "luna" PREFIX "/" FILES ${artwork} ${catalogs} src/upload.mjs src/localsend.html)
qt_add_resources(explorer "shared" PREFIX "/" BASE ".." FILES
    ../art/lock.png ../art/download.png ../art/app.png ../art/desktop.png ../art/button-normal.png ../art/button-down.png
    ../art/button-hot.png ../art/button-default.png ../art/button-disabled.png
    ../art/checkbox.png ../art/shortcut.png ../art/omarchy.png ../art/updates.png ../art/config.png
    ../fonts/families.json)
add_executable(luna-qt-keys src/qt_keys.cpp)
target_link_libraries(luna-qt-keys PRIVATE Qt6::Widgets)

add_executable(luna-files src/main.cpp)
target_link_libraries(luna-files PRIVATE explorer)

option(BUILD_TESTING "Build the offscreen Explorer tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(suite IN ITEMS explorer_tests tools_tests storage_tests conversion_tests age_tests cryptomator_tests)
        add_executable(${suite} tests/${suite}.cpp)
        target_link_libraries(${suite} PRIVATE explorer Qt6::Test)
        add_test(NAME ${suite} COMMAND ${suite})
        set_tests_properties(${suite} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    endforeach()
    add_executable(filechooser_tests tests/filechooser_tests.cpp)
    target_link_libraries(filechooser_tests PRIVATE explorer Qt6::Test)
    add_test(NAME filechooser_tests COMMAND dbus-run-session -- $<TARGET_FILE:filechooser_tests>)
    set_tests_properties(filechooser_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_test(NAME control_tests COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/control_tests.py" "$<TARGET_FILE:luna-files>")
    add_test(NAME integration_tests COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration_tests.py")
    add_test(NAME component_tests COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/component_tests.py")
    add_test(NAME update_tests COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/update_tests.py")
endif()
