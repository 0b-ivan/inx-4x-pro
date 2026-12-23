#pragma once
// Gerade genug Arduino, damit SecureClient.cpp auf dem Host übersetzt.
#include <unistd.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

inline uint32_t millis() {
  using namespace std::chrono;
  return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
inline void delay(uint32_t ms) { usleep(ms * 1000); }

struct SerialStub {
  explicit operator bool() const { return false; }
  template <typename... Args>
  void printf(const char*, Args...) {}
  void println(const char*) {}
};
inline SerialStub Serial;

struct EspStub {
  unsigned getFreeHeap() const { return 0; }
};
inline EspStub ESP;

struct IPAddress {
  uint8_t b[4] = {};
  uint8_t operator[](int i) const { return b[i]; }
};
