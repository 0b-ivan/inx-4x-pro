#pragma once

// Text zum Xtensa-Absturz (ESP32-S3). Ohne Hardware-Abhängigkeit, damit
// host-tests/panicreport ihn prüfen kann.

#include <cstdint>
#include <cstdio>
#include <string>

namespace panicreport {

constexpr int kMaxFrames = 32;

struct Backtrace {
  uint32_t cause;    // EXCCAUSE
  uint32_t address;  // EXCVADDR: die Adresse, auf die zugegriffen wurde
  int depth;
  uint32_t pc[kMaxFrames];
};

inline const char* causeName(const uint32_t cause) {
  switch (cause) {
    case 0:
      return "IllegalInstruction";
    case 9:
      return "LoadStoreAlignment";
    case 20:
      return "InstFetchProhibited";
    case 28:
      return "LoadProhibited";
    case 29:
      return "StoreProhibited";
    default:
      return "?";
  }
}

inline int clampedDepth(const Backtrace& bt) {
  if (bt.depth < 0) return 0;
  return bt.depth > kMaxFrames ? kMaxFrames : bt.depth;
}

// Einzeiler für den Absturzbildschirm, wenn es keine abort()-Meldung gibt.
inline std::string summary(const Backtrace& bt) {
  if (clampedDepth(bt) == 0) return "";
  char line[112];
  snprintf(line, sizeof(line), "Exception %u (%s) bei 0x%08X, Adresse 0x%08X", static_cast<unsigned>(bt.cause),
           causeName(bt.cause), static_cast<unsigned>(bt.pc[0]), static_cast<unsigned>(bt.address));
  return line;
}

// Die Adressen samt Befehl, der sie mit der ELF-Datei des Releases auflöst.
inline std::string backtrace(const Backtrace& bt) {
  const int depth = clampedDepth(bt);
  if (depth == 0) return "";
  std::string out = "Backtrace:";
  char pc[12];
  for (int i = 0; i < depth; i++) {
    snprintf(pc, sizeof(pc), " 0x%08X", static_cast<unsigned>(bt.pc[i]));
    out += pc;
  }
  out += "\nAuflösen: xtensa-esp32s3-elf-addr2line -pfiaC -e <release>.elf <Adressen>\n";
  return out;
}

}  // namespace panicreport
