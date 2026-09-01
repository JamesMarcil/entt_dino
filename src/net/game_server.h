/**
 * @file      game_server.h
 * @brief     TCP server and telemetry streaming engine for entt_dino
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_GAME_SERVER_H_
#define ENTT_DINO_SRC_NET_GAME_SERVER_H_

#include "net/discovery_broadcaster.h"
#include "net/packet.h"
#include "net/socket.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace omg::net {

class GameServer {
 public:
  GameServer();
  ~GameServer();

  GameServer(const GameServer&) = delete;
  GameServer& operator=(const GameServer&) = delete;

  bool Start(uint16_t tcp_port = kDefaultServerPort,
             uint16_t broadcast_port = kDefaultDiscoveryPort);
  void Stop();
  bool IsRunning() const { return running_.load(); }

  void PublishSystemGraph(const SystemGraphSnapshotPayload& snapshot);
  void PublishSparseSetSnapshot(const SparseSetSnapshotPayload& snapshot);
  void PublishSparseSetDelta(const SparseSetDeltaPayload& delta);
  void PublishContextSnapshot(const ContextSnapshotPayload& snapshot);
  void PublishContextDelta(const ContextDeltaPayload& delta);
  void UpdateDiscoveryMetadata(const std::string& scene_name,
                               uint32_t active_entities,
                               double elapsed_seconds);

  bool IsClientConnected() const { return client_connected_.load(); }
  uint16_t listening_port() const { return listening_port_; }
  std::string connected_client_ip() const;

 private:
  void WorkerThreadLoop();
  void HandleClientConnection();
  bool ProcessIncomingClientData(std::vector<uint8_t>& recv_buffer);

  DiscoveryBroadcaster broadcaster_;
  TcpListener listener_;
  TcpStream client_stream_;

  uint16_t listening_port_{kDefaultServerPort};
  uint16_t broadcast_port_{kDefaultDiscoveryPort};

  std::atomic<bool> running_{false};
  std::atomic<bool> client_connected_{false};
  std::thread worker_thread_;

  mutable std::mutex snapshot_mutex_;
  SystemGraphSnapshotPayload cached_system_graph_;
  std::atomic<bool> has_pending_system_graph_send_{false};

  mutable std::mutex sparse_snapshot_mutex_;
  SparseSetSnapshotPayload cached_sparse_snapshot_;
  std::atomic<bool> has_pending_sparse_snapshot_send_{false};

  mutable std::mutex sparse_delta_mutex_;
  std::vector<SparseSetDeltaPayload> pending_sparse_deltas_;

  mutable std::mutex context_snapshot_mutex_;
  ContextSnapshotPayload cached_context_snapshot_;
  std::atomic<bool> has_pending_context_snapshot_send_{false};

  mutable std::mutex context_delta_mutex_;
  std::vector<ContextDeltaPayload> pending_context_deltas_;

  mutable std::mutex client_info_mutex_;
  std::string connected_client_ip_;
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_GAME_SERVER_H_
