/**
 * @file      protocol.cc
 * @brief     Network protocol helpers implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/protocol.h"

namespace omg::net {

std::string_view MessageTypeToString(MessageType type) {
  switch (type) {
    case MessageType::DiscoveryBeacon:
      return "DiscoveryBeacon";
    case MessageType::HandshakeRequest:
      return "HandshakeRequest";
    case MessageType::HandshakeResponse:
      return "HandshakeResponse";
    case MessageType::SystemGraphSnapshot:
      return "SystemGraphSnapshot";
    case MessageType::SparseSetSnapshot:
      return "SparseSetSnapshot";
    case MessageType::SparseSetDelta:
      return "SparseSetDelta";
    case MessageType::SparseSetResyncRequest:
      return "SparseSetResyncRequest";
    case MessageType::ContextSnapshot:
      return "ContextSnapshot";
    case MessageType::ContextDelta:
      return "ContextDelta";
    case MessageType::ContextResyncRequest:
      return "ContextResyncRequest";
    case MessageType::Ping:
      return "Ping";
    case MessageType::Pong:
      return "Pong";
    case MessageType::DisconnectNotice:
      return "DisconnectNotice";
    case MessageType::ErrorNotice:
      return "ErrorNotice";
    case MessageType::Unknown:
    default:
      return "Unknown";
  }
}

}  // namespace omg::net
