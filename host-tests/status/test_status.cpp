#include <cstdio>
#include <string>

#include "StatusCore.h"

using namespace svcstatus;

static int failures = 0;
#define CHECK(condition)                                       \
  do {                                                         \
    if (!(condition)) {                                        \
      std::printf("FEHLER Zeile %d: %s\n", __LINE__, #condition); \
      ++failures;                                              \
    }                                                          \
  } while (0)

int main() {
  size_t rejected = 0;
  auto targets = parseTargets(
      "# Kommentar\r\n"
      "Cloud = https://cloud.example.org/status.php\r\n"
      "\n"
      "http://10.0.0.2:8080/health?probe=1\n"
      "DNS=HTTPS://dns.example.org\n",
      &rejected);
  CHECK(rejected == 0);
  CHECK(targets.size() == 3);
  CHECK(targets[0].name == "Cloud" && targets[0].url == "https://cloud.example.org/status.php");
  CHECK(targets[1].name == "10.0.0.2:8080" && targets[1].url == "http://10.0.0.2:8080/health?probe=1");
  CHECK(targets[2].name == "DNS");

  CHECK(parseTargets("Cloud = ftp://x\nnur Text\nA = https://\nB = https://u:p@host\nC = https://a b\n", &rejected)
            .empty());
  CHECK(rejected == 5);

  std::string many;
  for (int i = 0; i < 20; ++i) many += "https://host" + std::to_string(i) + "\n";
  CHECK(parseTargets(many, &rejected).size() == kMaxTargets);
  CHECK(rejected == 20 - kMaxTargets);

  const auto again = parseTargets(formatTargets(targets));
  CHECK(again.size() == 3 && again[1].url == targets[1].url && again[1].name == targets[1].name);

  CHECK(isFailureWord("DOWN"));
  CHECK(isFailureWord("unhealthy"));
  CHECK(!isFailureWord("ok"));
  CHECK(!isFailureWord("UP"));
  CHECK(!isFailureWord(nullptr));

  std::vector<Service> services{{"a", State::Nominal}, {"b", State::Error}, {"c", State::Unknown}, {"d", State::Error}};
  sortByUrgency(services);
  CHECK(services[0].name == "b" && services[1].name == "d" && services[2].name == "c" && services[3].name == "a");
  CHECK(countState(services, State::Error) == 2);

  CHECK(clip("Büro", 2) == "B");
  CHECK(clip("Büro", 3) == "Bü");

  KumaUrls urls;
  CHECK(kumaUrls("https://host.example.org/status/main/", urls));
  CHECK(urls.page == "https://host.example.org/api/status-page/main");
  CHECK(urls.heartbeats == "https://host.example.org/api/status-page/heartbeat/main");
  CHECK(kumaUrls("http://10.0.0.2:3001/kuma/status/a?x=1", urls));
  CHECK(urls.page == "http://10.0.0.2:3001/kuma/api/status-page/a");
  CHECK(!kumaUrls("https://host.example.org/status.php", urls));
  CHECK(!kumaUrls("https://host.example.org/status", urls));
  CHECK(!kumaUrls("https://host.example.org/status/a/b", urls));
  CHECK(kumaState(1) == State::Nominal && kumaState(0) == State::Error);
  CHECK(kumaState(2) == State::Unknown && kumaState(3) == State::Unknown);

  if (failures == 0) std::printf("status: alle Prüfungen bestanden\n");
  return failures == 0 ? 0 : 1;
}
