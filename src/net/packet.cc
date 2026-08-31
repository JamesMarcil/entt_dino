/**
 * @file      packet.cc
 * @brief     Packet data structures and codec implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/packet.h"

#include <cstring>
#include <spdlog/spdlog.h>

namespace omg::net {

// ============================================================================
// Payload JSON Serialization
// ============================================================================

nlohmann::json DiscoveryBeaconPayload::ToJson() const {
  return nlohmann::json{
      {"app_name", app_name},
      {"pid", pid},
      {"tcp_port", tcp_port},
      {"uptime_seconds", uptime_seconds},
      {"current_scene", current_scene},
      {"active_entities", active_entities},
      {"timestamp_ms", timestamp_ms}};
}

DiscoveryBeaconPayload DiscoveryBeaconPayload::FromJson(const nlohmann::json& j) {
  DiscoveryBeaconPayload p;
  p.app_name = j.value("app_name", "entt_dino");
  p.pid = j.value("pid", 0u);
  p.tcp_port = j.value("tcp_port", static_cast<uint16_t>(kDefaultServerPort));
  p.uptime_seconds = j.value("uptime_seconds", 0.0);
  p.current_scene = j.value("current_scene", "Unknown");
  p.active_entities = j.value("active_entities", 0u);
  p.timestamp_ms = j.value("timestamp_ms", 0ull);
  return p;
}

nlohmann::json HandshakeRequestPayload::ToJson() const {
  return nlohmann::json{
      {"client_name", client_name},
      {"protocol_version", protocol_version},
      {"requested_rate_hz", requested_rate_hz}};
}

HandshakeRequestPayload HandshakeRequestPayload::FromJson(const nlohmann::json& j) {
  HandshakeRequestPayload p;
  p.client_name = j.value("client_name", "entt_visualizer");
  p.protocol_version = j.value("protocol_version", static_cast<uint16_t>(kProtocolVersion));
  p.requested_rate_hz = j.value("requested_rate_hz", 60u);
  return p;
}

nlohmann::json HandshakeResponsePayload::ToJson() const {
  return nlohmann::json{
      {"status", status},
      {"server_name", server_name},
      {"protocol_version", protocol_version},
      {"session_id", session_id}};
}

HandshakeResponsePayload HandshakeResponsePayload::FromJson(const nlohmann::json& j) {
  HandshakeResponsePayload p;
  p.status = j.value("status", "ACCEPTED");
  p.server_name = j.value("server_name", "entt_dino");
  p.protocol_version = j.value("protocol_version", static_cast<uint16_t>(kProtocolVersion));
  p.session_id = j.value("session_id", "");
  return p;
}

nlohmann::json DummyTelemetryPayload::ToJson() const {
  return nlohmann::json{
      {"sequence_id", sequence_id},
      {"frame_number", frame_number},
      {"elapsed_seconds", elapsed_seconds},
      {"fps", fps},
      {"entity_count", entity_count},
      {"component_pools", component_pools},
      {"dummy_message", dummy_message},
      {"extra_debug_data", extra_debug_data}};
}

DummyTelemetryPayload DummyTelemetryPayload::FromJson(const nlohmann::json& j) {
  DummyTelemetryPayload p;
  p.sequence_id = j.value("sequence_id", 0ull);
  p.frame_number = j.value("frame_number", 0ull);
  p.elapsed_seconds = j.value("elapsed_seconds", 0.0);
  p.fps = j.value("fps", 0u);
  p.entity_count = j.value("entity_count", 0u);
  p.component_pools = j.value("component_pools", 0u);
  p.dummy_message = j.value("dummy_message", "");
  if (j.contains("extra_debug_data")) {
    p.extra_debug_data = j["extra_debug_data"];
  }
  return p;
}

nlohmann::json SystemDependencyDto::ToJson() const {
  return nlohmann::json{
      {"system_index", system_index},
      {"system_name", system_name},
      {"causative_components", causative_components}};
}

SystemDependencyDto SystemDependencyDto::FromJson(const nlohmann::json& j) {
  SystemDependencyDto p;
  p.system_index = j.value("system_index", 0ull);
  p.system_name = j.value("system_name", "");
  p.causative_components = j.value("causative_components", std::vector<std::string>{});
  return p;
}

nlohmann::json SystemNodeDto::ToJson() const {
  nlohmann::json prereqs = nlohmann::json::array();
  for (const auto& item : prerequisites) {
    prereqs.push_back(item.ToJson());
  }

  nlohmann::json deps = nlohmann::json::array();
  for (const auto& item : dependents) {
    deps.push_back(item.ToJson());
  }

  return nlohmann::json{
      {"original_index", original_index},
      {"name", name},
      {"is_sync_point", is_sync_point},
      {"reads", reads},
      {"writes", writes},
      {"prerequisites", prereqs},
      {"dependents", deps}};
}

SystemNodeDto SystemNodeDto::FromJson(const nlohmann::json& j) {
  SystemNodeDto p;
  p.original_index = j.value("original_index", 0ull);
  p.name = j.value("name", "");
  p.is_sync_point = j.value("is_sync_point", false);
  p.reads = j.value("reads", std::vector<std::string>{});
  p.writes = j.value("writes", std::vector<std::string>{});

  if (j.contains("prerequisites") && j["prerequisites"].is_array()) {
    for (const auto& item : j["prerequisites"]) {
      p.prerequisites.push_back(SystemDependencyDto::FromJson(item));
    }
  }

  if (j.contains("dependents") && j["dependents"].is_array()) {
    for (const auto& item : j["dependents"]) {
      p.dependents.push_back(SystemDependencyDto::FromJson(item));
    }
  }

  return p;
}

nlohmann::json SystemGraphSnapshotPayload::ToJson() const {
  nlohmann::json nodes_json = nlohmann::json::array();
  for (const auto& node : nodes) {
    nodes_json.push_back(node.ToJson());
  }

  return nlohmann::json{
      {"sequence_id", sequence_id},
      {"timestamp", timestamp},
      {"scene_name", scene_name},
      {"is_valid_dag", is_valid_dag},
      {"execution_order", execution_order},
      {"nodes", nodes_json}};
}

SystemGraphSnapshotPayload SystemGraphSnapshotPayload::FromJson(const nlohmann::json& j) {
  SystemGraphSnapshotPayload p;
  p.sequence_id = j.value("sequence_id", 0ull);
  p.timestamp = j.value("timestamp", 0.0);
  p.scene_name = j.value("scene_name", "Dinosaur");
  p.is_valid_dag = j.value("is_valid_dag", true);
  p.execution_order = j.value("execution_order", std::vector<size_t>{});

  if (j.contains("nodes") && j["nodes"].is_array()) {
    for (const auto& item : j["nodes"]) {
      p.nodes.push_back(SystemNodeDto::FromJson(item));
    }
  }

  return p;
}

nlohmann::json PingPayload::ToJson() const {
  return nlohmann::json{{"client_timestamp_ms", client_timestamp_ms}};
}

PingPayload PingPayload::FromJson(const nlohmann::json& j) {
  PingPayload p;
  p.client_timestamp_ms = j.value("client_timestamp_ms", 0ull);
  return p;
}

nlohmann::json PongPayload::ToJson() const {
  return nlohmann::json{
      {"client_timestamp_ms", client_timestamp_ms},
      {"server_timestamp_ms", server_timestamp_ms}};
}

PongPayload PongPayload::FromJson(const nlohmann::json& j) {
  PongPayload p;
  p.client_timestamp_ms = j.value("client_timestamp_ms", 0ull);
  p.server_timestamp_ms = j.value("server_timestamp_ms", 0ull);
  return p;
}

nlohmann::json DisconnectNoticePayload::ToJson() const {
  return nlohmann::json{{"reason", reason}};
}

DisconnectNoticePayload DisconnectNoticePayload::FromJson(const nlohmann::json& j) {
  DisconnectNoticePayload p;
  p.reason = j.value("reason", "Disconnection");
  return p;
}

nlohmann::json ErrorNoticePayload::ToJson() const {
  return nlohmann::json{{"error_message", error_message}, {"error_code", error_code}};
}

ErrorNoticePayload ErrorNoticePayload::FromJson(const nlohmann::json& j) {
  ErrorNoticePayload p;
  p.error_message = j.value("error_message", "");
  p.error_code = j.value("error_code", 0);
  return p;
}

// ============================================================================
// PacketCodec Implementation
// ============================================================================

std::vector<uint8_t> PacketCodec::EncodePacket(MessageType type, const nlohmann::json& payload) {
  std::string json_str = payload.dump();
  return EncodeRaw(type, json_str.data(), json_str.size());
}

std::vector<uint8_t> PacketCodec::EncodeRaw(MessageType type, const void* data, size_t len) {
  PacketHeader header;
  header.magic = kProtocolMagic;
  header.version = kProtocolVersion;
  header.type = static_cast<uint16_t>(type);
  header.payload_size = static_cast<uint32_t>(len);

  std::vector<uint8_t> packet(sizeof(PacketHeader) + len);
  std::memcpy(packet.data(), &header, sizeof(PacketHeader));
  if (data && len > 0) {
    std::memcpy(packet.data() + sizeof(PacketHeader), data, len);
  }
  return packet;
}

bool PacketCodec::DecodeHeader(const uint8_t* buffer, size_t len, PacketHeader& out_header) {
  if (len < sizeof(PacketHeader)) {
    return false;
  }
  std::memcpy(&out_header, buffer, sizeof(PacketHeader));
  return out_header.IsValid();
}

bool PacketCodec::ParseJsonPayload(const uint8_t* payload_buffer, size_t payload_size, nlohmann::json& out_json) {
  if (!payload_buffer || payload_size == 0) {
    out_json = nlohmann::json::object();
    return true;
  }
  try {
    std::string str(reinterpret_cast<const char*>(payload_buffer), payload_size);
    out_json = nlohmann::json::parse(str);
    return true;
  } catch (const std::exception& e) {
    spdlog::warn("PacketCodec::ParseJsonPayload parse error: {}", e.what());
    return false;
  }
}

}  // namespace omg::net
