/**
 * @file      socket_address.cc
 * @brief     IPv4 socket address abstraction implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/socket_address.h"

#include <cstring>
#include <sstream>

namespace omg::net {

SocketAddress::SocketAddress() {
  std::memset(&addr_, 0, sizeof(addr_));
  addr_.sin_family = AF_INET;
}

SocketAddress::SocketAddress(const std::string& ip, uint16_t port) {
  std::memset(&addr_, 0, sizeof(addr_));
  addr_.sin_family = AF_INET;
  addr_.sin_port = htons(port);
  inet_pton(AF_INET, ip.c_str(), &addr_.sin_addr);
}

SocketAddress::SocketAddress(const sockaddr_in& address) : addr_(address) {}

SocketAddress SocketAddress::Any(uint16_t port) {
  SocketAddress sa;
  sa.addr_.sin_family = AF_INET;
  sa.addr_.sin_addr.s_addr = htonl(INADDR_ANY);
  sa.addr_.sin_port = htons(port);
  return sa;
}

SocketAddress SocketAddress::Broadcast(uint16_t port) {
  SocketAddress sa;
  sa.addr_.sin_family = AF_INET;
  sa.addr_.sin_addr.s_addr = htonl(INADDR_BROADCAST);
  sa.addr_.sin_port = htons(port);
  return sa;
}

SocketAddress SocketAddress::Loopback(uint16_t port) {
  SocketAddress sa;
  sa.addr_.sin_family = AF_INET;
  sa.addr_.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  sa.addr_.sin_port = htons(port);
  return sa;
}

std::string SocketAddress::ip() const {
  char buf[INET_ADDRSTRLEN] = {0};
  inet_ntop(AF_INET, &addr_.sin_addr, buf, INET_ADDRSTRLEN);
  return std::string(buf);
}

uint16_t SocketAddress::port() const {
  return ntohs(addr_.sin_port);
}

std::string SocketAddress::ToString() const {
  std::ostringstream oss;
  oss << ip() << ":" << port();
  return oss.str();
}

const sockaddr* SocketAddress::sockaddr_ptr() const {
  return reinterpret_cast<const sockaddr*>(&addr_);
}

sockaddr* SocketAddress::sockaddr_ptr() {
  return reinterpret_cast<sockaddr*>(&addr_);
}

bool SocketAddress::operator==(const SocketAddress& other) const {
  return addr_.sin_port == other.addr_.sin_port &&
         addr_.sin_addr.s_addr == other.addr_.sin_addr.s_addr &&
         addr_.sin_family == other.addr_.sin_family;
}

bool SocketAddress::operator!=(const SocketAddress& other) const {
  return !(*this == other);
}

}  // namespace omg::net
