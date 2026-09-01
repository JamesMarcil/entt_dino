/**
 * @file      visualizer_client.cc
 * @brief     TCP client engine implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/visualizer_client.h"

#include <chrono>
#include <spdlog/spdlog.h>

#include "core/context_model.h"
#include "core/sparse_set_model.h"
#include "core/system_graph.h"

namespace omg::net {

namespace {

uint64_t GetCurrentTimeMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

}  // namespace

const char* ConnectionStateToString(ConnectionState state) {
  switch (state) {
    case ConnectionState::Disconnected:
      return "Disconnected";
    case ConnectionState::Connecting:
      return "Connecting...";
    case ConnectionState::Connected:
      return "Connected";
    case ConnectionState::Disconnecting:
      return "Disconnecting...";
    case ConnectionState::ConnectionError:
      return "Connection Error";
    default:
      return "Unknown";
  }
}

VisualizerClient::VisualizerClient() = default;

VisualizerClient::~VisualizerClient() {
  Disconnect();
}

bool VisualizerClient::Connect(const std::string& host, uint16_t port) {
  Disconnect();

  {
    std::lock_guard<std::mutex> lock(info_mutex_);
    connected_host_ = host;
    last_error_message_.clear();
  }
  connected_port_.store(port);
  total_packets_received_.store(0);
  total_bytes_received_.store(0);
  packets_per_second_.store(0.0);
  ping_ms_.store(0.0);

  state_.store(ConnectionState::Connecting);
  worker_running_.store(true);

  worker_thread_ = std::thread(&VisualizerClient::ReceiverThreadLoop, this, host, port);
  return true;
}

void VisualizerClient::Disconnect() {
  ConnectionState prev_state = state_.exchange(ConnectionState::Disconnecting);
  if (prev_state == ConnectionState::Connected && stream_.IsValid()) {
    DisconnectNoticePayload notice{"User disconnected"};
    std::vector<uint8_t> packet = PacketCodec::EncodePacket(
        MessageType::DisconnectNotice, notice.ToJson());
    stream_.Send(packet.data(), packet.size());
  }

  worker_running_.store(false);
  stream_.Close();

  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }

  state_.store(ConnectionState::Disconnected);

  {
    std::lock_guard<std::mutex> lock(info_mutex_);
    connected_host_.clear();
  }
  connected_port_.store(0);

  spdlog::info("VisualizerClient disconnected");
}

bool VisualizerClient::PollSystemGraph(omg::SystemGraph& out_graph) {
  if (!has_new_system_graph_.exchange(false)) {
    return false;
  }
  SystemGraphSnapshotPayload copy;
  {
    std::lock_guard<std::mutex> lock(system_graph_mutex_);
    copy = latest_system_graph_;
  }
  out_graph.FromSnapshot(copy);
  return true;
}

bool VisualizerClient::PollSparseSetUpdates(omg::SparseSetModel& model) {
  std::vector<SparseSetSnapshotPayload> snapshots;
  std::vector<SparseSetDeltaPayload> deltas;
  {
    std::lock_guard<std::mutex> lock(sparse_set_mutex_);
    if (!incoming_sparse_snapshots_.empty()) {
      snapshots = std::move(incoming_sparse_snapshots_);
      incoming_sparse_snapshots_.clear();
    }
    if (!incoming_sparse_deltas_.empty()) {
      deltas = std::move(incoming_sparse_deltas_);
      incoming_sparse_deltas_.clear();
    }
  }

  bool updated = false;
  for (const auto& snap : snapshots) {
    model.ApplySnapshot(snap);
    updated = true;
  }

  for (const auto& delta : deltas) {
    if (model.has_data()) {
      if (!model.ApplyDelta(delta)) {
        RequestSparseSetResync();
      } else {
        updated = true;
      }
    } else {
      RequestSparseSetResync();
    }
  }

  return updated;
}

void VisualizerClient::RequestSparseSetResync() {
  if (state_.load() != ConnectionState::Connected || !stream_.IsValid()) {
    return;
  }
  std::vector<uint8_t> packet = PacketCodec::EncodeRaw(
      MessageType::SparseSetResyncRequest, nullptr, 0);
  stream_.Send(packet.data(), packet.size());
}

bool VisualizerClient::PollContextUpdates(omg::ContextModel& model) {
  std::vector<ContextSnapshotPayload> snapshots;
  std::vector<ContextDeltaPayload> deltas;
  {
    std::lock_guard<std::mutex> lock(context_mutex_);
    if (!incoming_context_snapshots_.empty()) {
      snapshots = std::move(incoming_context_snapshots_);
      incoming_context_snapshots_.clear();
    }
    if (!incoming_context_deltas_.empty()) {
      deltas = std::move(incoming_context_deltas_);
      incoming_context_deltas_.clear();
    }
  }

  bool updated = false;
  for (const auto& snap : snapshots) {
    model.ApplySnapshot(snap);
    updated = true;
  }

  for (const auto& delta : deltas) {
    if (model.has_data()) {
      if (!model.ApplyDelta(delta)) {
        RequestContextResync();
      } else {
        updated = true;
      }
    } else {
      RequestContextResync();
    }
  }

  return updated;
}

void VisualizerClient::RequestContextResync() {
  if (state_.load() != ConnectionState::Connected || !stream_.IsValid()) {
    return;
  }
  std::vector<uint8_t> packet = PacketCodec::EncodeRaw(
      MessageType::ContextResyncRequest, nullptr, 0);
  stream_.Send(packet.data(), packet.size());
}

void VisualizerClient::SendPing() {
  if (state_.load() != ConnectionState::Connected || !stream_.IsValid()) {
    return;
  }

  PingPayload ping;
  ping.client_timestamp_ms = GetCurrentTimeMs();

  std::vector<uint8_t> packet = PacketCodec::EncodePacket(
      MessageType::Ping, ping.ToJson());
  stream_.Send(packet.data(), packet.size());
}

std::string VisualizerClient::connected_host() const {
  std::lock_guard<std::mutex> lock(info_mutex_);
  return connected_host_;
}

std::string VisualizerClient::last_error_message() const {
  std::lock_guard<std::mutex> lock(info_mutex_);
  return last_error_message_;
}

void VisualizerClient::ReceiverThreadLoop(const std::string& host, uint16_t port) {
  NetInit::Initialize();

  SocketAddress target_addr(host, port);
  spdlog::info("VisualizerClient attempting connection to {}:{}", host, port);

  if (!stream_.Connect(target_addr, 3000)) {
    std::string err = NetInit::GetLastErrorMessage();
    spdlog::error("VisualizerClient failed to connect to {}:{}: {}", host, port, err);
    {
      std::lock_guard<std::mutex> lock(info_mutex_);
      last_error_message_ = "Connection failed: " + err;
    }
    state_.store(ConnectionState::ConnectionError);
    worker_running_.store(false);
    return;
  }

  stream_.SetNoDelay(true);
  stream_.SetReceiveTimeout(100);

  // Send Handshake Request
  HandshakeRequestPayload handshake_req;
  handshake_req.client_name = "entt_visualizer";
  handshake_req.protocol_version = kProtocolVersion;
  handshake_req.requested_rate_hz = 60;

  std::vector<uint8_t> handshake_packet = PacketCodec::EncodePacket(
      MessageType::HandshakeRequest, handshake_req.ToJson());

  if (stream_.Send(handshake_packet.data(), handshake_packet.size()) <= 0) {
    spdlog::error("VisualizerClient failed to send handshake request");
    state_.store(ConnectionState::ConnectionError);
    worker_running_.store(false);
    return;
  }

  state_.store(ConnectionState::Connected);
  spdlog::info("VisualizerClient connected successfully to {}:{}", host, port);

  std::vector<uint8_t> recv_accum;
  recv_accum.reserve(65536);
  uint8_t read_chunk[4096];

  auto last_rate_calc_time = std::chrono::steady_clock::now();
  uint64_t packets_in_interval = 0;

  while (worker_running_.load()) {
    int bytes_read = stream_.Recv(read_chunk, sizeof(read_chunk));
    if (bytes_read > 0) {
      total_bytes_received_.fetch_add(bytes_read, std::memory_order_relaxed);
      recv_accum.insert(recv_accum.end(), read_chunk, read_chunk + bytes_read);

      if (!ProcessIncomingStreamData(recv_accum)) {
        break;
      }
    } else if (bytes_read == 0) {
      spdlog::info("VisualizerClient: Server closed connection");
      break;
    } else {
      int err = NetInit::GetLastError();
#if defined(_WIN32) || defined(_WIN64)
      if (err != WSAEWOULDBLOCK && err != WSAETIMEDOUT) {
#else
      if (err != EWOULDBLOCK && err != EAGAIN) {
#endif
        spdlog::warn("VisualizerClient socket recv error {}: {}", err, NetInit::GetLastErrorMessage());
        break;
      }
    }

    // Update packet rate calculation every 500 ms
    auto now = std::chrono::steady_clock::now();
    double interval_s = std::chrono::duration<double>(now - last_rate_calc_time).count();
    if (interval_s >= 0.5) {
      uint64_t current_total = total_packets_received_.load(std::memory_order_relaxed);
      uint64_t delta_pkts = current_total - packets_in_interval;
      packets_in_interval = current_total;
      packets_per_second_.store(delta_pkts / interval_s);
      last_rate_calc_time = now;
    }
  }

  stream_.Close();
  if (state_.load() != ConnectionState::Disconnecting &&
      state_.load() != ConnectionState::ConnectionError) {
    state_.store(ConnectionState::Disconnected);
  }
}

bool VisualizerClient::ProcessIncomingStreamData(std::vector<uint8_t>& recv_buffer) {
  while (recv_buffer.size() >= sizeof(PacketHeader)) {
    PacketHeader header;
    if (!PacketCodec::DecodeHeader(recv_buffer.data(), recv_buffer.size(), header)) {
      spdlog::warn("VisualizerClient: Invalid packet header received, aborting connection");
      state_.store(ConnectionState::ConnectionError);
      return false;
    }

    size_t total_packet_size = sizeof(PacketHeader) + header.payload_size;
    if (recv_buffer.size() < total_packet_size) {
      // Need more bytes for complete payload
      break;
    }

    nlohmann::json payload_json;
    PacketCodec::ParseJsonPayload(recv_buffer.data() + sizeof(PacketHeader),
                                  header.payload_size, payload_json);

    total_packets_received_.fetch_add(1, std::memory_order_relaxed);

    switch (header.message_type()) {
      case MessageType::HandshakeResponse: {
        HandshakeResponsePayload resp = HandshakeResponsePayload::FromJson(payload_json);
        spdlog::info("VisualizerClient: Handshake accepted by server '{}' (Session: {})",
                     resp.server_name, resp.session_id);
        break;
      }
      case MessageType::SystemGraphSnapshot: {
        SystemGraphSnapshotPayload snapshot = SystemGraphSnapshotPayload::FromJson(payload_json);
        spdlog::info("VisualizerClient: Received SystemGraphSnapshot for scene '{}' ({} systems)",
                     snapshot.scene_name, snapshot.nodes.size());
        {
          std::lock_guard<std::mutex> lock(system_graph_mutex_);
          latest_system_graph_ = std::move(snapshot);
        }
        has_new_system_graph_.store(true);
        has_system_graph_.store(true);
        break;
      }
      case MessageType::SparseSetSnapshot: {
        SparseSetSnapshotPayload snapshot = SparseSetSnapshotPayload::FromJson(payload_json);
        spdlog::debug("VisualizerClient: Received SparseSetSnapshot (seq: {}, {} pools, {} alive)",
                      snapshot.sequence_id, snapshot.pools.size(), snapshot.total_alive_entities);
        {
          std::lock_guard<std::mutex> lock(sparse_set_mutex_);
          incoming_sparse_snapshots_.push_back(std::move(snapshot));
        }
        has_sparse_set_data_.store(true);
        break;
      }
      case MessageType::SparseSetDelta: {
        SparseSetDeltaPayload delta = SparseSetDeltaPayload::FromJson(payload_json);
        spdlog::trace("VisualizerClient: Received SparseSetDelta (seq: {}, {} pool deltas)",
                      delta.sequence_id, delta.pool_deltas.size());
        {
          std::lock_guard<std::mutex> lock(sparse_set_mutex_);
          incoming_sparse_deltas_.push_back(std::move(delta));
        }
        has_sparse_set_data_.store(true);
        break;
      }
      case MessageType::ContextSnapshot: {
        ContextSnapshotPayload snapshot = ContextSnapshotPayload::FromJson(payload_json);
        spdlog::debug("VisualizerClient: Received ContextSnapshot (seq: {}, {} variables)",
                      snapshot.sequence_id, snapshot.variables.size());
        {
          std::lock_guard<std::mutex> lock(context_mutex_);
          incoming_context_snapshots_.push_back(std::move(snapshot));
        }
        has_context_data_.store(true);
        break;
      }
      case MessageType::ContextDelta: {
        ContextDeltaPayload delta = ContextDeltaPayload::FromJson(payload_json);
        spdlog::trace("VisualizerClient: Received ContextDelta (seq: {}, {} updated, {} erased)",
                      delta.sequence_id, delta.updated_variables.size(), delta.erased_type_ids.size());
        {
          std::lock_guard<std::mutex> lock(context_mutex_);
          incoming_context_deltas_.push_back(std::move(delta));
        }
        has_context_data_.store(true);
        break;
      }
      case MessageType::Pong: {
        PongPayload pong = PongPayload::FromJson(payload_json);
        uint64_t now_ms = GetCurrentTimeMs();
        if (now_ms >= pong.client_timestamp_ms) {
          double rtt = static_cast<double>(now_ms - pong.client_timestamp_ms);
          ping_ms_.store(rtt);
        }
        break;
      }
      case MessageType::DisconnectNotice: {
        DisconnectNoticePayload notice = DisconnectNoticePayload::FromJson(payload_json);
        spdlog::info("VisualizerClient: Server sent disconnect notice: {}", notice.reason);
        return false;
      }
      case MessageType::ErrorNotice: {
        ErrorNoticePayload err = ErrorNoticePayload::FromJson(payload_json);
        spdlog::error("VisualizerClient: Server reported error {}: {}", err.error_code, err.error_message);
        {
          std::lock_guard<std::mutex> lock(info_mutex_);
          last_error_message_ = err.error_message;
        }
        state_.store(ConnectionState::ConnectionError);
        return false;
      }
      default:
        break;
    }

    recv_buffer.erase(recv_buffer.begin(), recv_buffer.begin() + total_packet_size);
  }
  return true;
}

}  // namespace omg::net
