# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
#
# The files of The Force Engine that are built, from the unchanged submodule.
set(TFE_SOURCES
    TFE_Jedi/Math/core_math.cpp
    TFE_Jedi/Math/cosTable.cpp
    TFE_Jedi/Renderer/rcommon.cpp
    TFE_Jedi/Renderer/RClassic_Float/rclassicFloat.cpp
    TFE_Jedi/Renderer/RClassic_Float/rclassicFloatSharedState.cpp
    TFE_Jedi/Renderer/RClassic_Float/redgePairFloat.cpp
    TFE_Jedi/Renderer/RClassic_Float/rlightingFloat.cpp
    TFE_Jedi/Renderer/RClassic_Float/rwallFloat.cpp
)
set(OL_SOURCES ol_bench.cpp ol_enemy.cpp ol_files.cpp ol_film.cpp ol_font.cpp ol_game.cpp ol_hud.cpp ol_image.cpp ol_inf.cpp ol_items.cpp ol_level.cpp ol_menu.cpp
    ol_move.cpp ol_music.cpp ol_render.cpp ol_save.cpp ol_sound.cpp ol_story.cpp ol_tfe.cpp ol_things.cpp ol_trace.cpp ol_weapon.cpp)
set(OL_C_SOURCES stb/stb_vorbis.c)  # not our own: no warnings

