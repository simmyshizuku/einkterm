cmake_minimum_required(VERSION 3.16)
project(x4sim C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(USE_TLS OFF CACHE BOOL "" FORCE)
set(BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MINIFB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MINIFB_BUILD_VERSION_INFO OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  ixwebsocket
  GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
  GIT_TAG v12.0.0
)

FetchContent_Declare(
  minifb
  GIT_REPOSITORY https://github.com/emoon/minifb.git
  GIT_TAG 51f8004058a99fe024328b7f0848a6e353bfac86
)

FetchContent_MakeAvailable(ixwebsocket minifb)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

add_executable(x4sim
  main.cpp
  stubs/Arduino.cpp
  stubs/HalDisplay.cpp
  stubs/HalGPIO.cpp
  stubs/uzlib_checksums.c
  ${REPO_ROOT}/src/terminal/TerminalProtocol.cpp
  ${REPO_ROOT}/src/terminal/TerminalGrid.cpp
  ${REPO_ROOT}/lib/GfxRenderer/GfxRenderer.cpp
  ${REPO_ROOT}/lib/GfxRenderer/FontCacheManager.cpp
  ${REPO_ROOT}/lib/GfxRenderer/Bitmap.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${REPO_ROOT}/lib/EpdFont/FontDecompressor.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/MiniBidi/BidiUtils.cpp
  ${REPO_ROOT}/lib/MiniBidi/minibidi.c
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
)

target_compile_definitions(x4sim PRIVATE
  TERMINAL_DISPLAY_MODE=1
  CROSSPOINT_EMULATED=1
)

target_include_directories(x4sim PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/terminal
  ${REPO_ROOT}/lib/GfxRenderer
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/EpdFont/builtinFonts
  ${REPO_ROOT}/lib/InflateReader
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/MiniBidi
  ${REPO_ROOT}/lib/uzlib/src
)

target_compile_options(x4sim PRIVATE
  -Wall
  -Wextra
  -Wno-unused-parameter
  -Wno-format
  -Wno-missing-field-initializers
)

target_link_libraries(x4sim PRIVATE
  ixwebsocket
  minifb::minifb
)
