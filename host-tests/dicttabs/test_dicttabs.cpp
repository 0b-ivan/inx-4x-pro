#include <cassert>
#include <cstdio>

#include "util/DictTabs.h"

int main() {
  assert(DictTabs::label("de-wikipedia") == "Wiki");
  assert(DictTabs::label("webster") == "webster");
  assert(DictTabs::label("Fachwörterbuch") == "Fachwört…");
  assert(DictTabs::label("abcdefghü") == "abcdefgh…");

  const auto order = DictTabs::order("de-en", {"a", "b", "de-en", "c", "d", "e"});
  assert(order.size() == DictTabs::MAX_TABS);
  assert(order.front() == "de-en" && order[1] == "a" && order[3] == "c");

  puts("dicttabs: ok");
  return 0;
}
