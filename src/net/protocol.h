/**
 * @file      protocol.h
 * @brief     Network protocol definitions, constants, and packet header structures
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_PROTOCOL_H_
#define ENTT_DINO_SRC_NET_PROTOCOL_H_

#include <cstdint>
#include <string>
#include <string_view>

namespace omg::net {

constexpr uint32_t kProtocolMagic = 0x454E5454;  // "ENTT" in ASCII
constexpr uint16_t kProtocolVersion = 1;
constexpr uint16_t kDefaultDiscoveryPort = 28888;
constexpr uint16_t kDefaultServerPort = 28889;
constexpr size_t kMaxPacketPayloadSize = 4 * 1024 * 1024;  // 4 MB max packet limit

enum class MessageType : uint16_t {
  Unknown = 0,
  DiscoveryBeacon = 1,
  HandshakeRequest = 16,
  HandshakeResponse = 17,
  SystemGraphSnapshot = 32,
  SparseSetSnapshot = 33,
  SparseSetDelta = 34,
  SparseSetResyncRequest = 35,
  ContextSnapshot = 36,
  ContextDelta = 37,
  ContextResyncRequest = 38,
  Ping = 48,
  Pong = 49,
  DisconnectNotice = 254,
  ErrorNotice = 255,
};

#pragma pack(push, 1)
struct PacketHeader {
  uint32_t magic{kProtocolMagic};
  uint16_t version{kProtocolVersion};
  uint16_t type{static_cast<uint16_t>(MessageType::Unknown)};
  uint32_t payload_size{0};

  bool IsValid() const {
    return magic == kProtocolMagic &&
           version == kProtocolVersion &&
           payload_size <= kMaxPacketPayloadSize;
  }

  MessageType message_type() const {
    return static_cast<MessageType>(type);
  }
};
#pragma pack(pop)

static_assert(sizeof(PacketHeader) == 12, "PacketHeader must be exactly 12 bytes");

std::string_view MessageTypeToString(MessageType type);

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_PROTOCOL_H_
