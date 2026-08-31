/**
 * @file      discovery_broadcaster.h
 * @brief     UDP beacon broadcaster for advertising entt_dino instances
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_DISCOVERY_BROADCASTER_H_
#define ENTT_DINO_SRC_NET_DISCOVERY_BROADCASTER_H_

#include "net/packet.h"
#include "net/socket.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>

namespace omg::net {

class DiscoveryBroadcaster {
 public:
  DiscoveryBroadcaster();
  ~DiscoveryBroadcaster();

  DiscoveryBroadcaster(const DiscoveryBroadcaster&) = delete;
  DiscoveryBroadcaster& operator=(const DiscoveryBroadcaster&) = delete;

  bool Start(uint16_t broadcast_port = kDefaultDiscoveryPort,
             uint16_t advertised_tcp_port = kDefaultServerPort);
  void Stop();
  bool IsRunning() const { return running_.load(); }

  void UpdateMetadata(const std::string& scene_name,
                      uint32_t active_entities,
                      double uptime_seconds);

 private:
  void BroadcastThreadLoop();

  UdpSocket socket_;
  uint16_t broadcast_port_{kDefaultDiscoveryPort};
  uint16_t advertised_tcp_port_{kDefaultServerPort};

  std::atomic<bool> running_{false};
  std::thread worker_thread_;

  std::mutex metadata_mutex_;
  DiscoveryBeaconPayload payload_;
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_DISCOVERY_BROADCASTER_H_
