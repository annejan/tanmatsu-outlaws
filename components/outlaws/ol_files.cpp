// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// LAB: "LABN", version, number of files, size of the names; for each file the
// offset of its name, the offset and size of its data and a type; the names.
#include "ol_files.h"

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <vector>

// The first archive that has a file wins.
static const char* const s_order[] = { "olpatch4", "olpatch3", "olpatch2", "olpatch1", "olobj", "oltex",
	                                   "olweap",   "olgeo",    "outlaws",  "olsfx",    "oltaunt" };

struct Entry {
	std::string name;
	uint32_t offset, size;
	int lab;
};
static std::vector<Entry> s_entries;
static FILE* s_labs[sizeof(s_order) / sizeof(*s_order)];

std::string ol_upper(const char* text)
{
	std::string out = text;
	for (char& c : out) { if (c >= 'a' && c <= 'z') { c -= 32; } }
	return out;
}

static bool open_lab(const std::string& path, int lab)
{
	FILE* file = fopen(path.c_str(), "rb");
	if (!file) { return false; }
	uint32_t head[4];
	if (fread(head, 4, 4, file) != 4 || memcmp(head, "LABN", 4) || head[2] > 20000 || head[3] > 1000000)
	{
		fclose(file);
		return false;
	}
	std::vector<uint32_t> table(head[2] * 4);
	std::vector<char> names(head[3] + 1);
	if (fread(table.data(), 16, head[2], file) != head[2] || fread(names.data(), 1, head[3], file) != head[3])
	{
		fclose(file);
		return false;
	}
	for (uint32_t i = 0; i < head[2]; i++)
	{
		const uint32_t* e = &table[i * 4];
		if (e[0] < head[3]) { s_entries.push_back({ ol_upper(&names[e[0]]), e[1], e[2], lab }); }
	}
	s_labs[lab] = file;
	return true;
}

bool ol_files_open(const char* folder)
{
	bool main = false;
	for (int i = 0; i < int(sizeof(s_order) / sizeof(*s_order)); i++)
	{
		const bool ok = open_lab(std::string(folder) + "/" + s_order[i] + ".lab", i);
		if (ok && !strcmp(s_order[i], "outlaws")) { main = true; }
	}
	std::stable_sort(s_entries.begin(), s_entries.end(), [](const Entry& a, const Entry& b) {
		return a.name != b.name ? a.name < b.name : a.lab < b.lab;
	});
	return main;
}

static const Entry* find(const char* name)
{
	const std::string key = ol_upper(name);
	auto it = std::lower_bound(s_entries.begin(), s_entries.end(), key,
	                           [](const Entry& e, const std::string& k) { return e.name < k; });
	return it != s_entries.end() && it->name == key ? &*it : nullptr;
}

bool ol_file_exists(const char* name) { return find(name) != nullptr; }

uint8_t* ol_file_load(const char* name, size_t* size)
{
	const Entry* e = find(name);
	if (!e) { return nullptr; }
	uint8_t* data = (uint8_t*)malloc(e->size + 1);
	if (!data) { return nullptr; }
	if (fseek(s_labs[e->lab], e->offset, SEEK_SET) || fread(data, 1, e->size, s_labs[e->lab]) != e->size)
	{
		free(data);
		return nullptr;
	}
	data[e->size] = 0;
	if (size) { *size = e->size; }
	return data;
}

OlText::OlText(const char* name) { next = data = (char*)ol_file_load(name, nullptr); }
OlText::~OlText() { free(data); }

bool OlText::line()
{
	while (next && *next)
	{
		char* at = next;
		char* end = at + strcspn(at, "\r\n");
		next = *end ? end + 1 : end;
		*end = 0;
		at[strcspn(at, "#")] = 0;
		count = 0;
		for (char* w = strtok(at, " \t"); w && count < 48; w = strtok(nullptr, " \t")) { word[count++] = w; }
		if (count) { return true; }
	}
	return false;
}
// Flags are written as numbers above 2^31.
int OlText::num(int i, int otherwise) const { return i < count ? int(strtoll(word[i], nullptr, 10)) : otherwise; }
float OlText::real(int i, float otherwise) const { return i < count ? strtof(word[i], nullptr) : otherwise; }
bool OlText::is(int i, const char* text) const { return i < count && !strcasecmp(word[i], text); }
int OlText::find(const char* text) const
{
	for (int i = 0; i < count; i++) { if (!strcasecmp(word[i], text)) { return i; } }
	return -1;
}
