#pragma once

#include "RandweltBook.h"
#include "RandweltCore.h"

namespace randwelt {

constexpr char kSavePath[] = "/.crosspoint/randwelt.sav";

bool saveExists();
// false bei fehlender oder beschädigter Datei.
bool load(State& state);
bool save(const State& state);
bool loadBook(BookState& state);
bool saveBook(const BookState& state);
// Löscht Held und Buchstand.
bool erase();

}  // namespace randwelt
