cmake_minimum_required(VERSION 3.21)
project(omacertinstall LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test Concurrent)
find_package(OpenSSL REQUIRED)
find_package(SQLite3 REQUIRED)
if(NOT TARGET SQLite3::SQLite3)
  add_library(SQLite3::SQLite3 ALIAS SQLite::SQLite3)
endif()

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB omacertinstall_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omacertinstall_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omacertinstall_core STATIC ${omacertinstall_sources})
target_include_directories(omacertinstall_core PUBLIC src)
target_link_libraries(omacertinstall_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Concurrent OpenSSL::Crypto SQLite3::SQLite3)
target_compile_definitions(omacertinstall_core PRIVATE OPENSSL_API_COMPAT=30000)
target_compile_options(omacertinstall_core PUBLIC -Wall -Wextra)

add_executable(omacertinstall src/main.cpp src/resources.qrc)
target_link_libraries(omacertinstall PRIVATE omacertinstall_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omacertinstall_tests tests/omacertinstall_tests.cpp src/resources.qrc)
target_link_libraries(omacertinstall_tests PRIVATE omacertinstall_core Qt6::Test)
add_test(NAME omacertinstall_tests COMMAND omacertinstall_tests)
set_tests_properties(omacertinstall_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omacertinstall RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omacertinstall.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omacertinstall.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omacertinstall)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME local_trust_lifecycle
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/trust.py $<TARGET_FILE:omacertinstall>)
set_tests_properties(local_trust_lifecycle PROPERTIES TIMEOUT 60)
add_executable(workflow_tests tests/workflow.cpp src/resources.qrc)
target_link_libraries(workflow_tests PRIVATE omacertinstall_core Qt6::Test)
add_test(NAME workflow_tests COMMAND workflow_tests)
set_tests_properties(workflow_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 45)

# Installed inert. Only the Dashboard can opt the current user into reminders.
install(FILES share/omacertinstall-notify.service share/omacertinstall-notify.timer
        DESTINATION ${CMAKE_INSTALL_DATADIR}/systemd/user)
