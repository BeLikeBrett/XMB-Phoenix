# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Native Wayland surface backend (wlr-layer-shell). Linux only, and only if the
# client library, the scanner and wayland-protocols are all present. Everything
# else about dreamrender still builds when they are not.
set(DREAMRENDER_HAVE_WAYLAND OFF)
if(UNIX AND NOT APPLE)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(PC_WAYLAND_CLIENT QUIET wayland-client)
    pkg_get_variable(WAYLAND_SCANNER_FROM_PC wayland-scanner wayland_scanner)
    pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
    find_program(WAYLAND_SCANNER_EXECUTABLE
      NAMES ${WAYLAND_SCANNER_FROM_PC} wayland-scanner)
    if(PC_WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER_EXECUTABLE AND WAYLAND_PROTOCOLS_DIR)
      set(DREAMRENDER_HAVE_WAYLAND ON)
    endif()
  endif()
  if(NOT DREAMRENDER_HAVE_WAYLAND)
    message(STATUS "dreamrender: wayland-client/wayland-scanner/wayland-protocols not all found — native Wayland backend disabled")
  endif()
endif()

set(SOURCES
  implementations.cpp
  phase.cpp
  resource_loader.cpp
  shaders.cpp
)
set(MODULE_SOURCES
  dreamrender.cppm

  debug.cppm
  gui_renderer.cppm
  input.cppm
  model.cppm
  phase.cppm
  resource_loader.cppm
  shaders.cppm
  texture.cppm
  utils.cppm
  surface_provider.cppm
  window.cppm

  components/font_renderer.cppm
  components/image_renderer.cppm
  components/simple_renderer.cppm
)

if(DREAMRENDER_HAVE_WAYLAND)
  # wayland-scanner turns each protocol XML into a client header and a C
  # "private-code" translation unit holding the wl_interface definitions.
  # xdg-shell is needed because zwlr_layer_surface_v1::get_popup references
  # xdg_popup, so its interface symbols have to exist at link time.
  set(WAYLAND_PROTOCOL_DIR ${CMAKE_CURRENT_BINARY_DIR}/wayland-protocols)
  file(MAKE_DIRECTORY ${WAYLAND_PROTOCOL_DIR})

  set(WAYLAND_PROTOCOL_XMLS
    ${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/protocols/wlr-layer-shell-unstable-v1.xml
  )
  set(WAYLAND_PROTOCOL_SOURCES)
  foreach(xml ${WAYLAND_PROTOCOL_XMLS})
    get_filename_component(basename ${xml} NAME_WE)
    set(header ${WAYLAND_PROTOCOL_DIR}/${basename}-client-protocol.h)
    set(source ${WAYLAND_PROTOCOL_DIR}/${basename}-protocol.c)
    add_custom_command(OUTPUT ${header}
      COMMAND ${WAYLAND_SCANNER_EXECUTABLE} client-header ${xml} ${header}
      DEPENDS ${xml} VERBATIM)
    add_custom_command(OUTPUT ${source}
      COMMAND ${WAYLAND_SCANNER_EXECUTABLE} private-code ${xml} ${source}
      DEPENDS ${xml} VERBATIM)
    list(APPEND WAYLAND_PROTOCOL_SOURCES ${header} ${source})
  endforeach()

  add_library(dreamrender_wayland_protocols STATIC ${WAYLAND_PROTOCOL_SOURCES})
  set_target_properties(dreamrender_wayland_protocols PROPERTIES
    POSITION_INDEPENDENT_CODE ON)
  target_include_directories(dreamrender_wayland_protocols
    PUBLIC ${WAYLAND_PROTOCOL_DIR} ${PC_WAYLAND_CLIENT_INCLUDE_DIRS})
  target_link_libraries(dreamrender_wayland_protocols
    PUBLIC ${PC_WAYLAND_CLIENT_LINK_LIBRARIES})

  list(APPEND SOURCES wayland_surface_provider.cpp)
  list(APPEND MODULE_SOURCES wayland_surface_provider.cppm)
endif()

add_library(dreamrender ${SOURCES})
target_sources(dreamrender PUBLIC
  FILE_SET CXX_MODULES
  BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
  FILES ${MODULE_SOURCES}
)
target_link_libraries(dreamrender PUBLIC
  ${PROJECT_NAME}_glmModule
  ${PROJECT_NAME}_sdl2Module
  ${PROJECT_NAME}_spdlogModule
  ${PROJECT_NAME}_VulkanHppModule
  ${PROJECT_NAME}_vmaModule
)
target_link_libraries(dreamrender PUBLIC Freetype::Freetype)

if(DREAMRENDER_HAVE_WAYLAND)
  target_link_libraries(dreamrender PUBLIC dreamrender_wayland_protocols)
  # PUBLIC so consumers can guard their own layer-shell wiring on it.
  target_compile_definitions(dreamrender PUBLIC DREAMRENDER_HAVE_WAYLAND=1)
  message(STATUS "dreamrender: native Wayland (wlr-layer-shell) backend enabled")
endif()

add_dependencies(dreamrender ${PROJECT_NAME}_shaders)
target_compile_options(dreamrender PRIVATE --embed-dir=${CMAKE_CURRENT_BINARY_DIR}/../)

add_library(dreams::dreamrender ALIAS dreamrender)

# Optional HarfBuzz shaping support (robust across CONFIG and pkg-config installs)
set(DREAMRENDER_USE_HB OFF)

# Try CMake config package first
find_package(HarfBuzz CONFIG QUIET)
if(HarfBuzz_FOUND)
  if(TARGET HarfBuzz::harfbuzz)
    target_link_libraries(dreamrender PUBLIC HarfBuzz::harfbuzz)
    set(DREAMRENDER_USE_HB ON)
  elseif(TARGET harfbuzz::harfbuzz)
    target_link_libraries(dreamrender PUBLIC harfbuzz::harfbuzz)
    set(DREAMRENDER_USE_HB ON)
  elseif(DEFINED HarfBuzz_LIBRARIES)
    target_link_libraries(dreamrender PUBLIC ${HarfBuzz_LIBRARIES})
    if(DEFINED HarfBuzz_INCLUDE_DIRS)
      target_include_directories(dreamrender PUBLIC ${HarfBuzz_INCLUDE_DIRS})
    endif()
    set(DREAMRENDER_USE_HB ON)
  endif()
endif()

# Fallback to pkg-config if no CMake config with targets
if(NOT DREAMRENDER_USE_HB)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(PC_HB QUIET harfbuzz)
    if(PC_HB_FOUND)
      target_include_directories(dreamrender PUBLIC ${PC_HB_INCLUDE_DIRS})
      target_link_libraries(dreamrender PUBLIC ${PC_HB_LINK_LIBRARIES} ${PC_HB_LIBRARIES})
      set(DREAMRENDER_USE_HB ON)
    endif()
  endif()
endif()

if(DREAMRENDER_USE_HB)
  target_compile_definitions(dreamrender PUBLIC DREAMRENDER_USE_HARFBUZZ=1)
  message(STATUS "dreamrender: HarfBuzz found — shaping enabled")
else()
  message(STATUS "dreamrender: HarfBuzz not found — shaping disabled")
endif()
