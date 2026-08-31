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

struct DummyTelemetryPayload {
  uint64_t sequence_id{0};
  uint64_t frame_number{0};
  double elapsed_seconds{0.0};
  uint32_t fps{0};
  uint32_t entity_count{0};
  uint32_t component_pools{0};
  std::string dummy_message;
  nlohmann::json extra_debug_data;

  nlohmann::json ToJson() const;
  static DummyTelemetryPayload FromJson(const nlohmann::json& j);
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
