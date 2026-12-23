#pragma once
// TCP-Transport über POSIX-Sockets. Jeder Name führt nach 127.0.0.1, so kann
// der Test beliebige Hostnamen gegen den lokalen Server prüfen.
#include <Arduino.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

class WiFiClient {
 public:
  ~WiFiClient() { stop(); }
  void setConnectionTimeout(uint32_t) {}
  int connect(const char*, uint16_t port) {
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
      stop();
      return 0;
    }
    return 1;
  }
  int write(const uint8_t* buf, size_t size) { return static_cast<int>(send(fd_, buf, size, MSG_NOSIGNAL)); }
  int available() {
    int n = 0;
    return fd_ >= 0 && ioctl(fd_, FIONREAD, &n) == 0 ? n : 0;
  }
  int read(uint8_t* buf, size_t size) { return static_cast<int>(recv(fd_, buf, size, 0)); }
  bool connected() {
    if (fd_ < 0) return false;
    char c;
    return recv(fd_, &c, 1, MSG_PEEK | MSG_DONTWAIT) != 0;
  }
  void stop() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
  }

 private:
  int fd_ = -1;
};
