/**
 * @file      net_common.h
 * @brief     Platform networking types and WinSock2 initialization
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_NET_COMMON_H_
#define ENTT_DINO_SRC_NET_NET_COMMON_H_

#if defined(_WIN32) || defined(_WIN64)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef DrawText
#undef DrawText
#endif
#ifdef SendMessage
#undef SendMessage
#endif
#ifdef GetObject
#undef GetObject
#endif
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
constexpr int kSocketError = SOCKET_ERROR;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
constexpr int kSocketError = -1;
#endif

#include <cstdint>
#include <string>

namespace omg::net {

class NetInit {
 public:
  static bool Initialize();
  static void Shutdown();
  static int GetLastError();
  static std::string GetLastErrorMessage();

 private:
  static bool is_initialized_;
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_NET_COMMON_H_
