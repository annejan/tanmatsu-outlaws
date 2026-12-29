// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The order of the story, from the game's OUTLAWS.RCS: films and levels.
#pragma once
#include <string>
#include <vector>

// The films before a level of the campaign, or for "" those behind the last
// one: names in small letters, without a type.
std::vector<std::string> ol_story_films(const char* level);
