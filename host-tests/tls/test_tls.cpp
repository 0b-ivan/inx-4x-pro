// Prüft die Zertifikatsprüfung der Firmware gegen einen echten TLS-Server.
//   test_tls roots                      -> eingebaute Wurzeln ladbar
//   test_tls redirect                   -> Weiterleitungsregeln
//   test_tls connect <port> <host> <ca> -> Exit 0, wenn der Handshake gelingt
#include <RedirectPolicy.h>
#include <SecureClient.h>
#include <TlsRootsData.h>
#include <wolfssl/ssl.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

static int failures = 0;
#define CHECK(x)                                                  \
  do {                                                            \
    if (!(x)) {                                                   \
      std::cerr << "FEHLER: " #x " (Zeile " << __LINE__ << ")\n"; \
      ++failures;                                                 \
    }                                                             \
  } while (0)

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  wolfSSL_Init();

  if (mode == "roots") {
    // Zertifikat für Zertifikat: beim Laden am Stück bliebe ein Fehler in der Mitte unklar.
    const std::string all = tlsroots::kPublicRoots;
    const std::string end = "-----END CERTIFICATE-----\n";
    int count = 0;
    for (size_t pos = 0, next; (next = all.find(end, pos)) != std::string::npos; pos = next + end.size()) {
      const std::string one = all.substr(pos, next + end.size() - pos);
      WOLFSSL_CTX* ctx = wolfSSL_CTX_new(wolfSSLv23_client_method());
      const int rc = wolfSSL_CTX_load_verify_buffer(ctx, reinterpret_cast<const unsigned char*>(one.data()), one.size(),
                                                    WOLFSSL_FILETYPE_PEM);
      if (rc != WOLFSSL_SUCCESS) {
        std::cerr << "FEHLER: Wurzel " << count << " nicht ladbar (" << rc << ")\n";
        ++failures;
      }
      wolfSSL_CTX_free(ctx);
      ++count;
    }
    CHECK(count >= 15);
    // So lädt das Gerät: alles in einem Puffer.
    WOLFSSL_CTX* bundle = wolfSSL_CTX_new(wolfSSLv23_client_method());
    CHECK(wolfSSL_CTX_load_verify_buffer(bundle, reinterpret_cast<const unsigned char*>(all.data()), all.size(),
                                         WOLFSSL_FILETYPE_PEM) == WOLFSSL_SUCCESS);
    wolfSSL_CTX_free(bundle);
    std::cout << count << " Wurzeln geladen\n";
  } else if (mode == "redirect") {
    using namespace tlsroots;
    CHECK(redirectAllowed("https://a.de/x", "https://b.de/y"));
    CHECK(redirectAllowed("http://a.de/x", "http://b.de/y"));
    CHECK(redirectAllowed("http://a.de/x", "https://a.de/x"));
    CHECK(!redirectAllowed("https://a.de/x", "http://a.de/x"));
    CHECK(!redirectAllowed("HTTPS://a.de/x", "http://a.de/x"));
    CHECK(mayForwardCredentials("https://a.de/x", "https://a.de/y"));
    CHECK(mayForwardCredentials("http://a.de/x", "https://a.de/x"));
    CHECK(!mayForwardCredentials("https://a.de/x", "https://b.de/x"));
    CHECK(!mayForwardCredentials("https://a.de/x", "http://a.de/x"));
    CHECK(!mayForwardCredentials("https://a.de/x", "https://a.de.evil.net/x"));
    CHECK(!mayForwardCredentials("https://a.de/x", "https://a.de:8443/x"));
    CHECK(!mayForwardCredentials("https://a.de", "https://a.de@evil.net/x"));
  } else if (mode == "connect" && argc == 5) {
    std::ifstream in(argv[4]);
    std::stringstream ca;
    ca << in.rdbuf();
    const std::string pem = ca.str();
    freeink::SecureClient client;
    client.setCACert(pem.c_str());
    client.setTimeout(3000);
    return client.connect(argv[3], static_cast<uint16_t>(std::atoi(argv[2]))) ? 0 : 1;
  } else {
    std::cerr << "Aufruf: test_tls roots|redirect|connect\n";
    return 2;
  }
  return failures ? 1 : 0;
}
