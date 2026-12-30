cmake_minimum_required(VERSION 3.25)
project(sashbar VERSION 0.2.0 LANGUAGES CXX RC)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Build with 64-bit MSVC on Windows. See docs/DEVELOPMENT.md.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;/permissive-;/utf-8;/guard:cf>")
add_link_options(/guard:cf "$<$<CONFIG:Release>:/Brepro>")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)

add_library(core STATIC
  src/core/config.cpp
  src/core/extras.cpp
  src/core/loaded_module.cpp
  src/core/monitors.cpp
  src/core/mouse_shortcuts.cpp
  src/core/module_identity.cpp
  src/core/scroll_math.cpp
  src/core/shared_state.cpp
  src/core/startup_task.cpp
  src/core/taskbar_layout.cpp
  src/core/taskbar_rules.cpp
  src/core/window_colour.cpp
  src/core/windows_settings.cpp)
target_include_directories(core PUBLIC src)
option(SASHBAR_CANDIDATE_BUILDS "Also run on taskbar builds that are not yet tested. For virtual machines only." OFF)
if(SASHBAR_CANDIDATE_BUILDS)
  target_compile_definitions(core PUBLIC SASHBAR_CANDIDATE_BUILDS)
endif()
target_link_libraries(core PUBLIC user32 advapi32 shell32 windowsapp)

add_library(hook SHARED src/hook/hook.cpp src/hook/autohide.cpp src/hook/blur.cpp src/hook/combining.cpp src/hook/edges.cpp src/hook/registry.cpp src/hook/explorer_objects.cpp src/hook/extras.cpp src/hook/thickness.cpp src/hook/widths.cpp src/hook/hook.def)
target_link_libraries(hook PRIVATE core comctl32 dxguid)

add_executable(app src/app/main.cpp src/app/look_watch.cpp
  src/app/mouse_input.cpp src/app/reservations.cpp
  src/app/restart_explorer.cpp src/app/scroll_view.cpp src/app/settings_window.cpp src/app/startup.cpp src/app/theme.cpp src/app/window_match.cpp src/app/app.manifest src/app/app.rc)
target_link_libraries(app PRIVATE core secur32 comctl32 dwmapi oleacc oleaut32 rstrtmgr uxtheme comdlg32)
add_dependencies(app hook)
set_target_properties(app PROPERTIES OUTPUT_NAME sashbar)
set_target_properties(hook PROPERTIES OUTPUT_NAME sashbar-hook)

function(add_version_resource target file_name file_type description)
  configure_file(src/version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/version/${target}_version.rc" @ONLY)
  target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/version/${target}_version.rc")
endfunction()
add_version_resource(app sashbar.exe VFT_APP "Sashbar")
add_version_resource(hook sashbar-hook.dll VFT_DLL "Sashbar taskbar component")

enable_testing()
add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE core)
add_test(NAME core COMMAND core_tests)
add_executable(sync_tests tests/sync_tests.cpp)
target_link_libraries(sync_tests PRIVATE core)
add_test(NAME sync COMMAND sync_tests)
