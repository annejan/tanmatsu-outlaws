// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_story.h"
#include "ol_files.h"

std::vector<std::string> ol_story_films(const char* level)
{
	std::vector<std::string> films;
	OlText t("OUTLAWS.RCS");
	while (t.ok() && t.line())
	{
		if (t.is(0, "MOVIE:") || t.is(0, "CREDITS:"))  // "MOVIE: in_shb.san 1"
		{
			std::string name = t.str(1);
			name.resize(std::min(name.size(), name.find('.')));
			for (char& c : name) { c = c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
			films.push_back(name);
		}
		else if (t.is(0, "LEVEL:"))
		{
			if (t.is(1, level)) { return films; }
			films.clear();
		}
	}
	return *level ? std::vector<std::string>() : films;
}
