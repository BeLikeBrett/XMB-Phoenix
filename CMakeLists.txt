# XMB Phoenix
# GPL-3.0-or-later, see LICENSE. Grew out of OpenXMB by Syndromatic Ltd; see CREDITS.md.
#
#   cmake --preset default && cmake --build --preset default

cmake_minimum_required(VERSION 3.28)
project(xmb-phoenix VERSION 0.2.0 LANGUAGES C CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "XMB Phoenix is a Linux shell and does not build for ${CMAKE_SYSTEM_NAME}.")
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "XMB Phoenix needs Clang (C++23 modules and #embed). Use one of the presets.")
endif()

option(ENABLE_VIDEO_PLAYER "Play films and music with libmpv" ON)
option(ENABLE_BROWSER "Build the browser (needs CEF)" ON)
option(PHOENIX_NATIVE "Tune for this machine's processor" OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_compile_options(-Wno-nullability-completeness)

include(CheckIPOSupported)
check_ipo_supported(RESULT IPO_SUPPORTED OUTPUT _ipo_output LANGUAGES CXX)
if(IPO_SUPPORTED)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO ON)
endif()

include(GNUInstallDirs)

# ---------------------------------------------------------------- libraries --

find_package(PkgConfig REQUIRED)
find_package(glm REQUIRED)
find_package(Freetype REQUIRED)
find_package(Gettext QUIET)
find_package(Intl REQUIRED)
find_package(fmt REQUIRED)
find_package(SDL2 REQUIRED)
find_package(SDL2_image REQUIRED)
find_package(SDL2_mixer REQUIRED)
pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-res xcb-xtest)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavformat libavutil libswscale libswresample)
if(ENABLE_VIDEO_PLAYER)
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
endif()

# Aurore, the renderer. It lives in this repository and is developed with it.
set(DREAMS_BUILD_WITH_POSIX_THREADS ON CACHE BOOL "" FORCE)
add_subdirectory(engine)

include(FetchContent)
FetchContent_Declare(i18n++
  GIT_REPOSITORY https://github.com/JnCrMx/i18n-cpp.git
  GIT_TAG        998ba2e80e3a8967f916df68d8543659dd1c453f
)
FetchContent_Declare(argparse
  GIT_REPOSITORY https://github.com/p-ranav/argparse.git
  GIT_TAG        v3.1
)
FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG        v3.12.0
)
# Only i18n++'s library is wanted, not its Clang plugin, merge tool or tests.
set(BUILD_PLUGIN OFF CACHE BOOL "" FORCE)
set(BUILD_MERGE OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(i18n++ argparse nlohmann_json)

add_library(i18nModule STATIC)
target_sources(i18nModule PUBLIC FILE_SET CXX_MODULES FILES third_party/i18n.cppm)
target_link_libraries(i18nModule PUBLIC i18n::i18n-lib)
target_compile_options(i18nModule PRIVATE -pthread)

add_library(argparseModule STATIC)
target_sources(argparseModule PUBLIC FILE_SET CXX_MODULES
  BASE_DIRS ${argparse_SOURCE_DIR}/module
  FILES ${argparse_SOURCE_DIR}/module/argparse.cppm)
target_link_libraries(argparseModule PUBLIC argparse::argparse)
target_compile_options(argparseModule PRIVATE -pthread)

# --------------------------------------------------------------- the shell --

file(GLOB_RECURSE PHOENIX_SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE PHOENIX_MODULES CONFIGURE_DEPENDS src/*.cppm)
list(FILTER PHOENIX_SOURCES EXCLUDE REGEX "/src/browser/")
if(NOT ENABLE_VIDEO_PLAYER)
  list(FILTER PHOENIX_MODULES EXCLUDE REGEX "/(media_player|playback)\\.cppm$")
  list(FILTER PHOENIX_SOURCES EXCLUDE REGEX "/playback\\.cpp$")
endif()

add_executable(phoenix ${PHOENIX_SOURCES})
target_sources(phoenix PUBLIC FILE_SET CXX_MODULES BASE_DIRS src FILES ${PHOENIX_MODULES})
# The launcher takes the plain name and starts this.
set_target_properties(phoenix PROPERTIES OUTPUT_NAME "xmb-phoenix.bin")

target_compile_definitions(phoenix PRIVATE
  PHOENIX_ENABLE_VIDEO_PLAYER=$<BOOL:${ENABLE_VIDEO_PLAYER}>
  $<$<CONFIG:Release>:SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_INFO>
)
target_compile_options(phoenix PRIVATE
  -pthread
  --embed-dir=${CMAKE_CURRENT_BINARY_DIR}
  $<$<BOOL:${PHOENIX_NATIVE}>:-march=native>
)
target_link_libraries(phoenix PRIVATE
  dreams::dreamrender dreams::sdl2Module dreams::glmModule dreams::VulkanHppModule
  dreams::vmaModule dreams::spdlogModule
  Freetype::Freetype fmt::fmt nlohmann_json::nlohmann_json
  i18nModule argparseModule i18n::i18n-lib
  PkgConfig::CURL PkgConfig::FFMPEG PkgConfig::XCB
  ${CMAKE_DL_LIBS}
)
if(TARGET Intl::Intl)
  target_link_libraries(phoenix PRIVATE Intl::Intl)
endif()
if(ENABLE_VIDEO_PLAYER)
  target_link_libraries(phoenix PRIVATE PkgConfig::MPV)
endif()

file(GLOB PHOENIX_SHADERS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
  shaders/*.vert shaders/*.frag shaders/*.comp)
foreach(shader ${PHOENIX_SHADERS})
  dreams_add_shader(phoenix ${shader})
endforeach()

if(ENABLE_BROWSER)
  add_subdirectory(src/browser)
endif()

install(TARGETS phoenix RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(PROGRAMS scripts/xmb-phoenix DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(PROGRAMS scripts/inside/gamescope DESTINATION "${CMAKE_INSTALL_DATADIR}/xmb-phoenix/inside")

# ------------------------------------------------------------------ assets --

# Copied beside the build so it runs without being installed, and installed from
# there, so both hold exactly the same files.
set(PHOENIX_SHARE "${CMAKE_CURRENT_BINARY_DIR}/share/xmb-phoenix")
function(phoenix_assets source destination)
  file(GLOB_RECURSE files CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
    "${CMAKE_CURRENT_SOURCE_DIR}/${source}/*")
  foreach(file IN LISTS files)
    configure_file("${source}/${file}" "${PHOENIX_SHARE}/${destination}${file}" COPYONLY)
  endforeach()
endfunction()

phoenix_assets(assets/ps3 "")
phoenix_assets(assets/fonts "")
phoenix_assets(assets/osk "osk/")
configure_file(assets/layout.json "${PHOENIX_SHARE}/layout.json" COPYONLY)
# Background music is not part of the repository: put a file here to have it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/background.flac")
  configure_file(assets/audio/background.flac "${PHOENIX_SHARE}/sounds/background.flac" COPYONLY)
endif()
install(DIRECTORY "${PHOENIX_SHARE}/" DESTINATION "${CMAKE_INSTALL_DATADIR}/xmb-phoenix")

# ------------------------------------------------------------ translations --

if(GETTEXT_FOUND)
  file(STRINGS po/LINGUAS LINGUAS)
  foreach(language ${LINGUAS})
    set(mo "${CMAKE_CURRENT_BINARY_DIR}/locales/${language}/LC_MESSAGES/xmb-phoenix.mo")
    add_custom_command(OUTPUT "${mo}"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/locales/${language}/LC_MESSAGES"
      COMMAND ${GETTEXT_MSGFMT_EXECUTABLE} -o "${mo}" "${CMAKE_CURRENT_SOURCE_DIR}/po/${language}.po"
      DEPENDS po/${language}.po VERBATIM)
    list(APPEND catalogues "${mo}")
    install(FILES "${mo}" DESTINATION "${CMAKE_INSTALL_LOCALEDIR}/${language}/LC_MESSAGES")
  endforeach()
  add_custom_target(translations ALL DEPENDS ${catalogues})
endif()
