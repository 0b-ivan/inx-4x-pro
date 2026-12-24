#include <cassert>
#include <cstdio>
#include <string>

#include "util/DictCatalog.h"

int main() {
  using DictCatalog::allowedFile;
  using DictCatalog::safeName;

  assert(safeName("de-en"));
  assert(safeName("Deutsch_2026.1"));
  assert(!safeName(nullptr));
  assert(!safeName(""));
  assert(!safeName("."));
  assert(!safeName(".."));
  assert(!safeName(".versteckt"));
  assert(!safeName("a/b"));
  assert(!safeName("a\\b"));
  assert(!safeName("mit leerzeichen"));
  assert(!safeName(std::string(32, 'a').c_str()));

  assert(allowedFile("de-en.ifo"));
  assert(allowedFile("de-en.idx"));
  assert(allowedFile("de-en.dict.dz"));
  assert(allowedFile("de-en.syn"));
  assert(allowedFile("LIZENZ.txt"));
  assert(allowedFile("de-en.qidx"));
  assert(allowedFile("de-en.sidx"));
  assert(!allowedFile(".ifo"));
  assert(!allowedFile("firmware.bin"));
  assert(!allowedFile("../x.idx"));

  puts("dictcatalog: ok");
  return 0;
}
