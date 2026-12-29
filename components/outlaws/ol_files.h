// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game's LAB archives, read as one folder: a later patch wins. In front of
// them all is tanmatsu.lab, which tools/pack.py makes of what a player needs.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

bool ol_files_open(const char* folder);  // false: neither outlaws.lab nor tanmatsu.lab there
bool ol_file_exists(const char* name);
// The whole file in new memory with a zero after it; free() it. Null: not there.
uint8_t* ol_file_load(const char* name, size_t* size);
// Bytes and time of the reads since the last call.
void ol_files_stats(unsigned* kilobytes, unsigned* milliseconds);

// Lines and words of a text file. A # starts a comment.
struct OlText {
	explicit OlText(const char* name);
	~OlText();
	OlText(const OlText&) = delete;
	bool ok() const { return data != nullptr; }
	bool line();                 // the next line that has a word
	int count = 0;               // its words
	const char* word[48];
	const char* str(int i) const { return i < count ? word[i] : ""; }
	int num(int i, int otherwise = 0) const;
	float real(int i, float otherwise = 0) const;
	bool is(int i, const char* text) const;
	int find(const char* text) const;  // -1: no such word

private:
	char* data;
	char* next;
};
std::string ol_upper(const char* text);
