# GTX-570-Driver
#
# A clean-room DX12 to DX11 translation layer for the GTX 570 (Fermi).
# Builds a static library from src/fl.cpp. C++20. Windows is the
# deployment target, the translation layer runs between the game and the
# D3D11 runtime on Windows. The feature level core itself is plain C++
# with no platform dependency, so a Linux build is allowed for smoke
# testing only and prints a warning.

cmake_minimum_required(VERSION 3.20)
project(gtx570-driver VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32)
    message(WARNING "gtx570-driver targets Windows. This build is for smoke testing only.")
endif()

add_library(gtx570 STATIC
    src/fl.cpp
)

target_include_directories(gtx570 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(gtx570 PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>
)
