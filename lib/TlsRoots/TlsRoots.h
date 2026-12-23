#pragma once

namespace tlsroots {

// PEM-Bündel für wolfSSL: die eingebauten öffentlichen Wurzeln plus, falls
// vorhanden, die eigenen aus /.crosspoint/tls-roots.pem. Der Zeiger bleibt bis
// zum Neustart gültig.
const char* bundle();

// Zertifikate haben ein Ablaufdatum. Steht die Systemzeit noch auf 1970 (keine
// oder leere RTC), holt diese Funktion die Zeit per NTP. Blockiert höchstens 8 s.
void ensureClock();

}  // namespace tlsroots
