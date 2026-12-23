#include <cassert>
#include <cstring>
#include <string>

#include "PanicReport.h"

int main() {
  panicreport::Backtrace bt{};
  assert(panicreport::summary(bt).empty());
  assert(panicreport::backtrace(bt).empty());

  bt.cause = 28;
  bt.address = 0x10;
  bt.depth = 2;
  bt.pc[0] = 0x42001234;
  bt.pc[1] = 0x42005678;
  assert(panicreport::summary(bt) == "Exception 28 (LoadProhibited) bei 0x42001234, Adresse 0x00000010");
  assert(panicreport::backtrace(bt).rfind("Backtrace: 0x42001234 0x42005678\n", 0) == 0);

  // Zufallswerte aus dem RTC-Speicher dürfen nicht über das Feld hinauslesen.
  bt.depth = 1000000;
  assert(panicreport::clampedDepth(bt) == panicreport::kMaxFrames);
  panicreport::backtrace(bt);
  bt.depth = -5;
  assert(panicreport::summary(bt).empty());
  return 0;
}
