#pragma once

#include "RandweltCore.h"

namespace randwelt {

constexpr char kSavePath[] = "/.crosspoint/randwelt.sav";

bool saveExists();
// false bei fehlender oder beschädigter Datei.
bool load(State& state);
bool save(const State& state);
bool erase();

}  // namespace randwelt
