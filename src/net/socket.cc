/**
 * @file      socket.cc
 * @brief     RAII socket wrappers for UDP and TCP network communication implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/socket.h"

#include <spdlog/spdlog.h>

namespace omg::net {

namespace {

void CloseSocketHandle(SocketHandle& s) {
  if (s != kInvalidSocket) {
#if defined(_WIN32) || defined(_WIN64)
    closesocket(s);
#else
    close(s);
#endif
    s = kInvalidSocket;
  }
}

bool SetSocketNonBlocking(SocketHandle s, bool enable) {
  if (s == kInvalidSocket) return false;
#if defined(_WIN32) || defined(_WIN64)
  u_long mode = enable ? 1 : 0;
  return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
  int flags = fcntl(s, F_GETFL, 0);
  if (flags == -1) return false;
  flags = enable ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
  return fcntl(s, F_SETFL, flags) == 0;
#endif
}

}  // namespace

// ============================================================================
// UdpSocket Implementation
// ============================================================================

UdpSocket::UdpSocket() = default;

UdpSocket::~UdpSocket() {
  Close();
}

UdpSocket::UdpSocket(UdpSocket&& other) noexcept : handle_(other.handle_) {
  other.handle_ = kInvalidSocket;
}

UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    other.handle_ = kInvalidSocket;
  }
  return *this;
}

bool UdpSocket::Open() {
  Close();
  NetInit::Initialize();
  handle_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (handle_ == kInvalidSocket) {
    spdlog::error("UdpSocket::Open failed: {}", NetInit::GetLastErrorMessage());
    return false;
  }
  return true;
}

bool UdpSocket::Bind(uint16_t port) {
  if (!IsValid() && !Open()) {
    return false;
  }

  SetReuseAddress(true);

  SocketAddress sa = SocketAddress::Any(port);
  if (bind(handle_, sa.sockaddr_ptr(), static_cast<int>(SocketAddress::sockaddr_len())) == kSocketError) {
    spdlog::error("UdpSocket::Bind to port {} failed: {}", port, NetInit::GetLastErrorMessage());
    return false;
  }
  return true;
}

bool UdpSocket::SetBroadcast(bool enable) {
  if (!IsValid()) return false;
  int opt = enable ? 1 : 0;
  return setsockopt(handle_, SOL_SOCKET, SO_BROADCAST,
                    reinterpret_cast<const char*>(&opt), sizeof(opt)) == 0;
}

bool UdpSocket::SetReuseAddress(bool enable) {
  if (!IsValid()) return false;
  int opt = enable ? 1 : 0;
  return setsockopt(handle_, SOL_SOCKET, SO_REUSEADDR,
                    reinterpret_cast<const char*>(&opt), sizeof(opt)) == 0;
}

bool UdpSocket::SetNonBlocking(bool enable) {
  return SetSocketNonBlocking(handle_, enable);
}

bool UdpSocket::SetReceiveTimeout(int timeout_ms) {
  if (!IsValid()) return false;
#if defined(_WIN32) || defined(_WIN64)
  DWORD tv = timeout_ms;
  return setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO,
                    reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#else
  struct timeval tv;
  tv.tv_sec = timeout_ms / 1000;
  tv.tv_usec = (timeout_ms % 1000) * 1000;
  return setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO,
                    reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#endif
}

int UdpSocket::SendTo(const void* data, size_t len, const SocketAddress& dest) {
  if (!IsValid()) return -1;
  return sendto(handle_, reinterpret_cast<const char*>(data), static_cast<int>(len), 0,
                dest.sockaddr_ptr(), static_cast<int>(SocketAddress::sockaddr_len()));
}

int UdpSocket::RecvFrom(void* buffer, size_t max_len, SocketAddress& out_sender) {
  if (!IsValid()) return -1;
  sockaddr_in from_addr{};
  int from_len = sizeof(from_addr);
  int bytes_read = recvfrom(handle_, reinterpret_cast<char*>(buffer), static_cast<int>(max_len), 0,
                            reinterpret_cast<sockaddr*>(&from_addr), &from_len);
  if (bytes_read > 0) {
    out_sender = SocketAddress(from_addr);
  }
  return bytes_read;
}

void UdpSocket::Close() {
  CloseSocketHandle(handle_);
}

// ============================================================================
// TcpListener Implementation
// ============================================================================

TcpListener::TcpListener() = default;

TcpListener::~TcpListener() {
  Close();
}

TcpListener::TcpListener(TcpListener&& other) noexcept
    : handle_(other.handle_), local_port_(other.local_port_) {
  other.handle_ = kInvalidSocket;
  other.local_port_ = 0;
}

TcpListener& TcpListener::operator=(TcpListener&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    local_port_ = other.local_port_;
    other.handle_ = kInvalidSocket;
    other.local_port_ = 0;
  }
  return *this;
}

bool TcpListener::Listen(uint16_t port, int backlog) {
  Close();
  NetInit::Initialize();
  handle_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (handle_ == kInvalidSocket) {
    spdlog::error("TcpListener::Listen failed to create socket: {}", NetInit::GetLastErrorMessage());
    return false;
  }

  SetReuseAddress(true);

  SocketAddress sa = SocketAddress::Any(port);
  if (bind(handle_, sa.sockaddr_ptr(), static_cast<int>(SocketAddress::sockaddr_len())) == kSocketError) {
    spdlog::error("TcpListener::Listen bind failed on port {}: {}", port, NetInit::GetLastErrorMessage());
    Close();
    return false;
  }

  if (listen(handle_, backlog) == kSocketError) {
    spdlog::error("TcpListener::Listen listen failed: {}", NetInit::GetLastErrorMessage());
    Close();
    return false;
  }

  local_port_ = port;
  return true;
}

bool TcpListener::Accept(TcpStream& out_stream, SocketAddress& out_client_addr) {
  if (!IsValid()) return false;
  sockaddr_in client_addr{};
  int client_len = sizeof(client_addr);
  SocketHandle client_sock = accept(handle_, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
  if (client_sock == kInvalidSocket) {
    return false;
  }

  out_client_addr = SocketAddress(client_addr);
  out_stream = TcpStream(client_sock, out_client_addr);
  return true;
}

bool TcpListener::SetReuseAddress(bool enable) {
  if (!IsValid()) return false;
  int opt = enable ? 1 : 0;
  return setsockopt(handle_, SOL_SOCKET, SO_REUSEADDR,
                    reinterpret_cast<const char*>(&opt), sizeof(opt)) == 0;
}

bool TcpListener::SetNonBlocking(bool enable) {
  return SetSocketNonBlocking(handle_, enable);
}

void TcpListener::Close() {
  CloseSocketHandle(handle_);
  local_port_ = 0;
}

// ============================================================================
// TcpStream Implementation
// ============================================================================

TcpStream::TcpStream() = default;

TcpStream::TcpStream(SocketHandle handle, const SocketAddress& peer_addr)
    : handle_(handle), peer_addr_(peer_addr) {
  SetNoDelay(true);
}

TcpStream::~TcpStream() {
  Close();
}

TcpStream::TcpStream(TcpStream&& other) noexcept
    : handle_(other.handle_), peer_addr_(other.peer_addr_) {
  other.handle_ = kInvalidSocket;
}

TcpStream& TcpStream::operator=(TcpStream&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    peer_addr_ = other.peer_addr_;
    other.handle_ = kInvalidSocket;
  }
  return *this;
}

bool TcpStream::Connect(const SocketAddress& address, int timeout_ms) {
  Close();
  NetInit::Initialize();
  handle_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (handle_ == kInvalidSocket) {
    spdlog::error("TcpStream::Connect failed to create socket: {}", NetInit::GetLastErrorMessage());
    return false;
  }

  SetNoDelay(true);

  if (timeout_ms <= 0) {
    if (connect(handle_, address.sockaddr_ptr(), static_cast<int>(SocketAddress::sockaddr_len())) == kSocketError) {
      spdlog::error("TcpStream::Connect failed: {}", NetInit::GetLastErrorMessage());
      Close();
      return false;
    }
  } else {
    // Non-blocking connect with select timeout
    SetNonBlocking(true);
    int res = connect(handle_, address.sockaddr_ptr(), static_cast<int>(SocketAddress::sockaddr_len()));
    if (res == kSocketError) {
      int err = NetInit::GetLastError();
#if defined(_WIN32) || defined(_WIN64)
      if (err != WSAEWOULDBLOCK) {
#else
      if (err != EINPROGRESS) {
#endif
        spdlog::warn("TcpStream::Connect initial connect returned error: {}", NetInit::GetLastErrorMessage());
        Close();
        return false;
      }

      fd_set write_fds;
      FD_ZERO(&write_fds);
      FD_SET(handle_, &write_fds);

      timeval tv{};
      tv.tv_sec = timeout_ms / 1000;
      tv.tv_usec = (timeout_ms % 1000) * 1000;

      int select_res = select(static_cast<int>(handle_ + 1), nullptr, &write_fds, nullptr, &tv);
      if (select_res <= 0) {
        spdlog::warn("TcpStream::Connect timed out after {} ms", timeout_ms);
        Close();
        return false;
      }

      // Verify connection success via SO_ERROR
      int sock_err = 0;
      int opt_len = sizeof(sock_err);
      if (getsockopt(handle_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&sock_err), &opt_len) != 0 || sock_err != 0) {
        spdlog::warn("TcpStream::Connect failed on socket check: error {}", sock_err);
        Close();
        return false;
      }
    }
    SetNonBlocking(false);
  }

  peer_addr_ = address;
  return true;
}

int TcpStream::Send(const void* data, size_t len) {
  if (!IsValid()) return -1;
  return send(handle_, reinterpret_cast<const char*>(data), static_cast<int>(len), 0);
}

int TcpStream::Recv(void* buffer, size_t max_len) {
  if (!IsValid()) return -1;
  return recv(handle_, reinterpret_cast<char*>(buffer), static_cast<int>(max_len), 0);
}

bool TcpStream::SetNonBlocking(bool enable) {
  return SetSocketNonBlocking(handle_, enable);
}

bool TcpStream::SetNoDelay(bool enable) {
  if (!IsValid()) return false;
  int opt = enable ? 1 : 0;
  return setsockopt(handle_, IPPROTO_TCP, TCP_NODELAY,
                    reinterpret_cast<const char*>(&opt), sizeof(opt)) == 0;
}

bool TcpStream::SetReceiveTimeout(int timeout_ms) {
  if (!IsValid()) return false;
#if defined(_WIN32) || defined(_WIN64)
  DWORD tv = timeout_ms;
  return setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO,
                    reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#else
  struct timeval tv;
  tv.tv_sec = timeout_ms / 1000;
  tv.tv_usec = (timeout_ms % 1000) * 1000;
  return setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO,
                    reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#endif
}

bool TcpStream::SetSendTimeout(int timeout_ms) {
  if (!IsValid()) return false;
#if defined(_WIN32) || defined(_WIN64)
  DWORD tv = timeout_ms;
  return setsockopt(handle_, SOL_SOCKET, SO_SNDTIMEO,
                    reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#else
  struct timeval tv;
  tv.tv_sec = timeout_ms / 1000;
  tv.tv_usec = (timeout_ms % 1000) * 1000;
  return setsockopt(handle_, SOL_SOCKET, SO_SNDTIMEO,
                    reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#endif
}

void TcpStream::Close() {
  CloseSocketHandle(handle_);
  peer_addr_ = SocketAddress{};
}

}  // namespace omg::net
