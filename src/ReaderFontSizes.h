#pragma once

#include <SdCardFontRegistry.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Reader font size is stored as an actual point size (see CrossPointSettings::
// fontPointSize), not an abstract Small/Medium/Large slot. The selectable sizes
// therefore come from whichever family is active: the built-in set below, or the
// .cpfont files a user installed for an SD family.

// Noto Serif is compiled in at this one point size. Its other sizes come from the
// SD family of the same name, installed via Manage Fonts.
inline constexpr uint8_t BUILTIN_READER_POINT_SIZE = 14;
inline constexpr char BUILTIN_READER_SD_FAMILY[] = "NotoSerif";

// SD families offered next to the built-in entry: all except the one that only
// supplies the built-in family's other sizes.
std::vector<std::string> selectableSdFontFamilies(const SdCardFontRegistry* registry);

// Point sizes selectable for the active reader font, ascending: the SD family's
// installed sizes when `sdFamilyName` names one the registry knows, otherwise
// the built-in size plus those of BUILTIN_READER_SD_FAMILY. Never returns empty.
std::vector<uint8_t> readerFontPointSizes(const SdCardFontRegistry* registry, const char* sdFamilyName);

// Closest entry in `sizes` (ascending, `count` > 0) to `pt`; ties resolve to the
// smaller size. Takes a raw range rather than a vector because getReaderFontId()
// runs inside the page render loop and must not allocate.
uint8_t snapToNearestPointSize(const uint8_t* sizes, size_t count, uint8_t pt);

inline uint8_t snapToNearestPointSize(const std::vector<uint8_t>& sizes, const uint8_t pt) {
  return sizes.empty() ? pt : snapToNearestPointSize(sizes.data(), sizes.size(), pt);
}
