#
# Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
#
# SPDX-License-Identifier: MIT
#

cmake_minimum_required(VERSION 3.22)

#---------------------------------------------------------------------------------------------------
# Project definition
#---------------------------------------------------------------------------------------------------
#
# AUTOMOC and AUTOUIC are on for the whole tree: the library, the tests and the tutorial are all
# made of QObject classes, and two of the library's classes are built from .ui forms.
#
#---------------------------------------------------------------------------------------------------

project(QSimpleUpdater
  VERSION 3.0.0
  DESCRIPTION "Automatic update library for Qt applications"
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)

#---------------------------------------------------------------------------------------------------
# Build options
#---------------------------------------------------------------------------------------------------
#
# The defaults differ between a standalone build and a build as part of another project
# (add_subdirectory / FetchContent): a host gets the library and nothing else unless it asks.
#
# Library:
#   QSIMPLE_UPDATER_BUILD_SHARED   - Shared library instead of static (OFF)
#   QSIMPLE_UPDATER_INSTALL        - Install rules and the CMake package (standalone: ON, else OFF)
#
# Extras:
#   QSIMPLE_UPDATER_BUILD_TESTS    - Build the test suites (standalone: ON, as a subproject: OFF)
#   QSIMPLE_UPDATER_BUILD_TUTORIAL - Build the example application (OFF)
#   QSIMPLE_UPDATER_COVERAGE       - Instrument the build for a coverage report; GCC and Clang (OFF)
#
#---------------------------------------------------------------------------------------------------

option(QSIMPLE_UPDATER_BUILD_SHARED   "Build a shared library"            OFF)
option(QSIMPLE_UPDATER_INSTALL        "Generate install rules"            ${PROJECT_IS_TOP_LEVEL})
option(QSIMPLE_UPDATER_BUILD_TESTS    "Build the unit tests"              ${PROJECT_IS_TOP_LEVEL})
option(QSIMPLE_UPDATER_BUILD_TUTORIAL "Build the example application"     OFF)
option(QSIMPLE_UPDATER_COVERAGE       "Instrument the build for coverage" OFF)

#---------------------------------------------------------------------------------------------------
# Qt
#---------------------------------------------------------------------------------------------------
#
# Qt 6 only. Network fetches the definitions and the update, Widgets draws the prompts and the
# download dialog. All four modules are PUBLIC because a static library hands its dependencies
# to whatever links it.
#
#---------------------------------------------------------------------------------------------------

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Widgets)

#---------------------------------------------------------------------------------------------------
# Library
#---------------------------------------------------------------------------------------------------
#
# QSU_LIBRARY_SOURCES:
#   Kept in a variable because tests/CMakeLists.txt compiles the same files into the suite that
#   covers the classes a shared library does not export.
#
# qt_add_resources:
#   The download dialog's icon. Downloader calls Q_INIT_RESOURCE(qsimpleupdater), which is what
#   keeps the resource alive in a static library.
#
# version.rc (Windows, shared library):
#   The version block Explorer shows for the DLL, filled in from the project version.
#
#---------------------------------------------------------------------------------------------------

set(QSU_LIBRARY_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/include/QSimpleUpdater.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/QSimpleUpdater.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Updater.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Updater.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Downloader.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Downloader.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Downloader.ui
  ${CMAKE_CURRENT_SOURCE_DIR}/src/AuthenticateDialog.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/AuthenticateDialog.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/AuthenticateDialog.ui
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Transport.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/Transport.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/FtpReply.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/FtpReply.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/QsuAssert.h
)

set(QSU_LIBRARY_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/etc/resources/qsimpleupdater.qrc)

set(QSU_LIBRARY_TYPE STATIC)
if(QSIMPLE_UPDATER_BUILD_SHARED)
  set(QSU_LIBRARY_TYPE SHARED)
endif()

qt_add_resources(QSU_RCC ${QSU_LIBRARY_RESOURCES})

add_library(QSimpleUpdater ${QSU_LIBRARY_TYPE}
  ${QSU_LIBRARY_SOURCES}
  ${QSU_RCC}
)

if(WIN32 AND QSIMPLE_UPDATER_BUILD_SHARED)
  configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/etc/resources/version.rc.in
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
    @ONLY
  )
  target_sources(QSimpleUpdater PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/version.rc)
endif()

target_include_directories(QSimpleUpdater PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:include/QSimpleUpdater>
)

target_link_libraries(QSimpleUpdater PUBLIC
  Qt6::Core
  Qt6::Gui
  Qt6::Network
  Qt6::Widgets
)

set_target_properties(QSimpleUpdater PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}
)

#---------------------------------------------------------------------------------------------------
# Symbol export, warnings and coverage
#---------------------------------------------------------------------------------------------------
#
# QSU_DECL (QSimpleUpdater.h):
#   QSU_SHARED marks the build of the shared library itself (dllexport on Windows) and QSU_IMPORT
#   reaches whoever links it (dllimport). A static library defines neither.
#
# DEBUG_POSTFIX (Windows):
#   Debug and release binaries can sit in one directory.
#
# Warnings:
#   Turned up only when the library is the project being built; a host keeps its own flags.
#
# QSIMPLE_UPDATER_COVERAGE:
#   --coverage is PUBLIC so that the test executables link the runtime that writes the counters.
#
#---------------------------------------------------------------------------------------------------

if(QSIMPLE_UPDATER_BUILD_SHARED)
  target_compile_definitions(QSimpleUpdater PRIVATE QSU_SHARED INTERFACE QSU_IMPORT)
endif()

if(WIN32)
  set_target_properties(QSimpleUpdater PROPERTIES DEBUG_POSTFIX d)
endif()

if(PROJECT_IS_TOP_LEVEL AND MSVC)
  target_compile_options(QSimpleUpdater PRIVATE /W4)
elseif(PROJECT_IS_TOP_LEVEL)
  target_compile_options(QSimpleUpdater PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(QSIMPLE_UPDATER_COVERAGE AND MSVC)
  message(FATAL_ERROR "QSimpleUpdater: QSIMPLE_UPDATER_COVERAGE needs GCC or Clang")
endif()

if(QSIMPLE_UPDATER_COVERAGE)
  target_compile_options(QSimpleUpdater PUBLIC --coverage -O0 -g)
  target_link_options(QSimpleUpdater PUBLIC --coverage)
endif()

#---------------------------------------------------------------------------------------------------
# Install
#---------------------------------------------------------------------------------------------------
#
# Only QSimpleUpdater.h is installed; everything under src/ is implementation. The package
# config lets a consumer write find_package(QSimpleUpdater) and link QSimpleUpdater::QSimpleUpdater.
#
# CMAKE_INSTALL_PREFIX:
#   Defaults to <build>/install instead of a system directory, so an install without a prefix
#   never needs root and never lands in /usr/local by surprise.
#
#---------------------------------------------------------------------------------------------------

if(QSIMPLE_UPDATER_INSTALL AND CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  set(CMAKE_INSTALL_PREFIX "${CMAKE_CURRENT_BINARY_DIR}/install" CACHE PATH "Install prefix" FORCE)
endif()

if(QSIMPLE_UPDATER_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)

  install(TARGETS QSimpleUpdater
    EXPORT QSimpleUpdaterTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  )

  install(FILES
    include/QSimpleUpdater.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/QSimpleUpdater
  )

  install(EXPORT QSimpleUpdaterTargets
    FILE QSimpleUpdaterTargets.cmake
    NAMESPACE QSimpleUpdater::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QSimpleUpdater
  )

  configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/QSimpleUpdaterConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/QSimpleUpdaterConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QSimpleUpdater
  )

  write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/QSimpleUpdaterConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
  )

  install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/QSimpleUpdaterConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/QSimpleUpdaterConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QSimpleUpdater
  )
endif()

#---------------------------------------------------------------------------------------------------
# Tests and tutorial
#---------------------------------------------------------------------------------------------------

if(QSIMPLE_UPDATER_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(QSIMPLE_UPDATER_BUILD_TUTORIAL)
  add_subdirectory(tutorial)
endif()
