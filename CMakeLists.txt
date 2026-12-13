cmake_minimum_required(VERSION 3.21)
project(feather-desktop VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Test WebSockets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SECP REQUIRED IMPORTED_TARGET libsecp256k1>=0.3)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB feather-desktop_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM feather-desktop_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(feather-desktop_core STATIC ${feather-desktop_sources})
target_include_directories(feather-desktop_core PUBLIC src)
target_link_libraries(feather-desktop_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::WebSockets PkgConfig::SECP)
target_compile_options(feather-desktop_core PUBLIC -Wall -Wextra)

add_executable(feather-desktop src/main.cpp src/resources.qrc)
target_link_libraries(feather-desktop PRIVATE feather-desktop_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(feather-desktop_tests tests/feather-desktop_tests.cpp src/resources.qrc)
target_link_libraries(feather-desktop_tests PRIVATE feather-desktop_core Qt6::Test)
add_test(NAME feather-desktop_tests COMMAND feather-desktop_tests)
set_tests_properties(feather-desktop_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS feather-desktop RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/feather-desktop.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/feather-desktop.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/feather-desktop)

# Keep the helper and its locked runtime dependencies next to the development binary.
file(CREATE_LINK "${CMAKE_CURRENT_SOURCE_DIR}/bridge" "${CMAKE_CURRENT_BINARY_DIR}/bridge" SYMBOLIC)
install(DIRECTORY bridge DESTINATION ${CMAKE_INSTALL_DATADIR}/feather-desktop
        PATTERN "*.test.js" EXCLUDE PATTERN "node_modules/ws" EXCLUDE)
find_program(NODE_EXECUTABLE node REQUIRED)
add_test(NAME bridge_tests COMMAND ${NODE_EXECUTABLE} --test WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bridge")
