#include <cassert>
#include <cstdio>
#include <string>

#include "util/TermAliases.h"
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

  // Bindestrich-Wörter: nur das bekannte Glied.
  const TermMarks::Core dns = marks.find("DNS-Server,");
  assert(dns.start == 0 && dns.length == 3);
  const TermMarks::Core wall = marks.find("Netz-Firewall");
  assert(wall.start == 5 && wall.length == 8);
  assert(marks.find("Hyper-V").length == 7);
  assert(!marks.matches("Ost-West"));

  assert(std::string(TermAliases::wikipediaArticle("TLS")) == "Transport Layer Security");
  assert(std::string(TermAliases::wikipediaArticle("CPUs")) == "Mikroprozessor");
  assert(!TermAliases::wikipediaArticle("Ram"));
  assert(!TermAliases::wikipediaArticle("Containerschiff"));
  for (const auto& alias : TermAliases::WIKIPEDIA) assert(marks.matches(alias.term));

  puts("termmarks: ok");
  return 0;
}
