// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The outlaws, the named ones too, and the animals and people beside them.
#pragma once
#include "ol_trace.h"

struct OlItem;
struct OlObject;

bool ol_enemy_is(const OlItem* item);
void ol_enemies_load(void);
void ol_enemies_free(void);
void ol_enemies_tick(float seconds);
// A shot or a blow along a line, up to `range`. True: it hit one.
bool ol_enemy_hit(OlPoint from, OlPoint dir, float range, float damage, bool blow);
void ol_enemy_blast(OlPoint at, int sector, float radius, float damage, float times, const OlObject* spare);
void ol_enemy_noise(OlPoint at);   // the player's shot
struct OlEnemyCount { int all, alive, awake; bool boss_down; };
OlEnemyCount ol_enemy_count(void);
// For tests: the n-th one. False: no such one.
struct OlEnemyInfo { const char* name; const char* state; float x, y, z, yaw, health, confidence, panic; int sector, shots, hits; };
bool ol_enemy_info(int n, OlEnemyInfo* out);
