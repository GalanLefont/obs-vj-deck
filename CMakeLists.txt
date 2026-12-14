cmake_minimum_required(VERSION 3.22)

project(obs-vj-deck VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(PACKAGE_SOURCE_SWITCHER "Build and package the modified source-switcher plugin alongside obs-vj-deck" ON)
set(SOURCE_SWITCHER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/obs-source-switcher"
    CACHE PATH "Path to the modified obs-source-switcher source directory")
option(OBS_USER_PLUGIN_LAYOUT "Install using OBS 28+ per-plugin bundle layout (<plugin>/bin/64bit & <plugin>/data)" ON)
option(BUILD_TESTING "Build unit tests for obs-vj-deck core utilities" ON)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(OBS_ARCH_DIR "64bit")
else()
  set(OBS_ARCH_DIR "32bit")
endif()

# ---------------------------------------------------------------------------
# Pure C++ core utilities (tested standalone without requiring an OBS runtime)
# ---------------------------------------------------------------------------
add_library(obs-vj-deck-core STATIC
  src/deck-utils.hpp
  src/deck-utils.cpp
)
target_include_directories(obs-vj-deck-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(MSVC)
  target_compile_options(obs-vj-deck-core PRIVATE /W4 /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(obs-vj-deck-core PRIVATE -Wall -Wextra -fPIC)
endif()

# ---------------------------------------------------------------------------
# OBS Studio & Qt6 dependencies
# ---------------------------------------------------------------------------
# Optional direct SDK override (used by Windows CI linking directly against
# official OBS Studio Portable DLL import libs + headers).
set(OBS_SDK_INCLUDE_DIRS "" CACHE STRING "Optional explicit include directories for libobs and obs-frontend-api")
set(OBS_LIBRARY "" CACHE FILEPATH "Optional explicit path to libobs import library (obs.lib)")
set(OBS_FRONTEND_API_LIBRARY "" CACHE FILEPATH "Optional explicit path to obs-frontend-api import library")

if(OBS_SDK_INCLUDE_DIRS AND OBS_LIBRARY AND OBS_FRONTEND_API_LIBRARY)
  add_library(OBS::libobs INTERFACE IMPORTED)
  set_target_properties(OBS::libobs PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${OBS_SDK_INCLUDE_DIRS}"
    INTERFACE_LINK_LIBRARIES "${OBS_LIBRARY}"
    INTERFACE_COMPILE_DEFINITIONS "HAVE_OBSCONFIG_H"
  )
  add_library(OBS::obs-frontend-api INTERFACE IMPORTED)
  set_target_properties(OBS::obs-frontend-api PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${OBS_SDK_INCLUDE_DIRS}"
    INTERFACE_LINK_LIBRARIES "${OBS_FRONTEND_API_LIBRARY};OBS::libobs"
  )
  message(STATUS "Using explicit OBS SDK: ${OBS_LIBRARY} & ${OBS_FRONTEND_API_LIBRARY}")
endif()

# On Linux distros like Arch, libobsConfig.cmake hard-requires SIMDe even for
# plugins that don't use SIMD headers. Prefer pkg-config on UNIX when present,
# and always use standard CMake find_package(libobs) on Windows/macOS/SDK builds.
if(NOT TARGET OBS::libobs AND UNIX AND NOT APPLE)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(PC_LIBOBS QUIET libobs)
    pkg_check_modules(PC_OBS_FRONTEND QUIET obs-frontend-api)
  endif()

  if(PC_LIBOBS_FOUND AND PC_OBS_FRONTEND_FOUND)
    find_path(LIBOBS_INCLUDE_DIR
      NAMES obs-module.h
      HINTS "${PC_LIBOBS_INCLUDEDIR}/obs" "${PC_LIBOBS_INCLUDEDIR}"
    )
    find_library(LIBOBS_LIBRARY NAMES obs HINTS ${PC_LIBOBS_LIBRARY_DIRS})
    find_library(OBS_FRONTEND_LIBRARY NAMES obs-frontend-api HINTS ${PC_OBS_FRONTEND_LIBRARY_DIRS})

    if(LIBOBS_INCLUDE_DIR AND LIBOBS_LIBRARY AND OBS_FRONTEND_LIBRARY)
      set(_obs_inc_dirs "${LIBOBS_INCLUDE_DIR}")
      find_path(_SYS_SIMDE_INCLUDE_DIR NAMES simde/x86/sse2.h QUIET)
      if(_SYS_SIMDE_INCLUDE_DIR)
        list(APPEND _obs_inc_dirs "${_SYS_SIMDE_INCLUDE_DIR}")
      elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|i[3-6]86)$")
        list(APPEND _obs_inc_dirs "${CMAKE_CURRENT_SOURCE_DIR}/cmake/simde-fallback")
      endif()

      add_library(OBS::libobs INTERFACE IMPORTED)
      set_target_properties(OBS::libobs PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${_obs_inc_dirs}"
        INTERFACE_LINK_LIBRARIES "${LIBOBS_LIBRARY}"
        INTERFACE_COMPILE_DEFINITIONS "HAVE_OBSCONFIG_H"
      )
      add_library(OBS::obs-frontend-api INTERFACE IMPORTED)
      set_target_properties(OBS::obs-frontend-api PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${_obs_inc_dirs}"
        INTERFACE_LINK_LIBRARIES "${OBS_FRONTEND_LIBRARY};OBS::libobs"
      )
      message(STATUS "Found OBS Studio via pkg-config (${PC_LIBOBS_VERSION}): ${LIBOBS_INCLUDE_DIR}")
    endif()
  endif()
endif()

if(NOT TARGET OBS::libobs)
  find_package(libobs REQUIRED)
endif()
if(NOT TARGET OBS::obs-frontend-api)
  find_package(obs-frontend-api REQUIRED)
endif()

find_package(Qt6 COMPONENTS Core Gui Widgets REQUIRED)

# ---------------------------------------------------------------------------
# obs-vj-deck OBS Plugin Target
# ---------------------------------------------------------------------------
add_library(obs-vj-deck MODULE
  src/plugin-main.cpp
  src/switcher-bridge.hpp
  src/switcher-bridge.cpp
  src/thumbnail-cache.hpp
  src/thumbnail-cache.cpp
  src/deck-style.hpp
  src/clip-cell-widget.hpp
  src/clip-cell-widget.cpp
  src/layer-row-widget.hpp
  src/layer-row-widget.cpp
  src/vj-deck-widget.hpp
  src/vj-deck-widget.cpp
)

set_target_properties(obs-vj-deck PROPERTIES
  PREFIX ""
  OUTPUT_NAME "obs-vj-deck"
  AUTOMOC ON
  AUTOUIC ON
  AUTORCC ON
)

target_link_libraries(obs-vj-deck PRIVATE
  obs-vj-deck-core
  OBS::libobs
  OBS::obs-frontend-api
  Qt6::Core
  Qt6::Gui
  Qt6::Widgets
)

if(MSVC)
  target_compile_options(obs-vj-deck PRIVATE
    /W4
    /utf-8
    /DNOMINMAX
    /DUNICODE
    /D_UNICODE
    /D_CRT_SECURE_NO_WARNINGS
    /wd4201
  )
else()
  target_compile_options(obs-vj-deck PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# Helper to install an OBS plugin in either OBS 28+ user bundle layout or
# classic OBS root-merge layout (works identically on Windows & Linux)
# ---------------------------------------------------------------------------
function(install_obs_plugin_bundle target_name data_dir)
  if(OBS_USER_PLUGIN_LAYOUT)
    set(_bin_dest "${target_name}/bin/${OBS_ARCH_DIR}")
    set(_data_dest "${target_name}/data")
  else()
    set(_bin_dest "obs-plugins/${OBS_ARCH_DIR}")
    set(_data_dest "data/obs-plugins/${target_name}")
  endif()

  install(TARGETS ${target_name}
    RUNTIME DESTINATION "${_bin_dest}"
    LIBRARY DESTINATION "${_bin_dest}"
  )

  if(WIN32)
    install(FILES $<TARGET_PDB_FILE:${target_name}>
      DESTINATION "${_bin_dest}"
      CONFIGURATIONS Debug RelWithDebInfo
      OPTIONAL
    )
  endif()

  if(EXISTS "${data_dir}")
    install(DIRECTORY "${data_dir}/"
      DESTINATION "${_data_dest}"
    )
  endif()
endfunction()

install_obs_plugin_bundle(obs-vj-deck "${CMAKE_CURRENT_SOURCE_DIR}/data")

# ---------------------------------------------------------------------------
# Optional: Build & Package Modified source-switcher Alongside obs-vj-deck
# ---------------------------------------------------------------------------
if(PACKAGE_SOURCE_SWITCHER)
  if(NOT EXISTS "${SOURCE_SWITCHER_DIR}/source-switcher.c")
    message(FATAL_ERROR
      "PACKAGE_SOURCE_SWITCHER is ON, but source-switcher.c was not found at: ${SOURCE_SWITCHER_DIR}")
  endif()

  set(SS_VERSION_MAJOR 0)
  set(SS_VERSION_MINOR 4)
  set(SS_VERSION_PATCH 4)
  set(SS_VERSION_STRING "${SS_VERSION_MAJOR}.${SS_VERSION_MINOR}.${SS_VERSION_PATCH}-vj")

  set(_saved_project_version "${PROJECT_VERSION}")
  set(_saved_project_version_major "${PROJECT_VERSION_MAJOR}")
  set(_saved_project_version_minor "${PROJECT_VERSION_MINOR}")
  set(_saved_project_version_patch "${PROJECT_VERSION_PATCH}")

  set(PROJECT_VERSION "${SS_VERSION_STRING}")
  set(PROJECT_VERSION_MAJOR ${SS_VERSION_MAJOR})
  set(PROJECT_VERSION_MINOR ${SS_VERSION_MINOR})
  set(PROJECT_VERSION_PATCH ${SS_VERSION_PATCH})

  set(SS_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/source-switcher")
  file(MAKE_DIRECTORY "${SS_GEN_DIR}")
  configure_file(
    "${SOURCE_SWITCHER_DIR}/version.h.in"
    "${SS_GEN_DIR}/version.h"
  )

  set(PROJECT_VERSION "${_saved_project_version}")
  set(PROJECT_VERSION_MAJOR "${_saved_project_version_major}")
  set(PROJECT_VERSION_MINOR "${_saved_project_version_minor}")
  set(PROJECT_VERSION_PATCH "${_saved_project_version_patch}")

  add_library(source-switcher MODULE
    "${SOURCE_SWITCHER_DIR}/source-switcher.c"
    "${SOURCE_SWITCHER_DIR}/source-switcher.h"
  )

  set_target_properties(source-switcher PROPERTIES
    PREFIX ""
    OUTPUT_NAME "source-switcher"
  )

  target_include_directories(source-switcher PRIVATE
    "${SS_GEN_DIR}"
    "${SOURCE_SWITCHER_DIR}"
  )

  target_link_libraries(source-switcher PRIVATE
    OBS::libobs
    OBS::obs-frontend-api
  )

  if(MSVC)
    target_compile_options(source-switcher PRIVATE
      /W3
      /utf-8
      /DUNICODE
      /D_UNICODE
      /D_CRT_SECURE_NO_WARNINGS
      /D_CRT_NONSTDC_NO_WARNINGS
      /wd4201
    )
  else()
    target_compile_options(source-switcher PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
  endif()

  install_obs_plugin_bundle(source-switcher "${SOURCE_SWITCHER_DIR}/data")
endif()

# ---------------------------------------------------------------------------
# Standalone Unit Tests
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  enable_testing()
  add_executable(obs-vj-deck-tests tests/deck-utils-test.cpp)
  target_link_libraries(obs-vj-deck-tests PRIVATE obs-vj-deck-core)
  if(MSVC)
    target_compile_options(obs-vj-deck-tests PRIVATE /W4 /utf-8 /DNOMINMAX)
  else()
    target_compile_options(obs-vj-deck-tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME obs-vj-deck-core-tests COMMAND obs-vj-deck-tests)
endif()

# ---------------------------------------------------------------------------
# Portable Archive Packaging (CPack: ZIP on Windows & Linux)
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "obs-vj-deck-bundle")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
if(WIN32)
  set(CPACK_GENERATOR "ZIP")
  set(CPACK_PACKAGE_FILE_NAME "obs-vj-deck-${PROJECT_VERSION}-windows-${OBS_ARCH_DIR}")
else()
  set(CPACK_GENERATOR "ZIP;TGZ")
  set(CPACK_PACKAGE_FILE_NAME "obs-vj-deck-${PROJECT_VERSION}-linux-${OBS_ARCH_DIR}")
endif()
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)
