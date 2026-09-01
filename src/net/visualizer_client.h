/**
 * @file      visualizer_client.h
 * @brief     TCP client engine for connecting entt_visualizer to entt_dino
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_VISUALIZER_CLIENT_H_
#define ENTT_DINO_SRC_NET_VISUALIZER_CLIENT_H_

#include "net/packet.h"
#include "net/socket.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace omg {
class SystemGraph;
class SparseSetModel;
class ContextModel;
}  // namespace omg

namespace omg::net {

enum class ConnectionState {
  Disconnected,
  Connecting,
  Connected,
  Disconnecting,
  ConnectionError,
};

const char* ConnectionStateToString(ConnectionState state);

class VisualizerClient {
 public:
  VisualizerClient();
  ~VisualizerClient();

  VisualizerClient(const VisualizerClient&) = delete;
  VisualizerClient& operator=(const VisualizerClient&) = delete;

  bool Connect(const std::string& host, uint16_t port);
  void Disconnect();

  ConnectionState state() const { return state_.load(); }
  bool IsConnected() const { return state_.load() == ConnectionState::Connected; }

  // Poll for newly received SystemGraph snapshots (called by UI thread):
  bool PollSystemGraph(omg::SystemGraph& out_graph);
  bool has_system_graph() const { return has_system_graph_.load(); }

  // Poll for newly received SparseSet snapshots and deltas (called by UI thread):
  bool PollSparseSetUpdates(omg::SparseSetModel& model);
  bool has_sparse_set_data() const { return has_sparse_set_data_.load(); }
  void RequestSparseSetResync();

  // Poll for newly received Context snapshots and deltas (called by UI thread):
  bool PollContextUpdates(omg::ContextModel& model);
  bool has_context_data() const { return has_context_data_.load(); }
  void RequestContextResync();

  void SendPing();

  double ping_ms() const { return ping_ms_.load(); }
  uint64_t total_packets_received() const { return total_packets_received_.load(); }
  uint64_t total_bytes_received() const { return total_bytes_received_.load(); }
  double packets_per_second() const { return packets_per_second_.load(); }
  std::string connected_host() const;
  uint16_t connected_port() const { return connected_port_.load(); }
  std::string last_error_message() const;

 private:
  void ReceiverThreadLoop(const std::string& host, uint16_t port);
  bool ProcessIncomingStreamData(std::vector<uint8_t>& recv_buffer);

  TcpStream stream_;
  std::atomic<ConnectionState> state_{ConnectionState::Disconnected};
  std::atomic<bool> worker_running_{false};
  std::thread worker_thread_;

  mutable std::mutex system_graph_mutex_;
  SystemGraphSnapshotPayload latest_system_graph_;
  std::atomic<bool> has_new_system_graph_{false};
  std::atomic<bool> has_system_graph_{false};

  mutable std::mutex sparse_set_mutex_;
  std::vector<SparseSetSnapshotPayload> incoming_sparse_snapshots_;
  std::vector<SparseSetDeltaPayload> incoming_sparse_deltas_;
  std::atomic<bool> has_sparse_set_data_{false};
  std::atomic<bool> resync_requested_{false};

  mutable std::mutex context_mutex_;
  std::vector<ContextSnapshotPayload> incoming_context_snapshots_;
  std::vector<ContextDeltaPayload> incoming_context_deltas_;
  std::atomic<bool> has_context_data_{false};
  std::atomic<bool> context_resync_requested_{false};

  std::atomic<double> ping_ms_{0.0};
  std::atomic<uint64_t> total_packets_received_{0};
  std::atomic<uint64_t> total_bytes_received_{0};
  std::atomic<double> packets_per_second_{0.0};
  std::atomic<uint16_t> connected_port_{0};

  mutable std::mutex info_mutex_;
  std::string connected_host_;
  std::string last_error_message_;
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_VISUALIZER_CLIENT_H_
