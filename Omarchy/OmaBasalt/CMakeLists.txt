cmake_minimum_required(VERSION 3.21)
project(omabasalt LANGUAGES CXX)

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
file(GLOB omabasalt_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omabasalt_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omabasalt_core STATIC ${omabasalt_sources})
target_include_directories(omabasalt_core PUBLIC src)
target_link_libraries(omabasalt_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(omabasalt_core PUBLIC -Wall -Wextra)

add_executable(omabasalt src/main.cpp src/resources.qrc)
target_link_libraries(omabasalt PRIVATE omabasalt_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omabasalt_tests tests/omabasalt_tests.cpp src/resources.qrc)
target_link_libraries(omabasalt_tests PRIVATE omabasalt_core Qt6::Test)
add_test(NAME omabasalt_tests COMMAND omabasalt_tests)
add_test(NAME desk_server_tests COMMAND python3 -B ${CMAKE_SOURCE_DIR}/tests/desk_server_tests.py)
set_tests_properties(omabasalt_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omabasalt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omabasalt.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omabasalt.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omabasalt)
install(PROGRAMS service/omabasalt-server DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES service/options.json service/desk_server.py service/components.py service/vram.py DESTINATION ${CMAKE_INSTALL_DATADIR}/omabasalt)
install(FILES service/omabasalt-restore.service DESTINATION ${CMAKE_INSTALL_DATADIR}/systemd/user)
