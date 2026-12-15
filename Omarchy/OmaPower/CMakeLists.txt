cmake_minimum_required(VERSION 3.21)
project(omapower VERSION 2.0.0 LANGUAGES CXX)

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
file(GLOB omapower_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omapower_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omapower_core STATIC ${omapower_sources})
target_compile_definitions(omapower_core PUBLIC OMAPOWER_VERSION="${PROJECT_VERSION}")
target_include_directories(omapower_core PUBLIC src)
target_link_libraries(omapower_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(omapower_core PUBLIC -Wall -Wextra)

add_executable(omapower src/main.cpp src/resources.qrc)
target_link_libraries(omapower PRIVATE omapower_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omapower_tests tests/omapower_tests.cpp src/resources.qrc)
target_link_libraries(omapower_tests PRIVATE omapower_core Qt6::Test)
add_test(NAME omapower_tests COMMAND omapower_tests)
set_tests_properties(omapower_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omapower RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omapower.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omapower.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE share/LICENSE.lucide DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omapower)

# A direct per-user install also registers Setup > OmaPower. Packaged and
# staged builds leave the user's files alone; the setup command does it then.
install(CODE [[
  if("$ENV{DESTDIR}" STREQUAL "" AND CMAKE_INSTALL_PREFIX STREQUAL "$ENV{HOME}/.local")
    execute_process(COMMAND "${CMAKE_INSTALL_PREFIX}/bin/omapower" menu install
                    COMMAND_ERROR_IS_FATAL ANY)
  endif()
]])
