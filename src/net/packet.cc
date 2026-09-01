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

nlohmann::json StoragePoolDto::ToJson() const {
  return nlohmann::json{
      {"type_id", type_id},
      {"type_name", type_name},
      {"category", category},
      {"size", size},
      {"capacity", capacity},
      {"extent", extent},
      {"page_size", page_size},
      {"allocated_pages", allocated_pages},
      {"policy", policy},
      {"is_contiguous", is_contiguous},
      {"estimated_memory_bytes", estimated_memory_bytes}};
}

StoragePoolDto StoragePoolDto::FromJson(const nlohmann::json& j) {
  StoragePoolDto p;
  p.type_id = j.value("type_id", 0u);
  p.type_name = j.value("type_name", "");
  p.category = j.value("category", static_cast<uint8_t>(0));
  p.size = j.value("size", 0ull);
  p.capacity = j.value("capacity", 0ull);
  p.extent = j.value("extent", 0ull);
  p.page_size = j.value("page_size", 4096ull);
  p.allocated_pages = j.value("allocated_pages", 0ull);
  p.policy = j.value("policy", static_cast<uint8_t>(0));
  p.is_contiguous = j.value("is_contiguous", true);
  p.estimated_memory_bytes = j.value("estimated_memory_bytes", 0ull);
  return p;
}

nlohmann::json DenseSlotDto::ToJson() const {
  return nlohmann::json{
      {"dense_index", dense_index},
      {"entity_id", entity_id},
      {"version", version},
      {"tag_name", tag_name},
      {"payload_preview", payload_preview},
      {"is_linked", is_linked}};
}

DenseSlotDto DenseSlotDto::FromJson(const nlohmann::json& j) {
  DenseSlotDto p;
  p.dense_index = j.value("dense_index", 0ull);
  p.entity_id = j.value("entity_id", 0u);
  p.version = j.value("version", 0u);
  p.tag_name = j.value("tag_name", "");
  p.payload_preview = j.value("payload_preview", "");
  p.is_linked = j.value("is_linked", true);
  return p;
}

nlohmann::json SparseSlotDto::ToJson() const {
  return nlohmann::json{
      {"entity_id", entity_id},
      {"is_alive_in_registry", is_alive_in_registry},
      {"is_assigned", is_assigned},
      {"mapped_dense_index", mapped_dense_index},
      {"stored_version", stored_version},
      {"version_matches", version_matches}};
}

SparseSlotDto SparseSlotDto::FromJson(const nlohmann::json& j) {
  SparseSlotDto p;
  p.entity_id = j.value("entity_id", 0u);
  p.is_alive_in_registry = j.value("is_alive_in_registry", false);
  p.is_assigned = j.value("is_assigned", false);
  p.mapped_dense_index = j.value("mapped_dense_index", 0ull);
  p.stored_version = j.value("stored_version", 0u);
  p.version_matches = j.value("version_matches", false);
  return p;
}

nlohmann::json EntitySummaryDto::ToJson() const {
  return nlohmann::json{
      {"id", id},
      {"version", version},
      {"tag_name", tag_name}};
}

EntitySummaryDto EntitySummaryDto::FromJson(const nlohmann::json& j) {
  EntitySummaryDto p;
  p.id = j.value("id", 0u);
  p.version = j.value("version", 0u);
  p.tag_name = j.value("tag_name", "");
  return p;
}

nlohmann::json PoolSnapshotDto::ToJson() const {
  nlohmann::json dense_json = nlohmann::json::array();
  for (const auto& slot : dense_slots) {
    dense_json.push_back(slot.ToJson());
  }

  nlohmann::json sparse_json = nlohmann::json::array();
  for (const auto& slot : sparse_slots) {
    sparse_json.push_back(slot.ToJson());
  }

  return nlohmann::json{
      {"summary", summary.ToJson()},
      {"dense_slots", dense_json},
      {"sparse_slots", sparse_json}};
}

PoolSnapshotDto PoolSnapshotDto::FromJson(const nlohmann::json& j) {
  PoolSnapshotDto p;
  if (j.contains("summary")) {
    p.summary = StoragePoolDto::FromJson(j["summary"]);
  }
  if (j.contains("dense_slots") && j["dense_slots"].is_array()) {
    for (const auto& item : j["dense_slots"]) {
      p.dense_slots.push_back(DenseSlotDto::FromJson(item));
    }
  }
  if (j.contains("sparse_slots") && j["sparse_slots"].is_array()) {
    for (const auto& item : j["sparse_slots"]) {
      p.sparse_slots.push_back(SparseSlotDto::FromJson(item));
    }
  }
  return p;
}

nlohmann::json SparseSetSnapshotPayload::ToJson() const {
  nlohmann::json alive_json = nlohmann::json::array();
  for (const auto& e : alive_entities) {
    alive_json.push_back(e.ToJson());
  }

  nlohmann::json pools_json = nlohmann::json::array();
  for (const auto& pool : pools) {
    pools_json.push_back(pool.ToJson());
  }

  return nlohmann::json{
      {"sequence_id", sequence_id},
      {"timestamp", timestamp},
      {"total_alive_entities", total_alive_entities},
      {"total_allocated_pages", total_allocated_pages},
      {"alive_entities", alive_json},
      {"pools", pools_json}};
}

SparseSetSnapshotPayload SparseSetSnapshotPayload::FromJson(const nlohmann::json& j) {
  SparseSetSnapshotPayload p;
  p.sequence_id = j.value("sequence_id", 1ull);
  p.timestamp = j.value("timestamp", 0.0);
  p.total_alive_entities = j.value("total_alive_entities", 0ull);
  p.total_allocated_pages = j.value("total_allocated_pages", 0ull);

  if (j.contains("alive_entities") && j["alive_entities"].is_array()) {
    for (const auto& item : j["alive_entities"]) {
      p.alive_entities.push_back(EntitySummaryDto::FromJson(item));
    }
  }
  if (j.contains("pools") && j["pools"].is_array()) {
    for (const auto& item : j["pools"]) {
      p.pools.push_back(PoolSnapshotDto::FromJson(item));
    }
  }
  return p;
}

nlohmann::json PoolDeltaDto::ToJson() const {
  nlohmann::json dense_json = nlohmann::json::array();
  for (const auto& slot : updated_dense_slots) {
    dense_json.push_back(slot.ToJson());
  }

  nlohmann::json sparse_json = nlohmann::json::array();
  for (const auto& slot : updated_sparse_slots) {
    sparse_json.push_back(slot.ToJson());
  }

  return nlohmann::json{
      {"type_id", type_id},
      {"metadata_changed", metadata_changed},
      {"new_size", new_size},
      {"new_capacity", new_capacity},
      {"new_extent", new_extent},
      {"new_allocated_pages", new_allocated_pages},
      {"new_estimated_memory_bytes", new_estimated_memory_bytes},
      {"updated_dense_slots", dense_json},
      {"updated_sparse_slots", sparse_json}};
}

PoolDeltaDto PoolDeltaDto::FromJson(const nlohmann::json& j) {
  PoolDeltaDto p;
  p.type_id = j.value("type_id", 0u);
  p.metadata_changed = j.value("metadata_changed", false);
  p.new_size = j.value("new_size", 0ull);
  p.new_capacity = j.value("new_capacity", 0ull);
  p.new_extent = j.value("new_extent", 0ull);
  p.new_allocated_pages = j.value("new_allocated_pages", 0ull);
  p.new_estimated_memory_bytes = j.value("new_estimated_memory_bytes", 0ull);

  if (j.contains("updated_dense_slots") && j["updated_dense_slots"].is_array()) {
    for (const auto& item : j["updated_dense_slots"]) {
      p.updated_dense_slots.push_back(DenseSlotDto::FromJson(item));
    }
  }
  if (j.contains("updated_sparse_slots") && j["updated_sparse_slots"].is_array()) {
    for (const auto& item : j["updated_sparse_slots"]) {
      p.updated_sparse_slots.push_back(SparseSlotDto::FromJson(item));
    }
  }
  return p;
}

nlohmann::json SparseSetDeltaPayload::ToJson() const {
  nlohmann::json spawned_json = nlohmann::json::array();
  for (const auto& e : spawned_entities) {
    spawned_json.push_back(e.ToJson());
  }

  nlohmann::json deltas_json = nlohmann::json::array();
  for (const auto& d : pool_deltas) {
    deltas_json.push_back(d.ToJson());
  }

  return nlohmann::json{
      {"sequence_id", sequence_id},
      {"base_sequence_id", base_sequence_id},
      {"timestamp", timestamp},
      {"frame_number", frame_number},
      {"spawned_entities", spawned_json},
      {"destroyed_entity_ids", destroyed_entity_ids},
      {"pool_deltas", deltas_json}};
}

SparseSetDeltaPayload SparseSetDeltaPayload::FromJson(const nlohmann::json& j) {
  SparseSetDeltaPayload p;
  p.sequence_id = j.value("sequence_id", 0ull);
  p.base_sequence_id = j.value("base_sequence_id", 0ull);
  p.timestamp = j.value("timestamp", 0.0);
  p.frame_number = j.value("frame_number", 0ull);
  p.destroyed_entity_ids = j.value("destroyed_entity_ids", std::vector<uint32_t>{});

  if (j.contains("spawned_entities") && j["spawned_entities"].is_array()) {
    for (const auto& item : j["spawned_entities"]) {
      p.spawned_entities.push_back(EntitySummaryDto::FromJson(item));
    }
  }
  if (j.contains("pool_deltas") && j["pool_deltas"].is_array()) {
    for (const auto& item : j["pool_deltas"]) {
      p.pool_deltas.push_back(PoolDeltaDto::FromJson(item));
    }
  }
  return p;
}

nlohmann::json ContextVariableDto::ToJson() const {
  return nlohmann::json{
      {"type_id", type_id},
      {"type_name", type_name},
      {"variable_name", variable_name},
      {"category", category},
      {"value_type", value_type},
      {"value_string", value_string},
      {"value_json", value_json},
      {"memory_size_bytes", memory_size_bytes},
      {"is_present", is_present},
      {"last_modified_frame", last_modified_frame}};
}

ContextVariableDto ContextVariableDto::FromJson(const nlohmann::json& j) {
  ContextVariableDto p;
  p.type_id = j.value("type_id", 0u);
  p.type_name = j.value("type_name", "");
  p.variable_name = j.value("variable_name", "");
  p.category = j.value("category", "Game");
  p.value_type = j.value("value_type", "");
  p.value_string = j.value("value_string", "");
  if (j.contains("value_json")) {
    p.value_json = j["value_json"];
  }
  p.memory_size_bytes = j.value("memory_size_bytes", 0ull);
  p.is_present = j.value("is_present", false);
  p.last_modified_frame = j.value("last_modified_frame", 0ull);
  return p;
}

nlohmann::json ContextSnapshotPayload::ToJson() const {
  nlohmann::json vars_json = nlohmann::json::array();
  for (const auto& v : variables) {
    vars_json.push_back(v.ToJson());
  }
  return nlohmann::json{
      {"sequence_id", sequence_id},
      {"timestamp", timestamp},
      {"frame_number", frame_number},
      {"scene_name", scene_name},
      {"variables", vars_json}};
}

ContextSnapshotPayload ContextSnapshotPayload::FromJson(const nlohmann::json& j) {
  ContextSnapshotPayload p;
  p.sequence_id = j.value("sequence_id", 1ull);
  p.timestamp = j.value("timestamp", 0.0);
  p.frame_number = j.value("frame_number", 0ull);
  p.scene_name = j.value("scene_name", "Dinosaur");
  if (j.contains("variables") && j["variables"].is_array()) {
    for (const auto& item : j["variables"]) {
      p.variables.push_back(ContextVariableDto::FromJson(item));
    }
  }
  return p;
}

nlohmann::json ContextDeltaPayload::ToJson() const {
  nlohmann::json updated_json = nlohmann::json::array();
  for (const auto& v : updated_variables) {
    updated_json.push_back(v.ToJson());
  }
  return nlohmann::json{
      {"sequence_id", sequence_id},
      {"base_sequence_id", base_sequence_id},
      {"timestamp", timestamp},
      {"frame_number", frame_number},
      {"updated_variables", updated_json},
      {"erased_type_ids", erased_type_ids}};
}

ContextDeltaPayload ContextDeltaPayload::FromJson(const nlohmann::json& j) {
  ContextDeltaPayload p;
  p.sequence_id = j.value("sequence_id", 0ull);
  p.base_sequence_id = j.value("base_sequence_id", 0ull);
  p.timestamp = j.value("timestamp", 0.0);
  p.frame_number = j.value("frame_number", 0ull);
  p.erased_type_ids = j.value("erased_type_ids", std::vector<uint32_t>{});
  if (j.contains("updated_variables") && j["updated_variables"].is_array()) {
    for (const auto& item : j["updated_variables"]) {
      p.updated_variables.push_back(ContextVariableDto::FromJson(item));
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
