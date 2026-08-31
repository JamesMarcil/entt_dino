/**
 * @file      socket_address.h
 * @brief     IPv4 socket address abstraction
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_SOCKET_ADDRESS_H_
#define ENTT_DINO_SRC_NET_SOCKET_ADDRESS_H_

#include "net/net_common.h"

#include <cstdint>
#include <string>

namespace omg::net {

class SocketAddress {
 public:
  SocketAddress();
  SocketAddress(const std::string& ip, uint16_t port);
  explicit SocketAddress(const sockaddr_in& address);

  static SocketAddress Any(uint16_t port);
  static SocketAddress Broadcast(uint16_t port);
  static SocketAddress Loopback(uint16_t port);

  std::string ip() const;
  uint16_t port() const;
  std::string ToString() const;

  const sockaddr* sockaddr_ptr() const;
  sockaddr* sockaddr_ptr();
  static constexpr size_t sockaddr_len() { return sizeof(sockaddr_in); }

  bool operator==(const SocketAddress& other) const;
  bool operator!=(const SocketAddress& other) const;

 private:
  sockaddr_in addr_{};
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_SOCKET_ADDRESS_H_
