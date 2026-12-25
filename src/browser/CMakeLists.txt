# The browser's own process. Needs the Chromium Embedded Framework ("cef" on
# Arch). The shell itself never links it: without this program the shell opens
# the desktop's default browser instead.
find_package(CEF QUIET)
if(NOT CEF_FOUND)
  message(STATUS "CEF not found: no built-in browser")
  return()
endif()
target_compile_options(libcef_dll_wrapper PRIVATE -w)
add_executable(openxmb-browser helper.cpp)
target_link_libraries(openxmb-browser PRIVATE ${CEF_LIBRARIES} nlohmann_json::nlohmann_json)
target_compile_features(openxmb-browser PRIVATE cxx_std_23)
set_target_properties(openxmb-browser libcef_dll_wrapper PROPERTIES CXX_SCAN_FOR_MODULES OFF)
set_target_properties(openxmb-browser PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  BUILD_RPATH /usr/lib/cef INSTALL_RPATH /usr/lib/cef)
install(TARGETS openxmb-browser RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
