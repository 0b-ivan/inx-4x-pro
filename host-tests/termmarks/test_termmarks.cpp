#include <cassert>
#include <cstdio>
#include <string>

#include "util/TermList.h"
#include "util/TermMarks.h"

int main() {
  TermMarks marks;
  for (const char* term : TermList::TERMS) marks.add(term);
  marks.add("S3");
  marks.finish();

  assert(marks.matches("Docker"));
  assert(marks.matches("„Kubernetes“,"));
  assert(marks.matches("Containern"));
  assert(marks.matches("APIs"));
  assert(marks.matches("(S3)."));
  assert(marks.matches("REST"));
  // Abkürzungen nur in Großschreibung: „Rest“ ist kein REST.
  assert(!marks.matches("Rest"));
  assert(!marks.matches("Haus"));
  assert(!marks.matches("–"));
  assert(!marks.matches(""));

  const TermMarks::Core core = TermMarks::core("(Docker),");
  assert(core.start == 1 && core.length == 6);

  puts("termmarks: ok");
  return 0;
}
