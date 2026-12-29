#
# Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
#
# SPDX-License-Identifier: MIT
#

cmake_minimum_required(VERSION 3.22)

#---------------------------------------------------------------------------------------------------
# Project definition
#---------------------------------------------------------------------------------------------------
#
# C is enabled next to C++ because the fetched SDL3 is a C library. AUTOMOC is on for the whole
# tree: every class here is a QObject.
#
#---------------------------------------------------------------------------------------------------

project(QJoysticks
  VERSION 2.0.1
  DESCRIPTION "Qt joystick input library (SDL3 statically embedded)"
  LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

#---------------------------------------------------------------------------------------------------
# Build options
#---------------------------------------------------------------------------------------------------
#
# The defaults differ between a standalone build and a build as part of another project
# (add_subdirectory / FetchContent): a host gets a static library with no keyboard joystick and no
# tests unless it asks for them.
#
# Library:
#   QJOYSTICKS_BUILD_SHARED     - Shared library (standalone: ON, as a subproject: OFF)
#   QJOYSTICKS_VIRTUAL_JOYSTICK - Keyboard joystick, adds Qt Gui (standalone: ON, else OFF)
#
# SDL3:
#   QJOYSTICKS_SDL              - Build the SDL3 backend that reads real joysticks (ON)
#   QJOYSTICKS_FETCH_SDL        - Fetch SDL3 and embed it statically; OFF uses find_package (ON)
#   QJOYSTICKS_SDL_TAG          - SDL3 git tag to fetch. Bumping it also means bumping SDL3_TAG
#                                 in .github/workflows/tag-build-artifacts.yml
#
# Extras:
#   QJOYSTICKS_BUILD_TESTS      - Build tst_qjoysticks (standalone: ON, as a subproject: OFF)
#   QJOYSTICKS_BUILD_EXAMPLES   - Build the QML example (OFF)
#
#---------------------------------------------------------------------------------------------------

option(QJOYSTICKS_BUILD_SHARED     "Build a shared library"             ${PROJECT_IS_TOP_LEVEL})
option(QJOYSTICKS_VIRTUAL_JOYSTICK "Build the keyboard joystick"        ${PROJECT_IS_TOP_LEVEL})
option(QJOYSTICKS_SDL              "Read real joysticks through SDL3"   ON)
option(QJOYSTICKS_FETCH_SDL        "Fetch SDL3 and embed it statically" ON)
option(QJOYSTICKS_BUILD_TESTS      "Build the unit tests"               ${PROJECT_IS_TOP_LEVEL})
option(QJOYSTICKS_BUILD_EXAMPLES   "Build the example application"      OFF)

set(QJOYSTICKS_SDL_TAG "release-3.4.22" CACHE STRING "SDL3 git tag fetched by QJOYSTICKS_FETCH_SDL")

#---------------------------------------------------------------------------------------------------
# Qt
#---------------------------------------------------------------------------------------------------
#
# Qt Core is the only requirement. The keyboard joystick reads key events, which brings in Gui.
# Nothing here needs Widgets: the joystick watches the application object, whatever its class.
#
#---------------------------------------------------------------------------------------------------

set(QJ_QT_COMPONENTS Core)
if(QJOYSTICKS_VIRTUAL_JOYSTICK)
  list(APPEND QJ_QT_COMPONENTS Gui)
endif()

find_package(Qt6 REQUIRED COMPONENTS ${QJ_QT_COMPONENTS})

#---------------------------------------------------------------------------------------------------
# SDL3: fetched and embedded
#---------------------------------------------------------------------------------------------------
#
# SDL3 comes from the first of these that applies:
#   1. An SDL3::SDL3 target the host project already defined. Nothing is fetched or changed.
#   2. QJOYSTICKS_FETCH_SDL=ON (this section): SDL3 at QJOYSTICKS_SDL_TAG, built static.
#   3. QJOYSTICKS_FETCH_SDL=OFF (next section): an installed SDL3 found by find_package.
#
# Subsystems:
#   Only what joystick input needs is built. Audio, video, GPU, render, camera, sensor, dialog
#   and tray are off, which is why the library never starts more than SDL's gamepad subsystem.
#
# SDL_HIDAPI_LIBUSB=OFF:
#   SDL's optional libusb controller drivers load a libusb shared library at run time, and SDL
#   stops the configure when a host that prefers static libraries offers it only libusb-1.0.a.
#   The native HID backends stay on, and the build no longer depends on which libusb the machine
#   has.
#
# SDL_UNIX_CONSOLE_BUILD=ON:
#   SDL refuses to configure on Linux without X11 or Wayland headers unless told that no window
#   will ever be created, which is the case here.
#
# CMAKE_POSITION_INDEPENDENT_CODE:
#   The static SDL3 archive is linked into the shared QJoysticks library, so its objects have to
#   be position independent too.
#
# hid_darwin_* renames (macOS):
#   SDL bundles its own hidapi and renames its functions to PLATFORM_hid_*, except the four
#   macOS-only hid_darwin_* ones. A host application that also links hidapi then fails to link
#   with duplicate symbols, so SDL's copies are renamed the same way.
#
#---------------------------------------------------------------------------------------------------

if(QJOYSTICKS_SDL AND QJOYSTICKS_FETCH_SDL AND NOT TARGET SDL3::SDL3)
  include(FetchContent)

  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)
  set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)

  foreach(QJ_SDL_SUBSYSTEM AUDIO VIDEO GPU RENDER CAMERA SENSOR DIALOG TRAY)
    set(SDL_${QJ_SDL_SUBSYSTEM} OFF CACHE BOOL "" FORCE)
  endforeach()

  if(QJOYSTICKS_BUILD_SHARED)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  endif()

  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG ${QJOYSTICKS_SDL_TAG}
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(SDL3)

  if(APPLE AND TARGET SDL3-static)
    target_compile_definitions(SDL3-static PRIVATE
      hid_darwin_get_location_id=PLATFORM_hid_darwin_get_location_id
      hid_darwin_set_open_exclusive=PLATFORM_hid_darwin_set_open_exclusive
      hid_darwin_get_open_exclusive=PLATFORM_hid_darwin_get_open_exclusive
      hid_darwin_is_device_open_exclusive=PLATFORM_hid_darwin_is_device_open_exclusive
    )
  endif()
endif()

#---------------------------------------------------------------------------------------------------
# SDL3: installed
#---------------------------------------------------------------------------------------------------
#
# With QJOYSTICKS_FETCH_SDL=OFF the SDL3 of the machine is used as it was built. Whatever the
# source, the backend cannot be built without an SDL3::SDL3 target, so its absence stops the
# configure here instead of failing later at link time.
#
#---------------------------------------------------------------------------------------------------

if(QJOYSTICKS_SDL AND NOT QJOYSTICKS_FETCH_SDL AND NOT TARGET SDL3::SDL3)
  find_package(SDL3 CONFIG REQUIRED)
endif()

if(QJOYSTICKS_SDL AND NOT TARGET SDL3::SDL3)
  message(FATAL_ERROR "QJoysticks: QJOYSTICKS_SDL is ON but no SDL3::SDL3 target is available")
endif()

#---------------------------------------------------------------------------------------------------
# Library
#---------------------------------------------------------------------------------------------------
#
# The sources below are always built: the public class, the backend interface and the scripted
# backend, none of which needs SDL. Qt Core is PUBLIC because the public headers include it.
#
#---------------------------------------------------------------------------------------------------

set(QJ_LIBRARY_TYPE STATIC)
if(QJOYSTICKS_BUILD_SHARED)
  set(QJ_LIBRARY_TYPE SHARED)
endif()

add_library(QJoysticks ${QJ_LIBRARY_TYPE}
  src/QJoysticks.h
  src/QJoysticks.cpp
  src/QJoysticks/JoysticksCommon.h
  src/QJoysticks/JoystickBackend.h
  src/QJoysticks/JoystickBackend.cpp
  src/QJoysticks/ScriptedJoysticks.h
  src/QJoysticks/ScriptedJoysticks.cpp
)

target_include_directories(QJoysticks PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:include>
)

target_link_libraries(QJoysticks PUBLIC Qt6::Core)

#---------------------------------------------------------------------------------------------------
# Optional components
#---------------------------------------------------------------------------------------------------
#
# SDL backend:
#   SDL3 is linked PRIVATE. SDL_Joysticks.cpp is the only file that includes an SDL header, so
#   hosts and users of the shared library compile without SDL on their include path.
#
# Keyboard joystick:
#   Gui is linked PRIVATE: only VirtualJoystick.cpp includes a Gui header (QKeyEvent), and no
#   public header does.
#
#---------------------------------------------------------------------------------------------------

if(QJOYSTICKS_SDL)
  target_sources(QJoysticks PRIVATE
    src/QJoysticks/SDL_Joysticks.h
    src/QJoysticks/SDL_Joysticks.cpp
  )
  target_compile_definitions(QJoysticks PRIVATE QJOYSTICKS_SDL)
  target_link_libraries(QJoysticks PRIVATE SDL3::SDL3)
endif()

if(QJOYSTICKS_VIRTUAL_JOYSTICK)
  target_sources(QJoysticks PRIVATE
    src/QJoysticks/VirtualJoystick.h
    src/QJoysticks/VirtualJoystick.cpp
  )
  target_compile_definitions(QJoysticks PRIVATE QJOYSTICKS_VIRTUAL_JOYSTICK)
  target_link_libraries(QJoysticks PRIVATE Qt6::Gui)
endif()

#---------------------------------------------------------------------------------------------------
# Symbol export and linking
#---------------------------------------------------------------------------------------------------
#
# QJOYSTICKS_EXPORT (JoysticksCommon.h):
#   QJOYSTICKS_LIBRARY marks the build of the shared library itself (dllexport on Windows).
#   QJOYSTICKS_STATIC is PUBLIC so that users of the static library see no dllimport.
#
# Linux shared library:
#   The .so is self-contained apart from Qt and the system libraries. --exclude-libs,ALL hides
#   every symbol of the statically linked SDL3 archive so it can never clash with an
#   application's own SDL, and --no-undefined fails the build when a symbol is left unresolved.
#   The C++ API must stay exported, so there is no hidden visibility and no static libstdc++.
#
#---------------------------------------------------------------------------------------------------

if(QJOYSTICKS_BUILD_SHARED)
  target_compile_definitions(QJoysticks PRIVATE QJOYSTICKS_LIBRARY)
else()
  target_compile_definitions(QJoysticks PUBLIC QJOYSTICKS_STATIC)
endif()

if(UNIX AND NOT APPLE AND QJOYSTICKS_BUILD_SHARED)
  target_link_options(QJoysticks PRIVATE
    -Wl,--exclude-libs,ALL
    -Wl,--no-undefined
    -Wl,--as-needed
  )
endif()

#---------------------------------------------------------------------------------------------------
# Install
#---------------------------------------------------------------------------------------------------
#
# Only the headers consumers need are installed. SDL_Joysticks.h and VirtualJoystick.h are
# implementation headers and are not shipped.
#
#---------------------------------------------------------------------------------------------------

include(GNUInstallDirs)

install(TARGETS QJoysticks
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(FILES
  src/QJoysticks.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(FILES
  src/QJoysticks/JoysticksCommon.h
  src/QJoysticks/JoystickBackend.h
  src/QJoysticks/ScriptedJoysticks.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/QJoysticks
)

#---------------------------------------------------------------------------------------------------
# Tests and examples
#---------------------------------------------------------------------------------------------------

if(QJOYSTICKS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(QJOYSTICKS_BUILD_EXAMPLES)
  add_subdirectory(examples/JoystickList)
endif()
