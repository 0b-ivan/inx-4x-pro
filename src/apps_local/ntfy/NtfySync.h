#pragma once

#include <string>
#include <vector>

#include "NtfyCore.h"

namespace ntfy {

struct FetchResult {
  bool ok = false;
  int status = 0;  // HTTP-Status, 0 ohne Antwort
  std::vector<Message> messages;
  std::string lastId;
};

// Blockiert bis zum Ende der Antwort. WLAN muss stehen.
FetchResult fetch(const std::string& server, const std::string& topics, const std::string& token,
                  const std::string& since);

}  // namespace ntfy
