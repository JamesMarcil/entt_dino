/**
 * @file      connection_visualizer.h
 * @brief     Dear ImGui interface for network connection management and telemetry monitoring
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_CONNECTION_VISUALIZER_H_
#define ENTT_DINO_SRC_NET_CONNECTION_VISUALIZER_H_

#include "net/discovery_listener.h"
#include "net/packet.h"
#include "net/visualizer_client.h"

#include <array>
#include <deque>
#include <string>
#include <vector>

namespace omg::net {

class ConnectionVisualizer {
 public:
  ConnectionVisualizer();
  ~ConnectionVisualizer() = default;

  void Render(DiscoveryListener& listener, VisualizerClient& client, bool* is_open = nullptr);

 private:
  void RenderSummaryBar(VisualizerClient& client);
  void RenderDiscoveredClientsTable(DiscoveryListener& listener, VisualizerClient& client);
  void RenderManualConnectionForm(VisualizerClient& client);
  void RenderTelemetryStream(VisualizerClient& client);

  char host_input_buf_[128]{"127.0.0.1"};
  int port_input_{kDefaultServerPort};
  bool auto_scroll_{true};
  bool auto_discover_active_{true};

  // Recent history of received dummy telemetry packets
  std::deque<DummyTelemetryPayload> telemetry_history_;
  static constexpr size_t kMaxTelemetryHistory = 100;
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_CONNECTION_VISUALIZER_H_
