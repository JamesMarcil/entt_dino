/**
 * @file      discovery_listener.cc
 * @brief     UDP beacon listener and active client tracker implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/discovery_listener.h"

#include <spdlog/spdlog.h>

namespace omg::net {

DiscoveryListener::DiscoveryListener() = default;

DiscoveryListener::~DiscoveryListener() {
  Stop();
}

bool DiscoveryListener::Start(uint16_t listen_port) {
  if (running_.load()) {
    return true;
  }

  listen_port_ = listen_port;

  if (!socket_.Open()) {
    spdlog::error("DiscoveryListener failed to open UDP socket");
    return false;
  }

  socket_.SetReuseAddress(true);
  if (!socket_.Bind(listen_port_)) {
    spdlog::error("DiscoveryListener failed to bind to UDP port {}", listen_port_);
    socket_.Close();
    return false;
  }

  socket_.SetReceiveTimeout(200);  // 200ms timeout for non-blocking loop

  running_.store(true);
  worker_thread_ = std::thread(&DiscoveryListener::ListenerThreadLoop, this);
  spdlog::info("DiscoveryListener started listening on UDP port {}", listen_port_);
  return true;
}

void DiscoveryListener::Stop() {
  if (!running_.exchange(false)) {
    return;
  }

  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }

  socket_.Close();
  spdlog::info("DiscoveryListener stopped");
}

void DiscoveryListener::ClearClients() {
  std::lock_guard<std::mutex> lock(clients_mutex_);
  clients_.clear();
}

std::vector<DiscoveredClient> DiscoveryListener::GetDiscoveredClients() {
  std::lock_guard<std::mutex> lock(clients_mutex_);
  auto now = std::chrono::steady_clock::now();

  std::vector<DiscoveredClient> list;
  list.reserve(clients_.size());

  for (auto it = clients_.begin(); it != clients_.end();) {
    double age_s = std::chrono::duration<double>(now - it->second.last_seen).count();
    it->second.last_seen_seconds_ago = age_s;
    it->second.is_stale = (age_s > 3.0);

    // If stale for over 10 seconds, remove from list
    if (age_s > 10.0) {
      it = clients_.erase(it);
    } else {
      list.push_back(it->second);
      ++it;
    }
  }

  return list;
}

void DiscoveryListener::ListenerThreadLoop() {
  std::vector<uint8_t> buffer(65536);

  while (running_.load()) {
    SocketAddress sender_addr;
    int bytes_read = socket_.RecvFrom(buffer.data(), buffer.size(), sender_addr);

    if (bytes_read >= static_cast<int>(sizeof(PacketHeader))) {
      PacketHeader header;
      if (PacketCodec::DecodeHeader(buffer.data(), bytes_read, header) &&
          header.message_type() == MessageType::DiscoveryBeacon) {
        nlohmann::json payload_json;
        if (PacketCodec::ParseJsonPayload(buffer.data() + sizeof(PacketHeader),
                                          header.payload_size, payload_json)) {
          DiscoveryBeaconPayload beacon = DiscoveryBeaconPayload::FromJson(payload_json);

          DiscoveredClient client;
          client.app_name = beacon.app_name;
          client.pid = beacon.pid;
          client.address = sender_addr;
          client.tcp_port = beacon.tcp_port;
          client.current_scene = beacon.current_scene;
          client.active_entities = beacon.active_entities;
          client.uptime_seconds = beacon.uptime_seconds;
          client.last_seen = std::chrono::steady_clock::now();
          client.last_seen_seconds_ago = 0.0;
          client.is_stale = false;

          std::string client_key = std::to_string(beacon.pid) + ":" +
                                   std::to_string(beacon.tcp_port);

          {
            std::lock_guard<std::mutex> lock(clients_mutex_);
            auto it = clients_.find(client_key);
            if (it != clients_.end()) {
              // If we already know this process via a non-loopback IP, don't overwrite with 127.0.0.1
              if (sender_addr.ip() == "127.0.0.1" && it->second.address.ip() != "127.0.0.1") {
                client.address = it->second.address;
              }
            }
            clients_[client_key] = client;
          }
        }
      }
    }
  }
}

}  // namespace omg::net
