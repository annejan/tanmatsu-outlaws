# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-only
#
# The game as an ESP-IDF component: our own files, the few of The Force
# Engine that they use (components/tfe, unchanged) and port/, the badge's
# side. tools/host builds the same game files for a PC.

include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)
set(TFE ${CMAKE_CURRENT_LIST_DIR}/../tfe/TheForceEngine/TheForceEngine)
if(NOT EXISTS ${TFE}/TFE_System/system.h)
    message(FATAL_ERROR "The Force Engine is missing. Run: git submodule update --init")
endif()

set(tfe_srcs ${TFE_SOURCES})
list(TRANSFORM tfe_srcs PREPEND ${TFE}/)
set(engine_srcs ${OL_SOURCES} port/ol_act.cpp port/ol_app.cpp port/ol_films.cpp port/ol_menus.cpp port/ol_plain_menus.cpp port/ol_player.cpp)
set(platform_srcs port/ol_input.c port/ol_jpeg.c port/ol_sound_out.c port/ol_tanmatsu.c port/ol_video.c)

idf_component_register(
    SRCS ${tfe_srcs} ${engine_srcs} ${platform_srcs} ${OL_C_SOURCES}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS shim . ${TFE}
    REQUIRES tpk_menu
    PRIV_REQUIRES esp_app_format esp_driver_jpeg esp_timer badge-bsp tpk_audio tpk_display tpk_sdlog tpk_crashlog tpk_badge_hid tpk_profiler
    LDFRAGMENTS linker.lf
)
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()

# s32 is int everywhere in the engine, while int32_t is long on this
# compiler: shim/int32_is_int.h. No file with C++ of the game may be left out.
set_property(SOURCE ${tfe_srcs} ${engine_srcs} APPEND PROPERTY COMPILE_OPTIONS
    -include ${CMAKE_CURRENT_LIST_DIR}/shim/int32_is_int.h
    -std=gnu++17 -fno-exceptions -O2 -fwrapv -fno-strict-aliasing -fsigned-char -fno-math-errno -fno-trapping-math)
set_property(SOURCE ${tfe_srcs} APPEND PROPERTY COMPILE_OPTIONS -w -ffunction-sections -fdata-sections)
set_property(SOURCE ${tfe_srcs} ${engine_srcs} APPEND PROPERTY COMPILE_DEFINITIONS NDEBUG)
set_property(SOURCE ${platform_srcs} APPEND PROPERTY COMPILE_OPTIONS -O2)

# Its own file access is not used: the game gives it the pieces.
set_property(SOURCE ${OL_C_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -w -O2 -fno-math-errno)
set_property(SOURCE ${OL_C_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS STB_VORBIS_NO_PULLDATA_API STB_VORBIS_NO_STDIO)

if(OL_TEST)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LOG_LOCAL_LEVEL=ESP_LOG_INFO)
endif()
if(OL_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE OL_RELEASE=1)
endif()
