/**
 * @file      net_common.cc
 * @brief     Platform networking types and WinSock2 initialization implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/net_common.h"

#include <spdlog/spdlog.h>

namespace omg::net {

bool NetInit::is_initialized_ = false;

bool NetInit::Initialize() {
  if (is_initialized_) {
    return true;
  }

#if defined(_WIN32) || defined(_WIN64)
  WSADATA wsa_data;
  int result = WSAStartup(MAKEWORD(2, 2), &wsa_data);
  if (result != 0) {
    spdlog::error("WSAStartup failed with error code: {}", result);
    return false;
  }
  spdlog::debug("WinSock2 initialized successfully");
#endif

  is_initialized_ = true;
  return true;
}

void NetInit::Shutdown() {
  if (!is_initialized_) {
    return;
  }

#if defined(_WIN32) || defined(_WIN64)
  WSACleanup();
  spdlog::debug("WinSock2 cleaned up successfully");
#endif

  is_initialized_ = false;
}

int NetInit::GetLastError() {
#if defined(_WIN32) || defined(_WIN64)
  return WSAGetLastError();
#else
  return errno;
#endif
}

std::string NetInit::GetLastErrorMessage() {
  int err = GetLastError();
#if defined(_WIN32) || defined(_WIN64)
  char* msg_buf = nullptr;
  size_t size = FormatMessageA(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
      reinterpret_cast<LPSTR>(&msg_buf), 0, nullptr);
  std::string message(msg_buf, size);
  LocalFree(msg_buf);
  while (!message.empty() && (message.back() == '\r' || message.back() == '\n')) {
    message.pop_back();
  }
  return message.empty() ? ("Error " + std::to_string(err)) : message;
#else
  return strerror(err);
#endif
}

}  // namespace omg::net
