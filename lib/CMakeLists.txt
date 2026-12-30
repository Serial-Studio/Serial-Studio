#
# Serial Studio
# https://serial-studio.com/
#
# Copyright (C) 2020–2025 Alex Spataru
#
# This file is dual-licensed:
#
# - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
# - Under the Serial Studio Commercial License for builds that include
#   any Pro functionality.
#
# You must comply with the terms of one of these licenses, depending
# on your use case.
#
# For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
# For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
#
# SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial

cmake_minimum_required(VERSION 3.20)

#---------------------------------------------------------------------------------------------------
# Save and clear global link flags
#---------------------------------------------------------------------------------------------------
#
# PIE (-pie) and other hardening link flags are meant for executables, not
# static libraries. Save them here and restore at the end so they only apply
# to the main application executable in app/.
#
#---------------------------------------------------------------------------------------------------

set(_SAVED_CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS}")
set(_SAVED_CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS}")
set(_SAVED_CMAKE_MODULE_LINKER_FLAGS "${CMAKE_MODULE_LINKER_FLAGS}")
set(_SAVED_CMAKE_STATIC_LINKER_FLAGS "${CMAKE_STATIC_LINKER_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS "")
set(CMAKE_SHARED_LINKER_FLAGS "")
set(CMAKE_MODULE_LINKER_FLAGS "")
set(CMAKE_STATIC_LINKER_FLAGS "")

#---------------------------------------------------------------------------------------------------
# FetchContent module setup
#---------------------------------------------------------------------------------------------------
#
# Configures CMake's FetchContent module for downloading dependencies:
#
# FetchContent:
#   - Modern CMake module for downloading external projects at configure time
#   - Replaces ExternalProject (which downloads at build time)
#   - Allows dependencies to be configured with parent project's settings
#
# FETCHCONTENT_QUIET=ON:
#   - Suppresses verbose output during downloads
#   - Cleaner CMake configuration output
#
# CMAKE_FIND_LIBRARY_SUFFIXES (UNIX only):
#   - Prioritizes static libraries (.a) over shared libraries (.so, .dylib)
#   - Ensures dependencies are statically linked (no runtime .so dependencies)
#   - Simplifies deployment (fewer files to distribute)
#
# Why FetchContent instead of system packages?
#   - Ensures consistent versions across all platforms
#   - Avoids version conflicts with system libraries
#   - Simplifies build process (no manual dependency installation)
#   - Better for sandboxed environments (Flathub, snap, AppImage)
#
# Note: USE_SYSTEM_ZLIB and USE_SYSTEM_EXPAT override FetchContent for
# those libraries when building in sandboxed environments
#
#---------------------------------------------------------------------------------------------------

include(FetchContent)
set(FETCHCONTENT_QUIET ON)
if(UNIX)
  set(CMAKE_FIND_LIBRARY_SUFFIXES ".a" ${CMAKE_FIND_LIBRARY_SUFFIXES})
endif()

#---------------------------------------------------------------------------------------------------
# Third-party library compilation flags
#---------------------------------------------------------------------------------------------------
#
# Defines compiler flags specifically for third-party libraries:
#
# Why separate flags for libraries?
#   - Third-party code often has warnings we can't (or don't want to) fix
#   - We don't need debug symbols or warnings for stable dependencies
#   - Symbol visibility control reduces binary size and link time
#
# MSVC (Visual Studio):
#   /w              - Disable all compiler warnings
#                     (third-party code may not be warning-clean)
#   /Zc:inline      - Remove unreferenced inline functions
#                     (reduces object file bloat)
#   /Gy             - Enable function-level linking (COMDAT folding)
#                     (allows linker to remove unused functions)
#
# GCC/Clang:
#   -w                          - Disable all warnings
#   -fvisibility=hidden         - Hide all symbols by default
#                                 (only export explicitly marked symbols)
#   -fvisibility-inlines-hidden - Hide C++ inline functions
#                                 (prevents inline function bloat in symbol table)
#   -fstack-protector-strong    - Stack canary protection (when ENABLE_HARDENING=ON)
#                                 Applied to third-party libs for defense-in-depth
#
# Benefits of hidden visibility:
#   - Smaller binary size (fewer exported symbols)
#   - Faster linking (less symbol resolution)
#   - Prevents symbol conflicts between libraries
#   - Better optimization (compiler can inline/devirtualize)
#
# These flags are applied to: KissFFT, QCodeEditor, QSimpleUpdater, mdflib,
# ZLIB, and EXPAT (when not using system libraries)
#
#---------------------------------------------------------------------------------------------------

if(MSVC)
  set(LIB_FLAGS
    /w
    /Zc:inline
    /Gy
  )
  if(ENABLE_HARDENING)
    list(APPEND LIB_FLAGS /GS)
  endif()
else()
  set(LIB_FLAGS
    -w
    -fvisibility=hidden
    -fvisibility-inlines-hidden
  )

  if(ENABLE_HARDENING)
    list(APPEND LIB_FLAGS -fstack-protector-strong)
  endif()
  set(LIB_LINK_FLAGS
    -fvisibility=hidden
  )
endif()

#---------------------------------------------------------------------------------------------------
# ZLIB compression library
#---------------------------------------------------------------------------------------------------
#
# ZLIB is required for:
#   - MDF4 file decompression (compressed data blocks)
#   - PNG image handling in Qt
#   - HTTP compression (gzip) for network operations
#
# Two acquisition modes:
#
# 1. System library (USE_SYSTEM_ZLIB=ON):
#    - Uses zlib provided by the OS package manager
#    - Required for Flathub builds (sandboxed environment)
#    - Typically /usr/lib/x86_64-linux-gnu/libz.so on Linux
#    - Install: sudo apt install zlib1g-dev (Debian/Ubuntu)
#              brew install zlib (macOS)
#              vcpkg install zlib (Windows)
#
# 2. FetchContent download (USE_SYSTEM_ZLIB=OFF, default):
#    - Downloads ZLIB 1.3.2 from GitHub (madler/zlib)
#    - Builds as static library (zlibstatic)
#    - Embedded in final executable (no runtime dependency)
#    - Better version control and consistency
#
# Configuration:
#   BUILD_SHARED_LIBS=OFF   - Build static library only
#   ZLIB_BUILD_SHARED=OFF   - Don't build libz.so/.dylib (1.3.2 option name)
#   ZLIB_BUILD_STATIC=ON    - Build zlibstatic
#   ZLIB_BUILD_TESTING=OFF  - Don't build test/ example programs
#   ZLIB_INSTALL=OFF        - Don't install to system (local build only)
#   SKIP_INSTALL_ALL=ON     - Same, under the pre-1.3.2 option name
#
# Alias target:
#   - Creates ZLIB::ZLIB alias for both system and FetchContent builds
#   - Allows uniform linking: target_link_libraries(target ZLIB::ZLIB)
#
# GIT_TAG is the commit of tag v1.3.2:
#   A tag is mutable; the commit it named when this pin was written is not.
#
#---------------------------------------------------------------------------------------------------

if(USE_SYSTEM_ZLIB)
  message(STATUS "Using system-provided ZLIB")
  find_package(ZLIB REQUIRED)

  if(NOT TARGET ZLIB::ZLIB)
    message(FATAL_ERROR "System ZLIB not found. Install zlib development package or set USE_SYSTEM_ZLIB=OFF")
  endif()

  message(STATUS "System ZLIB found: ${ZLIB_VERSION_STRING}")
else()
  message(STATUS "Fetching ZLIB 1.3.2 from GitHub...")

  FetchContent_Declare(
    zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG        da607da739fa6047df13e66a2af6b8bec7c2a498
    GIT_PROGRESS   FALSE
  )

  set(BUILD_SHARED_LIBS   OFF CACHE INTERNAL "Build static libraries"  FORCE)
  set(ZLIB_BUILD_SHARED   OFF CACHE BOOL     "Build zlib shared lib"   FORCE)
  set(ZLIB_BUILD_STATIC   ON  CACHE BOOL     "Build zlib static lib"   FORCE)
  set(ZLIB_BUILD_TESTING  OFF CACHE BOOL     "Build zlib examples"     FORCE)
  set(ZLIB_INSTALL        OFF CACHE BOOL     "Skip zlib installation"  FORCE)
  set(SKIP_INSTALL_ALL    ON  CACHE BOOL     "Skip zlib installation"  FORCE)

  FetchContent_MakeAvailable(zlib)

  if(TARGET zlibstatic)
    target_compile_options(zlibstatic PRIVATE ${LIB_FLAGS})
    if(NOT MSVC AND LIB_LINK_FLAGS)
      target_link_options(zlibstatic PRIVATE ${LIB_LINK_FLAGS})
    endif()
  endif()

  if(NOT TARGET ZLIB::ZLIB)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
  endif()

  set(ZLIB_FOUND          TRUE                                    CACHE INTERNAL "ZLIB found via FetchContent")
  set(ZLIB_INCLUDE_DIR    "${zlib_SOURCE_DIR}"                    CACHE INTERNAL "ZLIB include directory")
  set(ZLIB_INCLUDE_DIRS   "${zlib_SOURCE_DIR};${zlib_BINARY_DIR}" CACHE INTERNAL "ZLIB include directories")
  set(ZLIB_LIBRARY        "zlibstatic"                            CACHE INTERNAL "ZLIB library target")
  set(ZLIB_LIBRARIES      "zlibstatic"                            CACHE INTERNAL "ZLIB libraries")
  set(ZLIB_VERSION_STRING "1.3.2"                                 CACHE INTERNAL "ZLIB version")

  message(STATUS "ZLIB 1.3.2 fetched and configured")
endif()

#---------------------------------------------------------------------------------------------------
# EXPAT XML parser library
#---------------------------------------------------------------------------------------------------
#
# EXPAT is required for:
#   - MDF4 file parsing (XML metadata in MDF4 files)
#   - XML-based configuration files
#   - SVG rendering (Qt SVG uses EXPAT internally)
#
# Two acquisition modes:
#
# 1. System library (USE_SYSTEM_EXPAT=ON):
#    - Uses expat provided by the OS package manager
#    - Required for Flathub builds (sandboxed environment)
#    - Typically /usr/lib/x86_64-linux-gnu/libexpat.so on Linux
#    - Install: sudo apt install libexpat1-dev (Debian/Ubuntu)
#              brew install expat (macOS)
#              vcpkg install expat (Windows)
#
# 2. FetchContent download (USE_SYSTEM_EXPAT=OFF, default):
#    - Downloads EXPAT 2.8.3 from GitHub (libexpat/libexpat)
#    - Builds as static library
#    - Embedded in final executable (no runtime dependency)
#    - Better version control and consistency
#
# Configuration:
#   EXPAT_SHARED_LIBS=OFF     - Build static library only
#   EXPAT_BUILD_DOCS=OFF      - Don't build documentation
#   EXPAT_BUILD_EXAMPLES=OFF  - Don't build example programs
#   EXPAT_BUILD_TESTS=OFF     - Don't build unit tests
#   EXPAT_BUILD_TOOLS=OFF     - Don't build xmlwf tool
#   EXPAT_BUILD_FUZZERS=OFF   - Don't build fuzzing targets
#   EXPAT_BUILD_PKGCONFIG=OFF - Don't generate pkg-config file
#   EXPAT_ENABLE_INSTALL=OFF  - Don't install to system (local build only)
#
# Source subdirectory:
#   SOURCE_SUBDIR expat - EXPAT's CMakeLists.txt is in expat/ subdirectory
#
# Alias target:
#   - Creates expat::expat alias for both system and FetchContent builds
#   - Handles EXPAT::EXPAT → expat::expat alias for system packages
#   - Allows uniform linking: target_link_libraries(target expat::expat)
#
# GIT_TAG is the commit of tag R_2_8_3:
#   A tag is mutable; the commit it named when this pin was written is not.
#
#---------------------------------------------------------------------------------------------------

if(USE_SYSTEM_EXPAT)
  message(STATUS "Using system-provided EXPAT")
  find_package(EXPAT REQUIRED)

  if(NOT TARGET expat::expat)
    if(TARGET EXPAT::EXPAT)
      add_library(expat::expat ALIAS EXPAT::EXPAT)
    else()
      message(FATAL_ERROR "System EXPAT not found. Install expat development package or set USE_SYSTEM_EXPAT=OFF")
    endif()
  endif()

  message(STATUS "System EXPAT found: ${EXPAT_VERSION_STRING}")
else()
  message(STATUS "Fetching EXPAT 2.8.3 from GitHub...")

  FetchContent_Declare(
    expat
    GIT_REPOSITORY https://github.com/libexpat/libexpat.git
    GIT_TAG        92810461043fce37e70079b37ab1f04490a8f039
    GIT_PROGRESS   FALSE
    SOURCE_SUBDIR  expat
  )

  set(EXPAT_SHARED_LIBS     OFF CACHE BOOL "Build shared libraries"  FORCE)
  set(EXPAT_BUILD_DOCS      OFF CACHE BOOL "Build documentation"     FORCE)
  set(EXPAT_BUILD_EXAMPLES  OFF CACHE BOOL "Build examples"          FORCE)
  set(EXPAT_BUILD_TESTS     OFF CACHE BOOL "Build tests"             FORCE)
  set(EXPAT_BUILD_TOOLS     OFF CACHE BOOL "Build tools"             FORCE)
  set(EXPAT_BUILD_FUZZERS   OFF CACHE BOOL "Build fuzzers"           FORCE)
  set(EXPAT_BUILD_PKGCONFIG OFF CACHE BOOL "Build pkg-config file"   FORCE)
  set(EXPAT_ENABLE_INSTALL  OFF CACHE BOOL "Skip expat installation" FORCE)

  FetchContent_MakeAvailable(expat)

  target_compile_options(expat PRIVATE ${LIB_FLAGS})
  if(NOT MSVC AND LIB_LINK_FLAGS)
    target_link_options(expat PRIVATE ${LIB_LINK_FLAGS})
  endif()

  if(TARGET expat AND NOT TARGET expat::expat)
    add_library(expat::expat ALIAS expat)
    set(EXPAT_FOUND TRUE CACHE INTERNAL "EXPAT found via FetchContent")
    set(EXPAT_INCLUDE_DIRS "${expat_SOURCE_DIR}/expat/lib" CACHE INTERNAL "EXPAT include directories")
    set(EXPAT_LIBRARIES expat CACHE INTERNAL "EXPAT libraries")
  endif()

  message(STATUS "EXPAT 2.8.3 fetched and configured")
endif()

#---------------------------------------------------------------------------------------------------
# Internal third-party libraries
#---------------------------------------------------------------------------------------------------
#
# Builds local third-party libraries from lib/ subdirectories:
#
# OpenSSL (lib/OpenSSL/):
#   - target_link_openssl() is a no-op when ENABLE_GRPC=ON: gRPC bundles BoringSSL, which already
#     exports the OpenSSL-compatible crypto/SSL symbols (linking both duplicates them, a hard error
#     under clang-cl's lld-link).
#   - Otherwise Windows MSVC/MinGW and macOS download the prebuilt static OpenSSL pinned in
#     lib/OpenSSL/CMakeLists.txt; Linux links the distro OpenSSL via pkg-config.
#   - No first-party code calls it: license tokens are verified by TweetNaCl, OPC UA uses Mbed
#     TLS, and HTTPS and MQTT go through Qt's TLS backends.
#
# KissFFT (lib/KissFFT/):
#   - Fast Fourier Transform library for FFT plot widget
#   - C implementation, header-only with minimal compile-time config
#   - Used for: Real-time spectrum analysis, audio visualization
#   - Optimized with SSE/NEON SIMD instructions when available
#   - Bundled copy; cmake_minimum_required bumped to 3.10 to satisfy modern CMake
#
# QCodeEditor (lib/QCodeEditor/):
#   - Syntax-highlighted code editor widget
#   - Supports: JSON, JavaScript, Python syntax highlighting
#   - Used for: JSON project editor, JavaScript frame parser editor
#   - Based on Qt's QPlainTextEdit with custom syntax highlighter
#
# QSimpleUpdater (lib/QSimpleUpdater/):
#   - Auto-update framework for Qt applications
#   - Checks for updates from JSON appcast file
#   - Used for: Automatic update notifications
#   - Downloads update info from PROJECT_APPCAST URL
#   - The tree is the v3.0.0 tag, without its tests and tutorial, and is never edited in place:
#     a fix goes upstream and arrives with a new tag. The options below pin what its own
#     CMakeLists already chooses for a subproject: a static library and nothing else.
#
# mdflib (lib/mdflib/):
#   - MDF4/MF4 file format parser (ASAM Measurement Data Format)
#   - Supports: CAN, LIN, FlexRay, analog channels
#   - Used for: Replay automotive data logs (Pro feature)
#   - Requires: ZLIB (decompression), EXPAT (XML metadata parsing)
#
# Build order:
#   OpenSSL → (no dependencies)
#   KissFFT → (no dependencies)
#   QCodeEditor → Qt6::Widgets, Qt6::Gui
#   QSimpleUpdater → Qt6::Network
#   mdflib → ZLIB::ZLIB, expat::expat
#
#---------------------------------------------------------------------------------------------------

set(QSIMPLE_UPDATER_BUILD_SHARED   OFF CACHE BOOL "" FORCE)
set(QSIMPLE_UPDATER_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(QSIMPLE_UPDATER_BUILD_TUTORIAL OFF CACHE BOOL "" FORCE)
set(QSIMPLE_UPDATER_INSTALL        OFF CACHE BOOL "" FORCE)

add_subdirectory(luajit)
add_subdirectory(OpenSSL)
add_subdirectory(KissFFT)
add_subdirectory(QCodeEditor)
add_subdirectory(QSimpleUpdater)
add_subdirectory(mdflib)

#---------------------------------------------------------------------------------------------------
# OPC UA stack: mbedTLS + open62541 (Pro edition only, spec 0067)
#---------------------------------------------------------------------------------------------------
#
# mbedTLS is pinned to the 3.6 LTS line on purpose: open62541's crypto plugin guards its API use
# with MBEDTLS_VERSION_NUMBER checks that stop at 3.x, and mbedTLS 4.x is a breaking PSA-only
# release it does not handle. mbedTLS must be added BEFORE open62541, which links its targets.
#
# ENABLE_PROGRAMS/ENABLE_TESTING are off because neither is vendored (the tree carries only what
# the library itself compiles), and mbedTLS disables its own install/export rules automatically
# when it detects it is a subproject.
#
# SS_BUILD_TESTS builds the stack too, on a GPL configure as well: tst_opcua_marshal links the
# real open62541 to pin the one seam between its C vocabulary and Qt, and CI's unit tier is a GPL
# configure. Building the targets does NOT put them in the application -- target_link_open62541()
# stays a no-op outside BUILD_COMMERCIAL, so the GPL binary is unchanged.
#
# everest and p256m:
#   everest and p256m are separate targets under mbedtls/3rdparty, so the three library targets
#   alone left them on the app's warning set and their -Wundef reports (MBEDTLS_GCC_VERSION unset
#   outside GCC) were the only third-party noise left in a clean build.
#
if(SS_ENABLE_OPCUA AND (BUILD_COMMERCIAL OR SS_BUILD_TESTS))
  set(ENABLE_TESTING             OFF CACHE BOOL "" FORCE)
  set(ENABLE_PROGRAMS            OFF CACHE BOOL "" FORCE)
  set(MBEDTLS_FATAL_WARNINGS     OFF CACHE BOOL "" FORCE)
  set(GEN_FILES                  OFF CACHE BOOL "" FORCE)
  set(USE_STATIC_MBEDTLS_LIBRARY ON  CACHE BOOL "" FORCE)
  set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)

  add_subdirectory(mbedtls)
  add_subdirectory(open62541)

  foreach(_ss_mbed_target
          mbedtls mbedx509 mbedcrypto
          ${MBEDTLS_TARGET_PREFIX}everest ${MBEDTLS_TARGET_PREFIX}p256m)
    if(TARGET ${_ss_mbed_target})
      if(MSVC)
        target_compile_options(${_ss_mbed_target} PRIVATE /w)
      else()
        target_compile_options(${_ss_mbed_target} PRIVATE -w)
      endif()
    endif()
  endforeach()
endif()

#
# Defined unconditionally: app/CMakeLists.txt calls it in every configuration, and an undefined
# command is a hard configure error in the builds that have no OPC UA stack.
#
if(NOT COMMAND target_link_open62541)
  function(target_link_open62541 TARGET)
  endfunction()
endif()

#---------------------------------------------------------------------------------------------------
# Industrial PLC stacks: libplctag (EtherNet/IP), Pro edition only (spec 0073)
#---------------------------------------------------------------------------------------------------
#
# It is fetched at configure time by its own module rather than vendored, so the repository carries
# only the Serial-Studio-authored CMakeLists that assembles it. It is not built on a GPL configure:
# unlike open62541 it has no unit-tier consumer, so there is nothing to build for a suite that would
# never link it. The S7comm client needs no entry here at all: it is first-party Qt-Core code under
# app/src/IO/Drivers/S7, like the IEC 60870-5-104 stack beside it.
#
if(SS_ENABLE_EIP AND BUILD_COMMERCIAL)
  add_subdirectory(libplctag)
endif()

#
# Defined unconditionally, exactly like target_link_open62541(): app/CMakeLists.txt calls it in
# every configuration, and an undefined command is a hard configure error in the builds that carry
# no PLC stack.
#
if(NOT COMMAND target_link_libplctag)
  function(target_link_libplctag TARGET)
  endfunction()
endif()

#---------------------------------------------------------------------------------------------------
# libusb (Pro edition only)
#---------------------------------------------------------------------------------------------------
#
# libusb provides cross-platform access to USB devices via bulk/control transfers.
# It is only included in BUILD_COMMERCIAL builds — the GPL binary contains no USB code.
#
# Acquisition: FetchContent downloads libusb 1.0.30 from GitHub at configure time.
# libusb ships no CMakeLists.txt, so the libusb-cmake wrapper assembles the target. A version bump
# also updates the source archive and hash in ci.yml's release job and Acknowledgements.txt.
#
# Platform source sets:
#   Windows : windows_winusb.c + WinUSB / SetupAPI system libraries
#   macOS   : darwin_usb.c + IOKit / CoreFoundation frameworks
#   Linux   : linux_usbfs.c + linux_udev.c (libudev hotplug)
#
# It stays a SHARED library on every platform: libusb is LGPL-2.1 and the only binary that carries
# it is the proprietary Pro build, so users must be able to replace it. Keep the soname unversioned
# too: "libusb-1.0.so.0" is on the AppImage excludelist linuxdeploy honors, and a package built
# without the library fails to start on any host that has no system libusb.
#
# ss_exclude_from_pgo: the training runs open no USB device, so a profile would mark the whole
# library cold. -fno-sanitize=cfi: libusb calls back into the executable through function pointers,
# and CFI without cross-DSO support traps on a call target outside its own DSO.
#
# GIT_TAG is the commit of tag v1.0.30-0:
#   A tag is mutable; the commit it named when this pin was written is not.
#
#---------------------------------------------------------------------------------------------------

if(BUILD_COMMERCIAL)
  message(STATUS "Fetching libusb-cmake (libusb 1.0.30) from GitHub...")

  set(LIBUSB_BUILD_SHARED_LIBS        ON  CACHE BOOL "" FORCE)
  set(LIBUSB_BUILD_TESTING            OFF CACHE BOOL "" FORCE)
  set(LIBUSB_BUILD_EXAMPLES           OFF CACHE BOOL "" FORCE)
  set(LIBUSB_INSTALL_TARGETS          OFF CACHE BOOL "" FORCE)
  set(LIBUSB_EXPORT_INSTALL_TARGETS   OFF CACHE BOOL "" FORCE)

  FetchContent_Declare(
    libusb_cmake
    GIT_REPOSITORY https://github.com/libusb/libusb-cmake.git
    GIT_TAG        c8477c10ac2ac6b1718d4d498e102b9f18b776f5
    GIT_PROGRESS   FALSE
  )

  FetchContent_MakeAvailable(libusb_cmake)

  ss_exclude_from_pgo(usb-1.0)
  if(CMAKE_C_COMPILER_ID STREQUAL "Clang" AND UNIX AND NOT APPLE)
    target_compile_options(usb-1.0 PRIVATE -fno-sanitize=cfi)
    target_link_options(usb-1.0 PRIVATE -fno-sanitize=cfi)
  endif()

  message(STATUS "libusb-cmake configured")
endif()

#
# Defined unconditionally, exactly like target_link_open62541(): app/CMakeLists.txt calls it in
# every configuration. Links <TARGET> and carries the library along with it. Windows has no RPATH,
# so the DLL sits beside the executable. macdeployqt only searches Qt's own directory, so the dylib
# has to be inside the bundle before it runs. linuxdeploy finds the .so through ldd, which leaves
# the install rule for a plain cmake --install.
#
function(target_link_libusb TARGET)
  if(NOT BUILD_COMMERCIAL)
    return()
  endif()

  target_link_libraries(${TARGET} PUBLIC usb-1.0)

  if(WIN32)
    add_custom_command(TARGET ${TARGET} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:usb-1.0> $<TARGET_FILE_DIR:${TARGET}>
      VERBATIM)

    install(FILES $<TARGET_FILE:usb-1.0> DESTINATION ${CMAKE_INSTALL_BINDIR})
  elseif(APPLE)
    add_custom_command(TARGET ${TARGET} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
              $<TARGET_BUNDLE_CONTENT_DIR:${TARGET}>/Frameworks
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:usb-1.0> $<TARGET_BUNDLE_CONTENT_DIR:${TARGET}>/Frameworks
      VERBATIM)
  else()
    install(FILES $<TARGET_FILE:usb-1.0> DESTINATION ${CMAKE_INSTALL_LIBDIR})
  endif()
endfunction()

#---------------------------------------------------------------------------------------------------
# CSS Electronics CANsub plugin (Pro edition only, spec 0130)
#---------------------------------------------------------------------------------------------------
#
# qt-cansub is the Qt CAN bus plugin (key "CANsub") for the CSS Electronics CANsub interfaces;
# c-cpp-sdk-cansub is the C library it links statically. Both are vendored at upstream release
# 2026-11-09 (lib/VERSIONS.json).
#
# It is a SEPARATE module built by a SEPARATE configure, and both halves are load-bearing:
#   - The SDK embeds Mbed TLS 4.2.0, and the application links Mbed TLS 3.6.7 for OPC UA. The two
#     share 290 public function names, so the plugin can never be linked into the executable.
#   - The SDK's build defines targets named mbedtls / mbedx509 and force-writes MBEDTLS_CONFIG_FILE
#     into the cache. Inside this configure that collides with lib/mbedtls, and on a second
#     configure it would rebuild OPC UA's TLS with the CANsub minimal configuration.
#
# ExternalProject gives upstream's own CMakeLists its own cache and target namespace, so a version
# bump stays a tree swap. The cost is that the application's hardening, LTO and PGO flags do not
# reach the plugin.
#
# The plugin is skipped, with a status line and no error, when:
#   - CMake is older than 3.30 (upstream's floor; the repository's own stays 3.20)
#   - the generator is multi-config (upstream accepts only CMAKE_BUILD_TYPE Debug or Release, and
#     a Release plugin does not load into a Debug Qt on Windows)
#
# Defined unconditionally, like target_link_libusb(). It must be called from the directory that
# owns <TARGET>, after find_package(Qt6): the Qt prefix is read from Qt6_DIR. Where it goes:
#   Windows : <exe dir>/canbus for build-tree runs, plugins/canbus in the install tree
#   macOS   : Contents/PlugIns/canbus, placed before macdeployqt runs
#   Linux   : <exe dir>/canbus; scripts/ci/linux-create-appdir.sh copies it into the AppDir
# SS_HAVE_CANSUB_PLUGIN tells the self-test (app/src/SelfTest) that a load check is owed.
#
# Build directory name (csub):
#   Keep this name short. Mbed TLS nests about 150 characters below it, and link.exe fails with
#   LNK1181 on an object path over MAX_PATH (260) even though cl.exe could write the object.
#
# Warning flags:
#   Vendored code builds silent, like the rest of lib/. Upstream asks for -Wall, which clang-cl
#   reads as -Weverything. The _INIT form keeps the platform's own default flags (/EHsc).
#
# Run paths:
#   The host process has Qt loaded before it opens the plugin, so the module needs no path to the
#   build machine's Qt; an absolute one would ship in the package (the issue #392 class). On macOS
#   the one rpath it keeps is the bundle's own Frameworks directory.
#
# Licence notices on macOS:
#   A non-code file inside Contents/PlugIns breaks codesign, so the notices never sit beside the
#   module on macOS.
#
#---------------------------------------------------------------------------------------------------

option(SS_ENABLE_CANSUB "Build and bundle the CSS Electronics CANsub CAN bus plugin (Pro)" ON)

function(target_link_cansub_plugin TARGET)
  if(NOT BUILD_COMMERCIAL OR NOT SS_ENABLE_CANSUB)
    return()
  endif()

  if(CMAKE_VERSION VERSION_LESS 3.30)
    message(STATUS "CANsub plugin skipped: its build needs CMake 3.30+ (this is ${CMAKE_VERSION})")
    return()
  endif()

  get_property(_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
  if(_multi_config)
    message(STATUS "CANsub plugin skipped: multi-config generators are not supported")
    return()
  endif()

  if(NOT Qt6_DIR)
    message(STATUS "CANsub plugin skipped: Qt6_DIR is not set at the call site")
    return()
  endif()

  set(_lib_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  set(_src_dir "${_lib_dir}/qt-cansub")
  set(_sdk_dir "${_lib_dir}/c-cpp-sdk-cansub")

  set(_bin_dir "${CMAKE_BINARY_DIR}/csub")
  get_filename_component(_qt_prefix "${Qt6_DIR}/../../.." ABSOLUTE)

  set(_build_type Release)
  if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(_build_type Debug)
  endif()

  set(_plugin_name "${CMAKE_SHARED_MODULE_PREFIX}CANsub-Qt6${CMAKE_SHARED_MODULE_SUFFIX}")
  set(_plugin_file "${_bin_dir}/plugins/canbus/${_plugin_name}")

  set(_args
    -DUSE_QT6:BOOL=ON
    -DCMAKE_BUILD_TYPE:STRING=${_build_type}
    -DCMAKE_PREFIX_PATH:PATH=${_qt_prefix}
    -DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}
    -DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}
    -DFETCHCONTENT_SOURCE_DIR_CANSUB:PATH=${_sdk_dir}
    -DFETCHCONTENT_FULLY_DISCONNECTED:BOOL=ON
  )

  if(CMAKE_MAKE_PROGRAM)
    list(APPEND _args -DCMAKE_MAKE_PROGRAM:FILEPATH=${CMAKE_MAKE_PROGRAM})
  endif()

  if(MSVC)
    set(_quiet /w)
  else()
    set(_quiet -w)
  endif()
  list(APPEND _args
    -DCMAKE_C_FLAGS_INIT:STRING=${_quiet}
    -DCMAKE_CXX_FLAGS_INIT:STRING=${_quiet}
  )

  if(UNIX)
    list(APPEND _args -DCMAKE_SKIP_RPATH:BOOL=ON)
  endif()

  if(APPLE)
    string(REPLACE ";" "|" _osx_archs "${CMAKE_OSX_ARCHITECTURES}")
    list(APPEND _args
      "-DCMAKE_MODULE_LINKER_FLAGS:STRING=-Wl,-rpath,@loader_path/../../Frameworks"
    )
    if(_osx_archs)
      list(APPEND _args -DCMAKE_OSX_ARCHITECTURES:STRING=${_osx_archs})
    endif()
    if(CMAKE_OSX_DEPLOYMENT_TARGET)
      list(APPEND _args -DCMAKE_OSX_DEPLOYMENT_TARGET:STRING=${CMAKE_OSX_DEPLOYMENT_TARGET})
    endif()
    if(CMAKE_OSX_SYSROOT)
      list(APPEND _args -DCMAKE_OSX_SYSROOT:STRING=${CMAKE_OSX_SYSROOT})
    endif()
  endif()

  include(ExternalProject)
  ExternalProject_Add(ss_cansub_plugin
    SOURCE_DIR        "${_src_dir}"
    BINARY_DIR        "${_bin_dir}"
    PREFIX            "${_bin_dir}-prefix"
    LIST_SEPARATOR    "|"
    CMAKE_ARGS        ${_args}
    BUILD_BYPRODUCTS  "${_plugin_file}"
    INSTALL_COMMAND   ""
    EXCLUDE_FROM_ALL  TRUE
  )

  add_dependencies(${TARGET} ss_cansub_plugin)
  target_compile_definitions(${TARGET} PRIVATE SS_HAVE_CANSUB_PLUGIN)

  if(APPLE)
    set(_run_dir "$<TARGET_BUNDLE_CONTENT_DIR:${TARGET}>/PlugIns/canbus")
  else()
    set(_run_dir "$<TARGET_FILE_DIR:${TARGET}>/canbus")
  endif()

  add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_run_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_plugin_file}" "${_run_dir}"
    VERBATIM)

  include(GNUInstallDirs)
  set(_notices
    "${_src_dir}/THIRD_PARTY_NOTICES.md"
    "${_src_dir}/LICENSE"
  )
  if(WIN32)
    install(FILES "${_plugin_file}" DESTINATION plugins/canbus)
    install(FILES ${_notices} DESTINATION licenses/CANsub)
  elseif(APPLE)
    add_custom_command(TARGET ${TARGET} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
              "$<TARGET_BUNDLE_CONTENT_DIR:${TARGET}>/Resources/licenses/CANsub"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_notices}
              "$<TARGET_BUNDLE_CONTENT_DIR:${TARGET}>/Resources/licenses/CANsub"
      VERBATIM)
  else()
    install(FILES "${_plugin_file}" DESTINATION ${CMAKE_INSTALL_BINDIR}/canbus)
    install(FILES ${_notices} DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/CANsub)
  endif()

  message(STATUS "CANsub plugin configured (qt-cansub 2026-11-09, ${_build_type})")
endfunction()

#---------------------------------------------------------------------------------------------------
# hidapi (Pro edition only)
#---------------------------------------------------------------------------------------------------
#
# hidapi provides cross-platform HID device access using native OS APIs:
#   Windows : WinAPI (hid.dll)
#   macOS   : IOHIDManager (IOKit)
#   Linux   : hidraw kernel interface (no libusb; avoids symbol conflicts
#             with the usb-1.0 Raw USB driver already in the build)
#
# Acquisition: bundled local copy in lib/hidapi (hidapi 0.14.0), static build,
#              no tests/examples. cmake_minimum_required bumped to 3.10 to satisfy
#              modern CMake's compatibility requirement.
# CMake target exposed: hidapi::hidapi
#---------------------------------------------------------------------------------------------------

if(BUILD_COMMERCIAL)
  message(STATUS "Configuring hidapi 0.14.0 (bundled)...")

  set(HIDAPI_BUILD_HIDTEST   OFF CACHE BOOL "" FORCE)
  set(HIDAPI_WITH_TESTS      OFF CACHE BOOL "" FORCE)
  set(HIDAPI_INSTALL_TARGETS OFF CACHE BOOL "" FORCE)
  set(HIDAPI_PRINT_VERSION   OFF CACHE BOOL "" FORCE)
  set(HIDAPI_WITH_LIBUSB     OFF CACHE BOOL "" FORCE)
  set(HIDAPI_WITH_HIDRAW     ON  CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS      OFF CACHE BOOL "" FORCE)

  add_subdirectory(hidapi)
  if(APPLE)
    set(HIDAPI_CONCRETE_TARGET hidapi_darwin)
  elseif(WIN32)
    set(HIDAPI_CONCRETE_TARGET hidapi_winapi)
  else()
    set(HIDAPI_CONCRETE_TARGET hidapi_hidraw)
  endif()

  message(STATUS "hidapi 0.14.0 configured")
endif()

#---------------------------------------------------------------------------------------------------
# QJoysticks + SDL3 (Pro edition only, spec 0140)
#---------------------------------------------------------------------------------------------------
#
# QJoysticks reads joysticks and gamepads for the joystick control of output controls. The tree in
# lib/QJoysticks is the v2.0.1 tag, and its own CMakeLists fetches SDL3 at configure time and builds
# it STATIC with only what joystick input needs (no audio, video, GPU, render, camera, sensor,
# dialog or tray), so no SDL library ships beside the app and nothing is installed on the user's
# machine. The SDL tag is pinned by QJOYSTICKS_SDL_TAG inside that file.
#
# EXCLUDE_FROM_ALL keeps the library's own install() rules out of the app's package; the targets
# still build because SerialStudioUi links them.
#
# CMake target exposed: QJoysticks. The GPL binary contains neither it nor SDL.
#
# Bundled hidapi (macOS):
#   SDL carries its own copy of hidapi and renames its functions to PLATFORM_hid_*, except the
#   four macOS-only hid_darwin_* ones. Those collide at link time with lib/hidapi, which the HID
#   driver uses, so SDL's copies are renamed the same way with compile definitions on its target.
#
# SDL_HIDAPI_LIBUSB:
#   SDL's optional libusb controller drivers want a libusb dylib to load at run time; this build
#   links libusb statically, and SDL stops the configure when that is all it finds. The native
#   HID backends (IOKit, hidraw, Windows HID) stay on, and the result no longer depends on which
#   libusb the build machine has.
#
#---------------------------------------------------------------------------------------------------

if(BUILD_COMMERCIAL)
  message(STATUS "Configuring QJoysticks 2.0.1 (bundled) with a static SDL3...")

  set(QJOYSTICKS_BUILD_SHARED     OFF CACHE BOOL "" FORCE)
  set(QJOYSTICKS_SDL              ON  CACHE BOOL "" FORCE)
  set(QJOYSTICKS_FETCH_SDL        ON  CACHE BOOL "" FORCE)
  set(QJOYSTICKS_VIRTUAL_JOYSTICK OFF CACHE BOOL "" FORCE)
  set(QJOYSTICKS_BUILD_TESTS      OFF CACHE BOOL "" FORCE)
  set(QJOYSTICKS_BUILD_EXAMPLES   OFF CACHE BOOL "" FORCE)

  set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)

  add_subdirectory(QJoysticks EXCLUDE_FROM_ALL)

  if(APPLE AND TARGET SDL3-static)
    target_compile_definitions(SDL3-static PRIVATE
      hid_darwin_get_location_id=PLATFORM_hid_darwin_get_location_id
      hid_darwin_set_open_exclusive=PLATFORM_hid_darwin_set_open_exclusive
      hid_darwin_get_open_exclusive=PLATFORM_hid_darwin_get_open_exclusive
      hid_darwin_is_device_open_exclusive=PLATFORM_hid_darwin_is_device_open_exclusive
    )
  endif()

  message(STATUS "QJoysticks 2.0.1 configured")
endif()

#---------------------------------------------------------------------------------------------------
# Apply third-party library flags
#---------------------------------------------------------------------------------------------------
#
# Applies warning suppression and visibility flags to internal libraries:
#
# Why apply flags after add_subdirectory?
#   - Libraries define their own targets in their CMakeLists.txt
#   - We need to modify target properties after they exist
#   - This ensures our flags override any library defaults
#
# Applied flags (from LIB_FLAGS and LIB_LINK_FLAGS):
#   Static targets  — Compile: -w, -fvisibility=hidden / Link: -fvisibility=hidden
#   Shared targets  — Compile: -w only (-fvisibility=hidden is deliberately omitted;
#                     applying it to a shared library hides all exported symbols and
#                     causes undefined-symbol errors in the final executable)
#
# Target checks (if(TARGET ...)):
#   - Verifies target exists before modifying it
#   - Prevents errors if library subdirectory is missing
#   - Allows conditional library builds
#
# Libraries configured:
#   kissfft        - FFT library (static)
#   QCodeEditor    - Syntax highlighting editor (static, Qt-based)
#   QSimpleUpdater - Auto-update framework (static, Qt-based)
#   mdf            - MDF4 file parser (static, requires ZLIB, EXPAT)
#   usb-1.0        - Raw USB driver (shared, commercial builds only)
#   hidapi         - HID device driver (static, commercial builds only)
#
# Not applied to:
#   OpenSSL - Uses prebuilt binaries fetched at configure time (no compilation flags needed)
#   ZLIB    - Flags applied during FetchContent configuration
#   EXPAT   - Flags applied during FetchContent configuration
#
# Effect:
#   - Cleaner build output (no third-party warnings)
#   - Smaller binaries (hidden symbols on static targets)
#   - Faster linking (fewer exported symbols)
#
#---------------------------------------------------------------------------------------------------

function(configure_third_party_lib TARGET_NAME)
  if(NOT TARGET ${TARGET_NAME})
    return()
  endif()
  get_target_property(_lib_type ${TARGET_NAME} TYPE)
  if(NOT _lib_type STREQUAL "SHARED_LIBRARY")
    target_compile_options(${TARGET_NAME} PRIVATE ${LIB_FLAGS})
    if(NOT MSVC AND LIB_LINK_FLAGS)
      target_link_options(${TARGET_NAME} PRIVATE ${LIB_LINK_FLAGS})
    endif()
  else()
    set(_warn_flags ${LIB_FLAGS})
    list(FILTER _warn_flags EXCLUDE REGEX "fvisibility")
    target_compile_options(${TARGET_NAME} PRIVATE ${_warn_flags})
  endif()

  get_target_property(INC_DIRS ${TARGET_NAME} INTERFACE_INCLUDE_DIRECTORIES)
  if(INC_DIRS)
    set_property(TARGET ${TARGET_NAME} PROPERTY INTERFACE_INCLUDE_DIRECTORIES)
    target_include_directories(${TARGET_NAME} SYSTEM PUBLIC ${INC_DIRS})
  endif()
endfunction()

configure_third_party_lib(luajit)
# LuaJIT's stage-1 host tools are separate executable targets, so they inherit the app's
# -Wundef / CRT-deprecation warnings unless suppressed like the library itself.
configure_third_party_lib(luajit-minilua)
configure_third_party_lib(luajit-buildvm)
configure_third_party_lib(kissfft)
configure_third_party_lib(QCodeEditor)
configure_third_party_lib(QSimpleUpdater)
configure_third_party_lib(mdf)

if(BUILD_COMMERCIAL)
  configure_third_party_lib(usb-1.0)
  configure_third_party_lib(${HIDAPI_CONCRETE_TARGET})
  configure_third_party_lib(QJoysticks)
endif()

#---------------------------------------------------------------------------------------------------
# Restore global link flags
#---------------------------------------------------------------------------------------------------
#
# Restore the hardening link flags saved at the top of this file so they
# apply to the main application executable in app/.
#
#---------------------------------------------------------------------------------------------------

set(CMAKE_EXE_LINKER_FLAGS "${_SAVED_CMAKE_EXE_LINKER_FLAGS}")
set(CMAKE_SHARED_LINKER_FLAGS "${_SAVED_CMAKE_SHARED_LINKER_FLAGS}")
set(CMAKE_MODULE_LINKER_FLAGS "${_SAVED_CMAKE_MODULE_LINKER_FLAGS}")
set(CMAKE_STATIC_LINKER_FLAGS "${_SAVED_CMAKE_STATIC_LINKER_FLAGS}")
