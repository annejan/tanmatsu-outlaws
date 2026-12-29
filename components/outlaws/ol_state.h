// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What a savegame holds, module by module. A level is loaded afresh first;
// then each of these functions writes over it what has changed since. The
// same function counts, writes and reads, so that the three cannot differ.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <type_traits>

struct OlState {
	uint32_t version = 0;     // of the file: a function that reads more now than then asks for it
	uint8_t* data = nullptr;  // null: only count
	size_t size = 0, at = 0;  // size: of what is read
	bool loading = false, ok = true;

	template <class T> void io(T& v)
	{
		static_assert(std::is_arithmetic<T>::value || std::is_enum<T>::value, "field by field: a struct has holes");
		raw(&v, sizeof v);
	}
	template <class T, class... More> void io(T& v, More&... more) { io(v); io(more...); }
	void io(bool& v) { uint8_t b = v; raw(&b, 1); v = b != 0; }
	void io(std::string& t)
	{
		uint16_t n = uint16_t(t.size());
		io(n);
		if (loading) { t.assign(ok && at + n <= size ? n : 0, ' '); }
		raw(&t[0], n);
	}
	// A number that must be as it was: how many sectors the level has. False:
	// this savegame belongs to another edition of the level.
	bool same(size_t n)
	{
		uint32_t v = uint32_t(n);
		io(v);
		return ok = ok && v == n;
	}
	// The length of a list; `most` keeps a damaged file from asking for more.
	size_t count(size_t n, size_t most = 20000)
	{
		uint32_t v = uint32_t(n);
		io(v);
		ok = ok && v <= most;
		return ok ? v : 0;
	}
	bool in(int v, size_t n) { return ok = ok && v >= 0 && size_t(v) < n; }

private:
	void raw(void* v, size_t n)
	{
		if (loading)
		{
			if (!ok || n > size - at) { ok = false; memset(v, 0, n); return; }
			memcpy(v, data + at, n);
		}
		else if (data) { memcpy(data + at, v, n); }
		at += n;
	}
};

void ol_level_state(OlState& s);    // first: the others name objects by their place in the list
void ol_inf_state(OlState& s);
void ol_things_state(OlState& s);
void ol_enemies_state(OlState& s);
void ol_weapon_state(OlState& s);
void ol_items_state(OlState& s);
void ol_game_io(OlState& s);        // all of them
