cmake_minimum_required(VERSION 3.20)

project(DesktopClockNative VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  # Static CRT: a single portable EXE with no runtime redistributable.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(
    $<$<COMPILE_LANGUAGE:CXX>:/W4>
    $<$<COMPILE_LANGUAGE:CXX>:/permissive->
    $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
    $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>
  )
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(WIN32)
  # Windows 10 version 2004 (build 19041) and later, including Windows 11.
  add_compile_definitions(
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
  )
endif()

option(DESKTOPCLOCK_BUILD_APP "Build the Windows desktop application" ON)
option(DESKTOPCLOCK_BUILD_TESTS "Build unit tests" ON)

add_subdirectory(src/core)
add_subdirectory(src/ui)

if(WIN32 AND DESKTOPCLOCK_BUILD_APP)
  enable_language(RC)
  add_subdirectory(src/render)
  add_subdirectory(src/platform)
  add_subdirectory(src/app)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/render-probe/CMakeLists.txt")
    add_subdirectory(tools/render-probe)
  endif()
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/settings-shots/CMakeLists.txt")
    add_subdirectory(tools/settings-shots)
  endif()
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/weight-shots/CMakeLists.txt")
    add_subdirectory(tools/weight-shots)
  endif()
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/analog-shots/CMakeLists.txt")
    add_subdirectory(tools/analog-shots)
  endif()
endif()

if(DESKTOPCLOCK_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
