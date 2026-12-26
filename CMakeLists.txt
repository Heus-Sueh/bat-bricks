cmake_minimum_required(VERSION 3.22)
project(bat_bricks LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BAT_BRICKS_ENABLE_SDL3 "Link host SDL3 when available for target architecture" ON)
option(BAT_BRICKS_ENABLE_FFMPEG "Link FFmpeg Bink decoder when available for target architecture" ON)
option(BAT_BRICKS_BUILD_TESTS "Build unit tests" ON)

add_library(bat_bricks_port_core STATIC
  src/port/memory/handle_table.cpp
  src/port/memory/nu_arena.cpp
  src/port/vfs/vfs.cpp
  src/port/config/port_options.cpp
  src/port/win32/win32_queue.cpp
  src/port/platform/platform_sdl3.cpp
  src/port/audio/dsound_sdl3.cpp
  src/port/video/bink_player.cpp
)

target_include_directories(bat_bricks_port_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(bat_bricks_port_core PRIVATE
  -Wall -Wextra -Wpedantic -fno-strict-aliasing
)

# Only probe native host pkg-config libraries when not cross-compiling (e.g., Linux x86_64).
if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    if(BAT_BRICKS_ENABLE_SDL3)
      pkg_check_modules(SDL3 QUIET IMPORTED_TARGET sdl3)
      if(SDL3_FOUND)
        target_compile_definitions(bat_bricks_port_core PUBLIC BAT_BRICKS_WITH_SDL3=1)
        target_link_libraries(bat_bricks_port_core PUBLIC PkgConfig::SDL3)
      endif()
    endif()
    if(BAT_BRICKS_ENABLE_FFMPEG)
      pkg_check_modules(FFMPEG QUIET IMPORTED_TARGET libavformat libavcodec libswscale libavutil)
      if(FFMPEG_FOUND)
        target_compile_definitions(bat_bricks_port_core PUBLIC BAT_BRICKS_WITH_FFMPEG=1)
        target_link_libraries(bat_bricks_port_core PUBLIC PkgConfig::FFMPEG)
      endif()
    endif()
  endif()
endif()

if(ANDROID)
  add_library(batbricks SHARED
    src/port/platform/android_jni.cpp
  )
  target_link_libraries(batbricks PRIVATE bat_bricks_port_core log android)
else()
  add_executable(bat-bricks src/main.cpp)
  target_link_libraries(bat-bricks PRIVATE bat_bricks_port_core)

  add_executable(bat_bricks_dat_oracle tools/oracle/dat_oracle.cpp)
  target_compile_options(bat_bricks_dat_oracle PRIVATE -Wall -Wextra -Wpedantic)

  if(BAT_BRICKS_BUILD_TESTS)
    enable_testing()

    add_executable(test_handle_table tests/unit/test_handle_table.cpp)
    target_link_libraries(test_handle_table PRIVATE bat_bricks_port_core)
    add_test(NAME unit.handle_table COMMAND test_handle_table)
    set_tests_properties(unit.handle_table PROPERTIES LABELS "unit")

    add_executable(test_nu_arena tests/unit/test_nu_arena.cpp)
    target_link_libraries(test_nu_arena PRIVATE bat_bricks_port_core)
    add_test(NAME unit.nu_arena COMMAND test_nu_arena)
    set_tests_properties(unit.nu_arena PROPERTIES LABELS "unit")

    add_executable(test_vfs tests/unit/test_vfs.cpp)
    target_link_libraries(test_vfs PRIVATE bat_bricks_port_core)
    add_test(NAME unit.vfs COMMAND test_vfs)
    set_tests_properties(unit.vfs PROPERTIES LABELS "unit")

    add_executable(test_win32_and_audio tests/unit/test_win32_and_audio.cpp)
    target_link_libraries(test_win32_and_audio PRIVATE bat_bricks_port_core)
    add_test(NAME unit.win32_and_audio COMMAND test_win32_and_audio)
    set_tests_properties(unit.win32_and_audio PROPERTIES LABELS "unit")
  endif()
endif()
