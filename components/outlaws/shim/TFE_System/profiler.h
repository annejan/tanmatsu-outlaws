// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// In front of the engine's own header of this name: no profiler, as its
// zones cost time in the inner loops.
#pragma once
#include <TFE_System/system.h>
#include <TFE_System/types.h>
#define TFE_ZONE(name)
#define TFE_ZONE_BEGIN(varName, name)
#define TFE_ZONE_END(varName)
#define TFE_FRAME_BEGIN()
#define TFE_FRAME_END()
#define TFE_COUNTER(varName, name)
