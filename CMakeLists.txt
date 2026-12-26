# TimeControl.asi: the clock's speed and time, with a menu, on ViceHook, V.I.S.E. or ScriptHook VI (see README.md).
#
#   cmake -S . -B build -A x64
#   cmake --build build --config Release
#   -> build/mods-drop: TimeControl.asi, TimeControl.ini and TimeControl.manifest.ini, nothing else
# The tests: see README.md.
#
# The headers of the three script hooks are in third_party. Nothing is linked against any of them.
# -DVICEHOOK_SDK=<folder> points at another ViceHook SDK with inc/main.h.
cmake_minimum_required(VERSION 3.21)
project(TimeControl CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "The game is x64 only: configure with -A x64")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")  # static CRT: no VC++ redist

set(VICEHOOK_SDK "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vicehook" CACHE PATH "ViceHook SDK folder (inc/)")
get_filename_component(VICEHOOK_SDK "${VICEHOOK_SDK}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT EXISTS "${VICEHOOK_SDK}/inc/main.h")
  message(FATAL_ERROR "No ViceHook SDK at ${VICEHOOK_SDK} (needs inc/main.h): pass -DVICEHOOK_SDK=<folder>.")
endif()

add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
add_compile_options(/W4 /utf-8 /permissive-)

add_library(TimeControlCore STATIC src/Clock.cpp src/Config.cpp src/Keys.cpp src/Menu.cpp)
target_include_directories(TimeControlCore PUBLIC src)

add_library(TimeControl SHARED src/App.cpp src/Hosts.cpp src/HostViceHook.cpp src/HostVise.cpp src/HostShvi.cpp)
set_target_properties(TimeControl PROPERTIES PREFIX "" SUFFIX ".asi")
target_include_directories(TimeControl PRIVATE "${VICEHOOK_SDK}/inc")
target_link_libraries(TimeControl PRIVATE TimeControlCore)
add_custom_command(TARGET TimeControl POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/mods-drop"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:TimeControl>" "${CMAKE_CURRENT_SOURCE_DIR}/TimeControl.ini"
          "${CMAKE_CURRENT_SOURCE_DIR}/TimeControl.manifest.ini" "${CMAKE_BINARY_DIR}/mods-drop")

# Off by default, and best built in a folder of their own: they make a stand-in for ViceHook that must not reach a game.
option(TIMECONTROL_TESTS "Build the tests" OFF)
if(TIMECONTROL_TESTS)
  enable_testing()
  add_executable(CoreTests tests/CoreTests.cpp)
  target_link_libraries(CoreTests PRIVATE TimeControlCore)
  target_compile_definitions(CoreTests PRIVATE DEFAULT_INI="${CMAKE_CURRENT_SOURCE_DIR}/TimeControl.ini")
  add_test(NAME core COMMAND CoreTests)

  # TimeControl.asi itself, on stand-ins for the three script hooks around a small game clock.
  add_library(FakeViceHook SHARED tests/FakeViceHook.cpp)
  set_target_properties(FakeViceHook PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fake"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fake")
  target_include_directories(FakeViceHook PRIVATE "${VICEHOOK_SDK}/inc")
  target_compile_definitions(FakeViceHook PRIVATE VICEHOOK_BUILDING)
  add_executable(HostTests tests/HostTests.cpp)
  add_dependencies(HostTests TimeControl FakeViceHook)
  foreach(hook vicehook vise shvi port twice)
    add_test(NAME ${hook} COMMAND HostTests ${hook} "$<TARGET_FILE:TimeControl>" "$<TARGET_FILE:FakeViceHook>")
  endforeach()
endif()
