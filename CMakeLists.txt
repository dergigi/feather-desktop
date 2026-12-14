cmake_minimum_required(VERSION 3.21)
project(feather-desktop VERSION 0.165.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Concurrent Gui Sql Network Qml Quick QuickControls2 WebSockets DBus Multimedia)
find_package(PkgConfig REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
pkg_check_modules(AVIF REQUIRED IMPORTED_TARGET libavif>=1.0)
pkg_check_modules(HEIF REQUIRED IMPORTED_TARGET libheif>=1.20)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil libswscale)
pkg_check_modules(MD4C REQUIRED IMPORTED_TARGET md4c-html)
pkg_check_modules(ZXING REQUIRED IMPORTED_TARGET zxing>=2.2)
pkg_check_modules(SECP REQUIRED IMPORTED_TARGET libsecp256k1>=0.3)

# Keep the optional Qt platform headers local to the Wayland adapter.
add_library(displayidle STATIC src/platform/displayidle.cpp src/platform/displayidle.h)
target_link_libraries(displayidle PRIVATE Qt6::Gui Qt6::DBus)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND Qt6_VERSION VERSION_GREATER_EQUAL 6.10)
  find_package(Qt6GuiPrivate QUIET)
  pkg_check_modules(WAYLAND QUIET IMPORTED_TARGET wayland-client)
  pkg_get_variable(protocols wayland-protocols pkgdatadir)
  find_program(scanner wayland-scanner)
  set(idle_xml "${protocols}/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml")
  if(TARGET Qt6::GuiPrivate AND WAYLAND_FOUND AND scanner AND EXISTS "${idle_xml}" AND QT_FEATURE_wayland)
    enable_language(C)
    add_custom_command(OUTPUT idle-inhibit-client.h idle-inhibit.c
      COMMAND "${scanner}" client-header "${idle_xml}" idle-inhibit-client.h
      COMMAND "${scanner}" private-code "${idle_xml}" idle-inhibit.c
      DEPENDS "${idle_xml}" VERBATIM)
    target_sources(displayidle PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/idle-inhibit-client.h" "${CMAKE_CURRENT_BINARY_DIR}/idle-inhibit.c")
    target_include_directories(displayidle PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(displayidle PRIVATE FEATHER_IDLE_WAYLAND)
    target_link_libraries(displayidle PRIVATE Qt6::GuiPrivate PkgConfig::WAYLAND)
    message(STATUS "Using Wayland idle inhibition for fullscreen video")
  endif()
endif()

file(GLOB sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
add_executable(feather-desktop ${sources} src/resources.qrc)
target_link_libraries(feather-desktop PRIVATE displayidle
  Qt6::Core Qt6::Concurrent Qt6::Gui Qt6::Sql Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::WebSockets Qt6::DBus Qt6::Multimedia OpenSSL::Crypto PkgConfig::SECP PkgConfig::MD4C PkgConfig::ZXING PkgConfig::AVIF PkgConfig::HEIF PkgConfig::FFMPEG)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
  target_link_libraries(feather-desktop PRIVATE PkgConfig::GIO)
endif()
find_package(ICU COMPONENTS uc QUIET)
if(ICU_FOUND)
  target_link_libraries(feather-desktop PRIVATE ICU::uc)
  target_compile_definitions(feather-desktop PRIVATE FEATHER_HAS_ICU)
endif()
target_compile_options(feather-desktop PRIVATE -Wall -Wextra)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(PROGRAMS bin/setup-translation DESTINATION ${CMAKE_INSTALL_BINDIR} RENAME feather-setup-translation)
install(TARGETS feather-desktop RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/feather-desktop.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/feather-desktop.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE share/NOTICE share/Apache-2.0.txt src/emoji/UNICODE-LICENSE.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/feather-desktop)
install(DIRECTORY share/client-icons DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/feather-desktop)

# Keep the helper and its locked runtime dependencies next to the development binary.
file(CREATE_LINK "${CMAKE_CURRENT_SOURCE_DIR}/bin/setup-translation" "${CMAKE_CURRENT_BINARY_DIR}/feather-setup-translation" SYMBOLIC)
file(CREATE_LINK "${CMAKE_CURRENT_SOURCE_DIR}/bridge" "${CMAKE_CURRENT_BINARY_DIR}/bridge" SYMBOLIC)
install(FILES bridge/identities.js bridge/translate.py bridge/main.js bridge/actions.js bridge/relays.js bridge/settings.js bridge/pow.js bridge/lists.js bridge/polls.js bridge/blossom.js bridge/composer.js bridge/signer.js bridge/wallet.js bridge/payments.js bridge/receipts.js bridge/verify.js bridge/preview.js bridge/previews.js bridge/podcasts.js bridge/splits.js bridge/keyring.js bridge/package.json
        DESTINATION ${CMAKE_INSTALL_DATADIR}/feather-desktop/bridge)
install(DIRECTORY bridge/node_modules DESTINATION ${CMAKE_INSTALL_DATADIR}/feather-desktop/bridge)
find_program(NODE_EXECUTABLE node REQUIRED)
