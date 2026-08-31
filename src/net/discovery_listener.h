/**
 * @file      discovery_listener.h
 * @brief     UDP beacon listener and active client tracker for entt_visualizer
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_DISCOVERY_LISTENER_H_
#define ENTT_DINO_SRC_NET_DISCOVERY_LISTENER_H_

#include "net/packet.h"
#include "net/socket.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace omg::net {

struct DiscoveredClient {
  std::string app_name{"entt_dino"};
  uint32_t pid{0};
  SocketAddress address;
  uint16_t tcp_port{kDefaultServerPort};
  std::string current_scene{"Unknown"};
  uint32_t active_entities{0};
  double uptime_seconds{0.0};
  std::chrono::steady_clock::time_point last_seen;
  double last_seen_seconds_ago{0.0};
  bool is_stale{false};
};

class DiscoveryListener {
 public:
  DiscoveryListener();
  ~DiscoveryListener();

  DiscoveryListener(const DiscoveryListener&) = delete;
  DiscoveryListener& operator=(const DiscoveryListener&) = delete;

  bool Start(uint16_t listen_port = kDefaultDiscoveryPort);
  void Stop();
  bool IsRunning() const { return running_.load(); }

  std::vector<DiscoveredClient> GetDiscoveredClients();
  void ClearClients();

 private:
  void ListenerThreadLoop();

  UdpSocket socket_;
  uint16_t listen_port_{kDefaultDiscoveryPort};

  std::atomic<bool> running_{false};
  std::thread worker_thread_;

  std::mutex clients_mutex_;
  // Keyed by process and port identifier string (e.g., "<pid>:<tcp_port>")
  std::map<std::string, DiscoveredClient> clients_;
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_DISCOVERY_LISTENER_H_
