#pragma once

#include <vector>

#include "StatusCore.h"

namespace svcstatus {

// Fragt einen Endpunkt ab und hängt an, was er meldet: die Monitore einer
// Statusseite von Uptime Kuma, die Liste einer Gatus-Instanz oder eines {"services": [...]}-Dokuments, sonst einen Eintrag
// für den Endpunkt selbst. Blockiert; WLAN muss verbunden sein.
void check(const Target& target, std::vector<Service>& out);

}  // namespace svcstatus
