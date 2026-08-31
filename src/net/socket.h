/**
 * @file      socket.h
 * @brief     RAII socket wrappers for UDP and TCP network communication
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_SOCKET_H_
#define ENTT_DINO_SRC_NET_SOCKET_H_

#include "net/net_common.h"
#include "net/socket_address.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace omg::net {

class UdpSocket {
 public:
  UdpSocket();
  ~UdpSocket();

  UdpSocket(const UdpSocket&) = delete;
  UdpSocket& operator=(const UdpSocket&) = delete;

  UdpSocket(UdpSocket&& other) noexcept;
  UdpSocket& operator=(UdpSocket&& other) noexcept;

  bool Open();
  bool Bind(uint16_t port);
  bool SetBroadcast(bool enable);
  bool SetReuseAddress(bool enable);
  bool SetNonBlocking(bool enable);
  bool SetReceiveTimeout(int timeout_ms);

  int SendTo(const void* data, size_t len, const SocketAddress& dest);
  int RecvFrom(void* buffer, size_t max_len, SocketAddress& out_sender);

  void Close();
  bool IsValid() const { return handle_ != kInvalidSocket; }
  SocketHandle handle() const { return handle_; }

 private:
  SocketHandle handle_{kInvalidSocket};
};

class TcpStream;

class TcpListener {
 public:
  TcpListener();
  ~TcpListener();

  TcpListener(const TcpListener&) = delete;
  TcpListener& operator=(const TcpListener&) = delete;

  TcpListener(TcpListener&& other) noexcept;
  TcpListener& operator=(TcpListener&& other) noexcept;

  bool Listen(uint16_t port, int backlog = 4);
  bool Accept(TcpStream& out_stream, SocketAddress& out_client_addr);
  bool SetReuseAddress(bool enable);
  bool SetNonBlocking(bool enable);

  void Close();
  bool IsValid() const { return handle_ != kInvalidSocket; }
  SocketHandle handle() const { return handle_; }
  uint16_t local_port() const { return local_port_; }

 private:
  SocketHandle handle_{kInvalidSocket};
  uint16_t local_port_{0};
};

class TcpStream {
 public:
  TcpStream();
  explicit TcpStream(SocketHandle handle, const SocketAddress& peer_addr);
  ~TcpStream();

  TcpStream(const TcpStream&) = delete;
  TcpStream& operator=(const TcpStream&) = delete;

  TcpStream(TcpStream&& other) noexcept;
  TcpStream& operator=(TcpStream&& other) noexcept;

  bool Connect(const SocketAddress& address, int timeout_ms = 3000);
  int Send(const void* data, size_t len);
  int Recv(void* buffer, size_t max_len);

  bool SetNonBlocking(bool enable);
  bool SetNoDelay(bool enable);
  bool SetReceiveTimeout(int timeout_ms);
  bool SetSendTimeout(int timeout_ms);

  void Close();
  bool IsValid() const { return handle_ != kInvalidSocket; }
  SocketHandle handle() const { return handle_; }
  SocketAddress peer_address() const { return peer_addr_; }

 private:
  SocketHandle handle_{kInvalidSocket};
  SocketAddress peer_addr_{};
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_SOCKET_H_
