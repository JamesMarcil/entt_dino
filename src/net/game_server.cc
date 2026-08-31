/**
 * @file      game_server.cc
 * @brief     TCP server and telemetry streaming engine implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/game_server.h"

#include <chrono>
#include <spdlog/spdlog.h>

namespace omg::net {

namespace {

uint64_t GetCurrentTimeMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

}  // namespace

GameServer::GameServer() = default;

GameServer::~GameServer() {
  Stop();
}

bool GameServer::Start(uint16_t tcp_port, uint16_t broadcast_port) {
  if (running_.load()) {
    return true;
  }

  listening_port_ = tcp_port;
  broadcast_port_ = broadcast_port;

  NetInit::Initialize();

  if (!listener_.Listen(listening_port_)) {
    spdlog::error("GameServer failed to listen on TCP port {}", listening_port_);
    return false;
  }

  listener_.SetNonBlocking(true);

  broadcaster_.Start(broadcast_port_, listening_port_);

  running_.store(true);
  worker_thread_ = std::thread(&GameServer::WorkerThreadLoop, this);
  spdlog::info("GameServer started on TCP port {}", listening_port_);
  return true;
}

void GameServer::Stop() {
  if (!running_.exchange(false)) {
    return;
  }

  broadcaster_.Stop();

  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }

  listener_.Close();
  client_stream_.Close();
  client_connected_.store(false);

  {
    std::lock_guard<std::mutex> lock(client_info_mutex_);
    connected_client_ip_.clear();
  }

  spdlog::info("GameServer stopped");
}

void GameServer::PublishTelemetry(uint64_t frame_number,
                                  double elapsed_seconds,
                                  uint32_t fps,
                                  uint32_t active_entities,
                                  const std::string& scene_name,
                                  const std::string& dummy_message) {
  // Update UDP discovery metadata
  broadcaster_.UpdateMetadata(scene_name, active_entities, elapsed_seconds);

  // If a client is connected, push telemetry to the lock-free outbox
  if (client_connected_.load(std::memory_order_relaxed)) {
    DummyTelemetryPayload payload;
    payload.sequence_id = ++sequence_counter_;
    payload.frame_number = frame_number;
    payload.elapsed_seconds = elapsed_seconds;
    payload.fps = fps;
    payload.entity_count = active_entities;
    payload.component_pools = 19;
    payload.dummy_message = dummy_message;

    // Simulation extra data for preview
    payload.extra_debug_data = {
        {"scene", scene_name},
        {"timestamp_ms", GetCurrentTimeMs()}};

    telemetry_outbox_.Push(std::move(payload));
  }
}

void GameServer::PublishSystemGraph(const SystemGraphSnapshotPayload& snapshot) {
  {
    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    cached_system_graph_ = snapshot;
  }
  has_pending_system_graph_send_.store(true);
}

std::string GameServer::connected_client_ip() const {
  std::lock_guard<std::mutex> lock(client_info_mutex_);
  return connected_client_ip_;
}

void GameServer::WorkerThreadLoop() {
  while (running_.load()) {
    if (!client_connected_.load()) {
      SocketAddress client_addr;
      TcpStream new_client;
      if (listener_.Accept(new_client, client_addr)) {
        new_client.SetNoDelay(true);
        new_client.SetReceiveTimeout(100);
        new_client.SetSendTimeout(1000);

        client_stream_ = std::move(new_client);
        client_connected_.store(true);

        {
          std::lock_guard<std::mutex> lock(client_info_mutex_);
          connected_client_ip_ = client_addr.ToString();
        }

        spdlog::info("GameServer: Profiler client connected from {}", client_addr.ToString());
        HandleClientConnection();
      } else {
        // Sleep briefly to avoid 100% CPU spinning while waiting for incoming clients
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
      }
    }
  }
}

void GameServer::HandleClientConnection() {
  std::vector<uint8_t> recv_accum;
  recv_accum.reserve(65536);
  uint8_t read_chunk[4096];

  while (running_.load() && client_connected_.load()) {
    // 1. Check for pending SystemGraph snapshot to send
    if (has_pending_system_graph_send_.exchange(false)) {
      std::vector<uint8_t> snap_packet;
      {
        std::lock_guard<std::mutex> lock(snapshot_mutex_);
        snap_packet = PacketCodec::EncodePacket(
            MessageType::SystemGraphSnapshot, cached_system_graph_.ToJson());
      }
      int sent = client_stream_.Send(snap_packet.data(), snap_packet.size());
      if (sent <= 0) {
        spdlog::warn("GameServer: Client disconnected during system graph send");
        client_connected_.store(false);
        break;
      }
    }

    // 2. Send all pending telemetry from the lock-free outbox
    DummyTelemetryPayload telemetry_item;
    while (telemetry_outbox_.Pop(telemetry_item)) {
      std::vector<uint8_t> packet = PacketCodec::EncodePacket(
          MessageType::DummyTelemetry, telemetry_item.ToJson());

      int sent = client_stream_.Send(packet.data(), packet.size());
      if (sent <= 0) {
        spdlog::warn("GameServer: Client disconnected during telemetry send");
        client_connected_.store(false);
        break;
      }
    }

    if (!client_connected_.load()) break;

    // 3. Read incoming commands from client (Ping, Handshake, Disconnect)
    int bytes_read = client_stream_.Recv(read_chunk, sizeof(read_chunk));
    if (bytes_read > 0) {
      recv_accum.insert(recv_accum.end(), read_chunk, read_chunk + bytes_read);
      if (!ProcessIncomingClientData(recv_accum)) {
        client_connected_.store(false);
        break;
      }
    } else if (bytes_read == 0) {
      // Graceful socket close from client
      spdlog::info("GameServer: Client closed connection");
      client_connected_.store(false);
      break;
    } else {
      int err = NetInit::GetLastError();
#if defined(_WIN32) || defined(_WIN64)
      if (err != WSAEWOULDBLOCK && err != WSAETIMEDOUT) {
#else
      if (err != EWOULDBLOCK && err != EAGAIN) {
#endif
        spdlog::warn("GameServer: Socket recv error {}: {}", err, NetInit::GetLastErrorMessage());
        client_connected_.store(false);
        break;
      }
    }

    // Sleep briefly to yield CPU (streaming at ~60 Hz tick)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  // Cleanup client connection
  client_stream_.Close();
  client_connected_.store(false);

  {
    std::lock_guard<std::mutex> lock(client_info_mutex_);
    connected_client_ip_.clear();
  }

  // Drain stale outbox
  DummyTelemetryPayload stale;
  while (telemetry_outbox_.Pop(stale)) {}

  spdlog::info("GameServer: Client session terminated, ready for new connections");
}

bool GameServer::ProcessIncomingClientData(std::vector<uint8_t>& recv_buffer) {
  while (recv_buffer.size() >= sizeof(PacketHeader)) {
    PacketHeader header;
    if (!PacketCodec::DecodeHeader(recv_buffer.data(), recv_buffer.size(), header)) {
      spdlog::warn("GameServer: Invalid packet header from client, dropping connection");
      return false;
    }

    size_t total_packet_size = sizeof(PacketHeader) + header.payload_size;
    if (recv_buffer.size() < total_packet_size) {
      // Waiting for remaining packet payload bytes
      break;
    }

    nlohmann::json payload_json;
    PacketCodec::ParseJsonPayload(recv_buffer.data() + sizeof(PacketHeader),
                                  header.payload_size, payload_json);

    switch (header.message_type()) {
      case MessageType::HandshakeRequest: {
        HandshakeRequestPayload req = HandshakeRequestPayload::FromJson(payload_json);
        spdlog::info("GameServer: Received Handshake from client '{}' (Version {})",
                     req.client_name, req.protocol_version);

        HandshakeResponsePayload resp;
        resp.status = "ACCEPTED";
        resp.server_name = "entt_dino";
        resp.protocol_version = kProtocolVersion;
        resp.session_id = "sess_" + std::to_string(GetCurrentTimeMs());

        std::vector<uint8_t> resp_packet = PacketCodec::EncodePacket(
            MessageType::HandshakeResponse, resp.ToJson());
        client_stream_.Send(resp_packet.data(), resp_packet.size());

        // Immediately transmit cached SystemGraph snapshot to newly connected client
        {
          std::lock_guard<std::mutex> lock(snapshot_mutex_);
          if (!cached_system_graph_.nodes.empty() || !cached_system_graph_.execution_order.empty()) {
            std::vector<uint8_t> snap_packet = PacketCodec::EncodePacket(
                MessageType::SystemGraphSnapshot, cached_system_graph_.ToJson());
            client_stream_.Send(snap_packet.data(), snap_packet.size());
          }
        }
        break;
      }
      case MessageType::Ping: {
        PingPayload ping = PingPayload::FromJson(payload_json);
        PongPayload pong;
        pong.client_timestamp_ms = ping.client_timestamp_ms;
        pong.server_timestamp_ms = GetCurrentTimeMs();

        std::vector<uint8_t> pong_packet = PacketCodec::EncodePacket(
            MessageType::Pong, pong.ToJson());
        client_stream_.Send(pong_packet.data(), pong_packet.size());
        break;
      }
      case MessageType::DisconnectNotice: {
        DisconnectNoticePayload dis = DisconnectNoticePayload::FromJson(payload_json);
        spdlog::info("GameServer: Client requested disconnect: {}", dis.reason);
        return false;
      }
      default:
        spdlog::debug("GameServer: Received packet type {}", static_cast<int>(header.message_type()));
        break;
    }

    recv_buffer.erase(recv_buffer.begin(), recv_buffer.begin() + total_packet_size);
  }
  return true;
}

}  // namespace omg::net
