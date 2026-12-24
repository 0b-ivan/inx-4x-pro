#include "ReaderFontSizes.h"

#include <algorithm>

std::vector<std::string> selectableSdFontFamilies(const SdCardFontRegistry* registry) {
  std::vector<std::string> names;
  if (!registry) return names;
  names.reserve(registry->getFamilies().size());
  for (const auto& family : registry->getFamilies()) {
    if (family.name != BUILTIN_READER_SD_FAMILY) names.push_back(family.name);
  }
  return names;
}

std::vector<uint8_t> readerFontPointSizes(const SdCardFontRegistry* registry, const char* sdFamilyName) {
  if (registry && sdFamilyName && sdFamilyName[0] != '\0') {
    if (const auto* family = registry->findFamily(sdFamilyName)) {
      auto sizes = family->availableSizes();
      if (!sizes.empty()) return sizes;
    }
  }
  std::vector<uint8_t> sizes;
  if (registry) {
    if (const auto* family = registry->findFamily(BUILTIN_READER_SD_FAMILY)) sizes = family->availableSizes();
  }
  const auto at = std::lower_bound(sizes.begin(), sizes.end(), BUILTIN_READER_POINT_SIZE);
  if (at == sizes.end() || *at != BUILTIN_READER_POINT_SIZE) sizes.insert(at, BUILTIN_READER_POINT_SIZE);
  return sizes;
}

uint8_t snapToNearestPointSize(const uint8_t* sizes, const size_t count, const uint8_t pt) {
  if (!sizes || count == 0) return pt;

  uint8_t best = sizes[0];
  uint8_t bestDelta = best > pt ? best - pt : pt - best;
  for (size_t i = 1; i < count; i++) {
    const uint8_t delta = sizes[i] > pt ? sizes[i] - pt : pt - sizes[i];
    // Strictly-less keeps the smaller size on a tie, since `sizes` is ascending.
    if (delta < bestDelta) {
      best = sizes[i];
      bestDelta = delta;
    }
  }
  return best;
}
