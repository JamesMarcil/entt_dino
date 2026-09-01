/**
 * @file      packet.h
 * @brief     Packet data structures and codec for network serialization
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_PACKET_H_
#define ENTT_DINO_SRC_NET_PACKET_H_

#include "net/protocol.h"

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace omg::net {

struct DiscoveryBeaconPayload {
  std::string app_name{"entt_dino"};
  uint32_t pid{0};
  uint16_t tcp_port{kDefaultServerPort};
  double uptime_seconds{0.0};
  std::string current_scene{"Dinosaur"};
  uint32_t active_entities{0};
  uint64_t timestamp_ms{0};

  nlohmann::json ToJson() const;
  static DiscoveryBeaconPayload FromJson(const nlohmann::json& j);
};

struct HandshakeRequestPayload {
  std::string client_name{"entt_visualizer"};
  uint16_t protocol_version{kProtocolVersion};
  uint32_t requested_rate_hz{60};

  nlohmann::json ToJson() const;
  static HandshakeRequestPayload FromJson(const nlohmann::json& j);
};

struct HandshakeResponsePayload {
  std::string status{"ACCEPTED"};
  std::string server_name{"entt_dino"};
  uint16_t protocol_version{kProtocolVersion};
  std::string session_id;

  nlohmann::json ToJson() const;
  static HandshakeResponsePayload FromJson(const nlohmann::json& j);
};

struct SystemDependencyDto {
  size_t system_index{0};
  std::string system_name;
  std::vector<std::string> causative_components;

  nlohmann::json ToJson() const;
  static SystemDependencyDto FromJson(const nlohmann::json& j);
};

struct SystemNodeDto {
  size_t original_index{0};
  std::string name;
  bool is_sync_point{false};
  std::vector<std::string> reads;
  std::vector<std::string> writes;
  std::vector<SystemDependencyDto> prerequisites;
  std::vector<SystemDependencyDto> dependents;

  nlohmann::json ToJson() const;
  static SystemNodeDto FromJson(const nlohmann::json& j);
};

struct SystemGraphSnapshotPayload {
  uint64_t sequence_id{0};
  double timestamp{0.0};
  std::string scene_name{"Dinosaur"};
  bool is_valid_dag{true};
  std::vector<size_t> execution_order;
  std::vector<SystemNodeDto> nodes;

  nlohmann::json ToJson() const;
  static SystemGraphSnapshotPayload FromJson(const nlohmann::json& j);
};

struct StoragePoolDto {
  uint32_t type_id{0};
  std::string type_name;
  uint8_t category{0};  // 0 = EntityStorage, 1 = DataComponent, 2 = TagComponent
  size_t size{0};
  size_t capacity{0};
  size_t extent{0};
  size_t page_size{4096};
  size_t allocated_pages{0};
  uint8_t policy{0};    // 0 = swap_and_pop, 1 = in_place, 2 = swap_only
  bool is_contiguous{true};
  size_t estimated_memory_bytes{0};

  nlohmann::json ToJson() const;
  static StoragePoolDto FromJson(const nlohmann::json& j);
};

struct DenseSlotDto {
  size_t dense_index{0};
  uint32_t entity_id{0};
  uint32_t version{0};
  std::string tag_name;
  std::string payload_preview;
  bool is_linked{true};

  nlohmann::json ToJson() const;
  static DenseSlotDto FromJson(const nlohmann::json& j);
};

struct SparseSlotDto {
  uint32_t entity_id{0};
  bool is_alive_in_registry{false};
  bool is_assigned{false};
  size_t mapped_dense_index{0};
  uint32_t stored_version{0};
  bool version_matches{false};

  nlohmann::json ToJson() const;
  static SparseSlotDto FromJson(const nlohmann::json& j);
};

struct EntitySummaryDto {
  uint32_t id{0};
  uint32_t version{0};
  std::string tag_name;

  nlohmann::json ToJson() const;
  static EntitySummaryDto FromJson(const nlohmann::json& j);
};

struct PoolSnapshotDto {
  StoragePoolDto summary;
  std::vector<DenseSlotDto> dense_slots;
  std::vector<SparseSlotDto> sparse_slots;

  nlohmann::json ToJson() const;
  static PoolSnapshotDto FromJson(const nlohmann::json& j);
};

struct SparseSetSnapshotPayload {
  uint64_t sequence_id{1};
  double timestamp{0.0};
  size_t total_alive_entities{0};
  size_t total_allocated_pages{0};
  std::vector<EntitySummaryDto> alive_entities;
  std::vector<PoolSnapshotDto> pools;

  nlohmann::json ToJson() const;
  static SparseSetSnapshotPayload FromJson(const nlohmann::json& j);
};

struct PoolDeltaDto {
  uint32_t type_id{0};
  bool metadata_changed{false};
  size_t new_size{0};
  size_t new_capacity{0};
  size_t new_extent{0};
  size_t new_allocated_pages{0};
  size_t new_estimated_memory_bytes{0};

  std::vector<DenseSlotDto> updated_dense_slots;
  std::vector<SparseSlotDto> updated_sparse_slots;

  nlohmann::json ToJson() const;
  static PoolDeltaDto FromJson(const nlohmann::json& j);
};

struct SparseSetDeltaPayload {
  uint64_t sequence_id{0};
  uint64_t base_sequence_id{0};
  double timestamp{0.0};
  uint64_t frame_number{0};

  std::vector<EntitySummaryDto> spawned_entities;
  std::vector<uint32_t> destroyed_entity_ids;
  std::vector<PoolDeltaDto> pool_deltas;

  nlohmann::json ToJson() const;
  static SparseSetDeltaPayload FromJson(const nlohmann::json& j);
};

struct ContextVariableDto {
  uint32_t type_id{0};
  std::string type_name;
  std::string variable_name;
  std::string category{"Game"};
  std::string value_type;
  std::string value_string;
  nlohmann::json value_json{nlohmann::json::object()};
  size_t memory_size_bytes{0};
  bool is_present{false};
  uint64_t last_modified_frame{0};

  nlohmann::json ToJson() const;
  static ContextVariableDto FromJson(const nlohmann::json& j);
};

struct ContextSnapshotPayload {
  uint64_t sequence_id{1};
  double timestamp{0.0};
  uint64_t frame_number{0};
  std::string scene_name{"Dinosaur"};
  std::vector<ContextVariableDto> variables;

  nlohmann::json ToJson() const;
  static ContextSnapshotPayload FromJson(const nlohmann::json& j);
};

struct ContextDeltaPayload {
  uint64_t sequence_id{0};
  uint64_t base_sequence_id{0};
  double timestamp{0.0};
  uint64_t frame_number{0};
  std::vector<ContextVariableDto> updated_variables;
  std::vector<uint32_t> erased_type_ids;

  nlohmann::json ToJson() const;
  static ContextDeltaPayload FromJson(const nlohmann::json& j);
};

struct PingPayload {
  uint64_t client_timestamp_ms{0};

  nlohmann::json ToJson() const;
  static PingPayload FromJson(const nlohmann::json& j);
};

struct PongPayload {
  uint64_t client_timestamp_ms{0};
  uint64_t server_timestamp_ms{0};

  nlohmann::json ToJson() const;
  static PongPayload FromJson(const nlohmann::json& j);
};

struct DisconnectNoticePayload {
  std::string reason{"Client requested disconnection"};

  nlohmann::json ToJson() const;
  static DisconnectNoticePayload FromJson(const nlohmann::json& j);
};

struct ErrorNoticePayload {
  std::string error_message;
  int error_code{0};

  nlohmann::json ToJson() const;
  static ErrorNoticePayload FromJson(const nlohmann::json& j);
};

class PacketCodec {
 public:
  static std::vector<uint8_t> EncodePacket(MessageType type, const nlohmann::json& payload);
  static std::vector<uint8_t> EncodeRaw(MessageType type, const void* data, size_t len);
  static bool DecodeHeader(const uint8_t* buffer, size_t len, PacketHeader& out_header);
  static bool ParseJsonPayload(const uint8_t* payload_buffer, size_t payload_size, nlohmann::json& out_json);
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_PACKET_H_
