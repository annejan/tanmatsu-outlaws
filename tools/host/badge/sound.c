// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The app's own file, and a way to begin again: on the badge each start of
// the app is a new program.
#include "../../../components/outlaws/port/ol_sound_out.c"

void ol_volume_forget(void) {
    chosen = false;
    use(0);
}
