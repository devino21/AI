cmake_minimum_required(VERSION 3.21)
project(omawindock VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB omawindock_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omawindock_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omawindock_core STATIC ${omawindock_sources})
target_compile_definitions(omawindock_core PUBLIC OMAWINDOCK_VERSION="${PROJECT_VERSION}")
target_include_directories(omawindock_core PUBLIC src)
target_link_libraries(omawindock_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(omawindock_core PUBLIC -Wall -Wextra)

add_executable(omawindock src/main.cpp src/resources.qrc)
target_link_libraries(omawindock PRIVATE omawindock_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omawindock_tests tests/omawindock_tests.cpp src/resources.qrc)
target_link_libraries(omawindock_tests PRIVATE omawindock_core Qt6::Test)
add_test(NAME omawindock_tests COMMAND omawindock_tests)
set_tests_properties(omawindock_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omawindock RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omawindock.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omawindock.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE plugin/LICENSE.omarchy DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omawindock)

# A direct per-user install also adds Setup > OmaWinDock to the Omarchy menu.
# Packaged and staged builds leave the user's files alone; `omawindock on`
# adds it then, along with the dock.
install(CODE [[
  if("$ENV{DESTDIR}" STREQUAL "" AND CMAKE_INSTALL_PREFIX STREQUAL "$ENV{HOME}/.local")
    execute_process(COMMAND "${CMAKE_INSTALL_PREFIX}/bin/omawindock" menu install
                    COMMAND_ERROR_IS_FATAL ANY)
  endif()
]])
