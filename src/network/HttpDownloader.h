#pragma once
#include <HalStorage.h>

#include <functional>
#include <string>

/**
 * HTTP-Client zum Abrufen und Herunterladen. https wird gegen die Wurzeln aus
 * TlsRoots samt Hostnamen geprüft, http bleibt für Server im eigenen Netz.
 */
class HttpDownloader {
 public:
  using ProgressCallback = std::function<void(size_t downloaded, size_t total)>;
  // Called with each body chunk as it arrives; return false to abort. Lets a
  // streaming parser consume the response without buffering the whole body.
  using DataCallback = std::function<bool(const uint8_t* data, size_t len)>;

  enum DownloadError {
    OK = 0,
    HTTP_ERROR,
    FILE_ERROR,
    ABORTED,
  };

  /**
   * Fetch text content from a URL with optional credentials.
   */
  // HTTP status of the last request, or 0 when it never got a response (DNS,
  // TLS, timeout). "Failed to fetch" reads the same for a dead server and for
  // a catalog that simply wants a password, so callers need to tell them
  // apart. Not thread-safe by design: one fetch runs at a time.
  static int lastStatus();
  // Ob der letzte Abruf bei einem anderen Host landete, als er begann.
  static bool lastLeftHost();

  // Zeitgrenze für die folgenden Abrufe, 0 stellt die Voreinstellung wieder her.
  static void setTimeoutMs(int timeoutMs);

  static bool fetchUrl(const std::string& url, std::string& outContent, const std::string& username = "",
                       const std::string& password = "");

  static bool fetchUrl(const std::string& url, Stream& stream, const std::string& username = "",
                       const std::string& password = "");

  /**
   * Stream the response body to onData as it arrives, without buffering it.
   */
  static bool fetchUrl(const std::string& url, const DataCallback& onData, const std::string& username = "",
                       const std::string& password = "");

  /**
   * Wie fetchUrl mit onData, aber mit Geräteschlüssel als Bearer-Kopfzeile. Mit
   * body wird daraus ein POST mit Formularfeldern. onData bekommt auch die
   * Antwort eines Fehlerstatus, den lastStatus() nennt.
   */
  static bool fetchWithKey(const std::string& url, const DataCallback& onData, const std::string& key,
                           const char* body = nullptr);

  /**
   * POST mit JSON-Rumpf und Bearer-Token. onData bekommt die Antwort.
   */
  static bool postJson(const std::string& url, const char* json, const std::string& token, const DataCallback& onData);

  // "Pagination"-Kopfzeile der letzten Antwort, leer ohne (im Simulator immer).
  static const std::string& lastPagination();

  /**
   * Download a file to the SD card with optional credentials.
   */
  static DownloadError downloadToFile(const std::string& url, const std::string& destPath,
                                      ProgressCallback progress = nullptr, bool* cancelFlag = nullptr,
                                      const std::string& username = "", const std::string& password = "");
};
