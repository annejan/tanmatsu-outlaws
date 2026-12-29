# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-only
#
# The game without the badge and without a window: pictures go to files.
#
#   cmake -S tools/host -B build/host && cmake --build build/host
#   build/host/outlaws <folder with the LABs> <script> [output folder]
cmake_minimum_required(VERSION 3.16)
project(outlaws_host CXX)
option(SANITIZE "Build with the address and undefined behaviour sanitizers" OFF)

set(GAME ${CMAKE_CURRENT_LIST_DIR}/../../components/outlaws)
set(TFE ${CMAKE_CURRENT_LIST_DIR}/../../components/tfe/TheForceEngine/TheForceEngine)
include(${GAME}/sources.cmake)
list(TRANSFORM TFE_SOURCES PREPEND ${TFE}/)
list(TRANSFORM OL_SOURCES PREPEND ${GAME}/)
add_executable(outlaws host.cpp ${OL_SOURCES} ${TFE_SOURCES})
target_include_directories(outlaws PRIVATE ${GAME}/shim ${GAME} ${TFE})
target_compile_definitions(outlaws PRIVATE NDEBUG)
target_compile_options(outlaws PRIVATE -g -O2 -fwrapv -fno-strict-aliasing -ffp-contract=off -std=gnu++17
    -ffunction-sections -fdata-sections
    -include ${GAME}/shim/int32_is_int.h)
# Most of the engine's functions are not called; what they call is not here.
target_link_options(outlaws PRIVATE -Wl,--gc-sections)
set_property(SOURCE ${TFE_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -w -U__linux__)
set_property(SOURCE ${OL_SOURCES} host.cpp APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Wno-unknown-pragmas -Wno-missing-field-initializers)
if(SANITIZE)
    target_compile_options(outlaws PRIVATE -fsanitize=address,undefined -fno-sanitize=alignment,shift,vptr)
    target_link_options(outlaws PRIVATE -fsanitize=address,undefined)
endif()
