#
# Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
#
# SPDX-License-Identifier: MIT
#

cmake_minimum_required(VERSION 3.22)

project(QJoysticks
    VERSION 2.0.0
    DESCRIPTION "Qt joystick input library (SDL3 statically embedded)"
    LANGUAGES C CXX)

#-------------------------------------------------------------------------------
# Options
#-------------------------------------------------------------------------------
#
# The defaults differ between a standalone build and a build as part of another
# project (add_subdirectory / FetchContent): a host gets a static library with
# no keyboard joystick and no tests unless it asks for them.
#

option(QJOYSTICKS_BUILD_SHARED "Build QJoysticks as a shared library" ${PROJECT_IS_TOP_LEVEL})
option(QJOYSTICKS_SDL "Read real joysticks through SDL3" ON)
option(QJOYSTICKS_FETCH_SDL "Download SDL3 and embed it statically (OFF: use find_package)" ON)
option(QJOYSTICKS_VIRTUAL_JOYSTICK "Build the keyboard joystick (needs Qt Widgets)"
       ${PROJECT_IS_TOP_LEVEL})
option(QJOYSTICKS_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})
option(QJOYSTICKS_BUILD_EXAMPLES "Build the example application" OFF)

set(QJOYSTICKS_SDL_TAG "release-3.4.22" CACHE STRING "SDL3 git tag fetched by QJOYSTICKS_FETCH_SDL")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

#-------------------------------------------------------------------------------
# Qt
#-------------------------------------------------------------------------------

set(QJ_QT_COMPONENTS Core)
if(QJOYSTICKS_VIRTUAL_JOYSTICK)
    list(APPEND QJ_QT_COMPONENTS Gui Widgets)
endif()

find_package(Qt6 REQUIRED COMPONENTS ${QJ_QT_COMPONENTS})

#-------------------------------------------------------------------------------
# SDL3
#-------------------------------------------------------------------------------
#
# Order of preference:
#   1. An SDL3::SDL3 target the host project already defined.
#   2. QJOYSTICKS_FETCH_SDL=ON: SDL3 at QJOYSTICKS_SDL_TAG, built static with
#      only what joystick input needs (no audio, video, GPU, render, camera,
#      sensor, dialog or tray).
#   3. QJOYSTICKS_FETCH_SDL=OFF: an installed SDL3 found by find_package.
#

if(QJOYSTICKS_SDL AND NOT TARGET SDL3::SDL3)
    if(QJOYSTICKS_FETCH_SDL)
        include(FetchContent)

        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
        set(SDL_VIDEO OFF CACHE BOOL "" FORCE)
        set(SDL_GPU OFF CACHE BOOL "" FORCE)
        set(SDL_RENDER OFF CACHE BOOL "" FORCE)
        set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
        set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
        set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
        set(SDL_TRAY OFF CACHE BOOL "" FORCE)

        # SDL's optional libusb controller drivers load a libusb shared library at
        # run time, and SDL stops the configure when a host that prefers static
        # libraries offers it only libusb-1.0.a. The native HID backends stay on,
        # and the build no longer depends on which libusb the machine has.
        set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)

        # SDL refuses to configure on Linux without X11 or Wayland headers unless
        # told that no window will ever be created, which is the case here.
        set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
        if(QJOYSTICKS_BUILD_SHARED)
            set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        endif()

        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG ${QJOYSTICKS_SDL_TAG}
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(SDL3)

        # SDL bundles its own hidapi and renames its functions to PLATFORM_hid_*,
        # except the four macOS-only hid_darwin_* ones. A host application that
        # also links hidapi then fails to link with duplicate symbols, so SDL's
        # copies are renamed the same way.
        if(APPLE AND TARGET SDL3-static)
            target_compile_definitions(SDL3-static PRIVATE
                hid_darwin_get_location_id=PLATFORM_hid_darwin_get_location_id
                hid_darwin_set_open_exclusive=PLATFORM_hid_darwin_set_open_exclusive
                hid_darwin_get_open_exclusive=PLATFORM_hid_darwin_get_open_exclusive
                hid_darwin_is_device_open_exclusive=PLATFORM_hid_darwin_is_device_open_exclusive)
        endif()
    else()
        find_package(SDL3 CONFIG REQUIRED)
    endif()
endif()

if(QJOYSTICKS_SDL AND NOT TARGET SDL3::SDL3)
    message(FATAL_ERROR "QJoysticks: QJOYSTICKS_SDL is ON but no SDL3::SDL3 target is available")
endif()

#-------------------------------------------------------------------------------
# Library
#-------------------------------------------------------------------------------

set(QJ_LIB_TYPE STATIC)
if(QJOYSTICKS_BUILD_SHARED)
    set(QJ_LIB_TYPE SHARED)
endif()

add_library(QJoysticks ${QJ_LIB_TYPE}
    src/QJoysticks.h
    src/QJoysticks.cpp
    src/QJoysticks/JoysticksCommon.h
    src/QJoysticks/JoystickBackend.h
    src/QJoysticks/JoystickBackend.cpp
    src/QJoysticks/ScriptedJoysticks.h
    src/QJoysticks/ScriptedJoysticks.cpp)

target_include_directories(QJoysticks
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<INSTALL_INTERFACE:include>)

target_link_libraries(QJoysticks PUBLIC Qt6::Core)

if(QJOYSTICKS_SDL)
    target_sources(QJoysticks PRIVATE
        src/QJoysticks/SDL_Joysticks.h
        src/QJoysticks/SDL_Joysticks.cpp)
    target_compile_definitions(QJoysticks PRIVATE QJOYSTICKS_SDL)
    target_link_libraries(QJoysticks PRIVATE SDL3::SDL3)
endif()

if(QJOYSTICKS_VIRTUAL_JOYSTICK)
    target_sources(QJoysticks PRIVATE
        src/QJoysticks/VirtualJoystick.h
        src/QJoysticks/VirtualJoystick.cpp)
    target_compile_definitions(QJoysticks PRIVATE QJOYSTICKS_VIRTUAL_JOYSTICK)
    target_link_libraries(QJoysticks PUBLIC Qt6::Gui Qt6::Widgets)
endif()

# Export the public classes on Windows via QJOYSTICKS_EXPORT.
if(QJOYSTICKS_BUILD_SHARED)
    target_compile_definitions(QJoysticks PRIVATE QJOYSTICKS_LIBRARY)
else()
    target_compile_definitions(QJoysticks PUBLIC QJOYSTICKS_STATIC)
endif()

if(UNIX AND NOT APPLE AND QJOYSTICKS_BUILD_SHARED)
    # Self-contained .so (apart from Qt and system libs):
    #  - hide every symbol coming from the statically linked SDL3 archive so
    #    it can never clash with an app's own SDL
    #  - fail the build if any symbol is left unresolved
    # The C++ API must stay exported, so no hidden visibility and no static
    # libstdc++ here.
    target_link_options(QJoysticks PRIVATE
        -Wl,--exclude-libs,ALL
        -Wl,--no-undefined
        -Wl,--as-needed)
endif()

#-------------------------------------------------------------------------------
# Install
#-------------------------------------------------------------------------------
#
# Only the headers consumers need. SDL_Joysticks.h and VirtualJoystick.h are
# implementation headers and are not shipped.
#

include(GNUInstallDirs)
install(TARGETS QJoysticks
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES src/QJoysticks.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES
    src/QJoysticks/JoysticksCommon.h
    src/QJoysticks/JoystickBackend.h
    src/QJoysticks/ScriptedJoysticks.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/QJoysticks)

#-------------------------------------------------------------------------------
# Tests and examples
#-------------------------------------------------------------------------------

if(QJOYSTICKS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(QJOYSTICKS_BUILD_EXAMPLES)
    add_subdirectory(examples/JoystickList)
endif()
