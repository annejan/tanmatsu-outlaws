// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
//
// What the few files of The Force Engine that we use want from the rest of it.
#include <TFE_Jedi/Math/core_math.h>
#include <TFE_RenderBackend/renderBackend.h>
#include <TFE_System/system.h>

#include <stdarg.h>
#include <stdio.h>

namespace TFE_RenderBackend { bool getWidescreen() { return true; } }
namespace TFE_Jedi {
	void getSkyParallax(fixed16_16* x, fixed16_16* y) { *x = *y = FIXED(1024); }
	void setSkyParallax(fixed16_16, fixed16_16) {}
}
namespace TFE_System {
	void logWrite(LogWriteType, const char* tag, const char* text, ...)
	{
		static int lines;
		if (lines++ > 50) { return; }
		printf("%s: ", tag);
		va_list args;
		va_start(args, text);
		vprintf(text, args);
		va_end(args);
		printf("\n");
	}
}
