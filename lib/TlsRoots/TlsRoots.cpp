#include "TlsRoots.h"

#include <HalStorage.h>
#include <Logging.h>

#include <string>

#include "TlsRootsData.h"

#ifndef SIMULATOR
#include <Arduino.h>
#include <esp_sntp.h>

#include <ctime>
#endif

namespace tlsroots {
namespace {
constexpr char USER_ROOTS_PATH[] = "/.crosspoint/tls-roots.pem";
constexpr size_t MAX_USER_ROOTS = 64 * 1024;
}  // namespace

const char* bundle() {
  static std::string combined;
  static bool probed = false;
  if (!probed) {
    probed = true;
    HalFile file;
    if (Storage.openFileForRead("TLS", USER_ROOTS_PATH, file)) {
      const size_t size = file.size();
      if (size > 0 && size < MAX_USER_ROOTS) {
        std::string user(size, '\0');
        if (file.read(reinterpret_cast<uint8_t*>(user.data()), size) == static_cast<int>(size) &&
            user.find("-----BEGIN CERTIFICATE-----") != std::string::npos) {
          combined.reserve(sizeof(kPublicRoots) + size);
          combined = kPublicRoots;
          combined += user;
          LOG_INF("TLS", "eigene Wurzelzertifikate geladen (%u Bytes)", static_cast<unsigned>(size));
        } else {
          LOG_ERR("TLS", "%s ist keine lesbare PEM-Datei", USER_ROOTS_PATH);
        }
      } else {
        LOG_ERR("TLS", "%s: Größe %u abgelehnt", USER_ROOTS_PATH, static_cast<unsigned>(size));
      }
    }
  }
  return combined.empty() ? kPublicRoots : combined.c_str();
}

void ensureClock() {
#ifndef SIMULATOR
  constexpr time_t PLAUSIBLE_EPOCH = 1767225600;  // 2026-01-01
  if (time(nullptr) >= PLAUSIBLE_EPOCH) return;

  LOG_INF("TLS", "Systemzeit unbrauchbar, hole sie per NTP");
  if (esp_sntp_enabled()) esp_sntp_stop();
  configTzTime("UTC0", "pool.ntp.org", "time.nist.gov");
  for (int i = 0; i < 80 && time(nullptr) < PLAUSIBLE_EPOCH; ++i) delay(100);
  esp_sntp_stop();
  if (time(nullptr) < PLAUSIBLE_EPOCH) LOG_ERR("TLS", "NTP ohne Antwort, Zertifikatsprüfung wird scheitern");
#endif
}

}  // namespace tlsroots
