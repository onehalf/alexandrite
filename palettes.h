// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

struct Palette
{
	const char* name;
	int cellWidth, cellHeight;
	std::vector<const char*> rows;
	int greyWidth, greyHeight; // the row of greys under the hexagon that is worked out from one of them
	std::vector<const char*> greys;
};

struct NamedColour
{
	unsigned int rgb;
	const char* name;
};

const std::vector<Palette>& palettes();
const std::vector<NamedColour>& namedColours();
