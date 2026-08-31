/**
 * @file      discovery_broadcaster.cc
 * @brief     UDP beacon broadcaster implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/discovery_broadcaster.h"

#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <spdlog/spdlog.h>

namespace omg::net {

namespace {

uint32_t GetCurrentPid() {
#if defined(_WIN32) || defined(_WIN64)
  return static_cast<uint32_t>(GetCurrentProcessId());
#else
  return static_cast<uint32_t>(getpid());
#endif
}

uint64_t GetCurrentTimeMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

}  // namespace

DiscoveryBroadcaster::DiscoveryBroadcaster() {
  payload_.app_name = "entt_dino";
  payload_.pid = GetCurrentPid();
  payload_.tcp_port = kDefaultServerPort;
  payload_.current_scene = "Dinosaur";
}

DiscoveryBroadcaster::~DiscoveryBroadcaster() {
  Stop();
}

bool DiscoveryBroadcaster::Start(uint16_t broadcast_port, uint16_t advertised_tcp_port) {
  if (running_.load()) {
    return true;
  }

  broadcast_port_ = broadcast_port;
  advertised_tcp_port_ = advertised_tcp_port;

  if (!socket_.Open()) {
    spdlog::error("DiscoveryBroadcaster failed to open UDP socket");
    return false;
  }

  socket_.SetBroadcast(true);

  {
    std::lock_guard<std::mutex> lock(metadata_mutex_);
    payload_.tcp_port = advertised_tcp_port_;
    payload_.pid = GetCurrentPid();
  }

  running_.store(true);
  worker_thread_ = std::thread(&DiscoveryBroadcaster::BroadcastThreadLoop, this);
  spdlog::info("DiscoveryBroadcaster started (Broadcasting to port {}, Advertised TCP: {})",
               broadcast_port_, advertised_tcp_port_);
  return true;
}

void DiscoveryBroadcaster::Stop() {
  if (!running_.exchange(false)) {
    return;
  }

  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }

  socket_.Close();
  spdlog::info("DiscoveryBroadcaster stopped");
}

void DiscoveryBroadcaster::UpdateMetadata(const std::string& scene_name,
                                          uint32_t active_entities,
                                          double uptime_seconds) {
  std::lock_guard<std::mutex> lock(metadata_mutex_);
  payload_.current_scene = scene_name;
  payload_.active_entities = active_entities;
  payload_.uptime_seconds = uptime_seconds;
}

void DiscoveryBroadcaster::BroadcastThreadLoop() {
  SocketAddress broadcast_addr = SocketAddress::Broadcast(broadcast_port_);
  SocketAddress loopback_addr = SocketAddress::Loopback(broadcast_port_);

  while (running_.load()) {
    DiscoveryBeaconPayload current_payload;
    {
      std::lock_guard<std::mutex> lock(metadata_mutex_);
      payload_.timestamp_ms = GetCurrentTimeMs();
      current_payload = payload_;
    }

    std::vector<uint8_t> packet = PacketCodec::EncodePacket(
        MessageType::DiscoveryBeacon, current_payload.ToJson());

    // Broadcast across subnet and loopback
    socket_.SendTo(packet.data(), packet.size(), broadcast_addr);
    socket_.SendTo(packet.data(), packet.size(), loopback_addr);

    // Sleep for 500 ms (split into smaller slices for fast shutdown)
    for (int i = 0; i < 10 && running_.load(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }
}

}  // namespace omg::net
