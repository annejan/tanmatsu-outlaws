# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-only
#
# The game without the badge and without a window: pictures go to files.
#
#   cmake -S tools/host -B build/host && cmake --build build/host
#   build/host/outlaws <folder with the LABs> <script> [output folder]
cmake_minimum_required(VERSION 3.16)
project(outlaws_host C CXX)
option(SANITIZE "Build with the address and undefined behaviour sanitizers" OFF)

set(GAME ${CMAKE_CURRENT_LIST_DIR}/../../components/outlaws)
set(TFE ${CMAKE_CURRENT_LIST_DIR}/../../components/tfe/TheForceEngine/TheForceEngine)
include(${GAME}/sources.cmake)
list(TRANSFORM TFE_SOURCES PREPEND ${TFE}/)
list(TRANSFORM OL_SOURCES PREPEND ${GAME}/)
list(TRANSFORM OL_C_SOURCES PREPEND ${GAME}/)
set_property(SOURCE ${OL_C_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -w)
set_property(SOURCE ${OL_C_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS STB_VORBIS_NO_PULLDATA_API STB_VORBIS_NO_STDIO)
add_executable(outlaws host.cpp ${OL_SOURCES} ${OL_C_SOURCES} ${TFE_SOURCES})
target_include_directories(outlaws PRIVATE ${GAME}/shim ${GAME} ${TFE})
target_compile_definitions(outlaws PRIVATE NDEBUG)
target_compile_options(outlaws PRIVATE -g -O2 -fwrapv -fno-strict-aliasing -ffp-contract=off -ffunction-sections -fdata-sections
    $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> $<$<COMPILE_LANGUAGE:CXX>:-include$<SEMICOLON>${GAME}/shim/int32_is_int.h>)
# Most of the engine's functions are not called; what they call is not here.
target_link_options(outlaws PRIVATE -Wl,--gc-sections)
set_property(SOURCE ${TFE_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -w -U__linux__)
set_property(SOURCE ${OL_SOURCES} host.cpp APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Wno-unknown-pragmas -Wno-missing-field-initializers)
if(SANITIZE)
    target_compile_options(outlaws PRIVATE -fsanitize=address,undefined -fno-sanitize=alignment,shift,vptr)
    target_link_options(outlaws PRIVATE -fsanitize=address,undefined)
endif()

# The badge's app and the port kit's menu on a made-up badge (badge/).
# Needs managed_components/, which a build for the badge fetches.
set(MANAGED ${CMAKE_CURRENT_LIST_DIR}/../../managed_components)
set(KIT ${CMAKE_CURRENT_LIST_DIR}/../../port-kit/components)
if(EXISTS ${MANAGED}/badgeteam__badge-bsp)
    find_package(Threads REQUIRED)
    set(PORT_CXX ${GAME}/port/ol_act.cpp ${GAME}/port/ol_app.cpp ${GAME}/port/ol_films.cpp ${GAME}/port/ol_menus.cpp ${GAME}/port/ol_plain_menus.cpp
        ${GAME}/port/ol_player.cpp)
    set(PORT_C ${GAME}/port/ol_input.c badge/sound.c ${GAME}/port/ol_video.c ${KIT}/tpk_menu/src/tpk_menu.c
        ${KIT}/tpk_menu/src/tpk_menu_draw.c ${KIT}/tpk_menu/src/tpk_menu_font.c)
    # The kit's USB code with the kit's own stubs, which are not ours.
    add_library(badge_usb OBJECT badge/usb.c)
    target_include_directories(badge_usb PRIVATE ${KIT}/../test/stubs ${KIT}/tpk_badge_hid/include ${MANAGED}/badgeteam__badge-bsp
        ${MANAGED}/badgeteam__hid-host/include)
    # Quoted only: its usb/hid.h is not the stubs' one.
    target_compile_options(badge_usb PRIVATE "SHELL:-iquote ${MANAGED}/espressif__usb_host_hid/include" -g -O2 -std=gnu17 -D_GNU_SOURCE -w -ffunction-sections -fdata-sections)
    target_compile_definitions(badge_usb PRIVATE BADGE_HID_NO_NAVIGATION)
    add_executable(badge_test $<TARGET_OBJECTS:badge_usb> badge/badge_test.cpp ${PORT_CXX} ${PORT_C} ${OL_SOURCES} ${OL_C_SOURCES} ${TFE_SOURCES})
    target_include_directories(badge_test PRIVATE badge/stubs ${GAME}/shim ${GAME} ${GAME}/port ${TFE}
        ${MANAGED}/badgeteam__badge-bsp ${MANAGED}/badgeteam__hid-host/include
        ${KIT}/tpk_menu/include ${KIT}/tpk_menu/src ${KIT}/tpk_badge_hid/include ${KIT}/tpk_audio/include ${KIT}/tpk_display/include)
    target_compile_definitions(badge_test PRIVATE NDEBUG OL_SD_MOUNT="." TPK_MENU_CHECK_DRAW)
    target_compile_options(badge_test PRIVATE -g -O2 -fwrapv -fno-strict-aliasing -ffp-contract=off -ffunction-sections -fdata-sections
        $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> $<$<COMPILE_LANGUAGE:CXX>:-include$<SEMICOLON>${GAME}/shim/int32_is_int.h>)
    set_property(SOURCE badge/badge_test.cpp ${PORT_CXX} ${PORT_C} APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Wno-missing-field-initializers)
    target_link_options(badge_test PRIVATE -Wl,--gc-sections -Wl,--wrap=_Z12ol_game_tickRK10OlControlsf)
    target_link_libraries(badge_test PRIVATE Threads::Threads)
    if(SANITIZE)
        target_compile_options(badge_test PRIVATE -fsanitize=address,undefined -fno-sanitize=alignment,shift,vptr)
        target_link_options(badge_test PRIVATE -fsanitize=address,undefined)
    endif()
endif()
