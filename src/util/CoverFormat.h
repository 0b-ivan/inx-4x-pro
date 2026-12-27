#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Dateiendung eines Covers anhand seiner ersten Bytes. Die Adresse verrät das
// Format nicht: Kavita etwa liefert PNG unter ".../series-cover?seriesId=1".
// nullptr heißt: kein Format, das das Gerät zeichnen kann.
inline const char* coverExtensionFor(const uint8_t* head, size_t len) {
  if (len >= 2 && head[0] == 'B' && head[1] == 'M') return ".bmp";
  if (len >= 3 && head[0] == 0xFF && head[1] == 0xD8 && head[2] == 0xFF) return ".jpg";
  if (len >= 8 && std::memcmp(head, "\x89PNG\r\n\x1a\n", 8) == 0) return ".png";
  return nullptr;
}
