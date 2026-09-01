/**
 * @file      context_introspector.h
 * @brief     Type-safe introspector for EnTT context variables (registry.ctx())
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_CONTEXT_INTROSPECTOR_H_
#define ENTT_DINO_SRC_CORE_CONTEXT_INTROSPECTOR_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <entt/core/type_info.hpp>
#include <entt/entity/registry.hpp>
#include "net/packet.h"

namespace omg {

struct ContextTypeDescriptor {
  uint32_t type_id{0};
  std::string type_name;
  std::string variable_name;
  std::string category;
  std::string value_type;
  size_t memory_size_bytes{0};

  // Inspect function: queries registry.ctx(), returns true if present and populates DTO
  std::function<bool(const entt::registry&, uint64_t frame_number, net::ContextVariableDto& out_dto)> inspect_fn;
};

class ContextIntrospector {
 public:
  static const std::vector<ContextTypeDescriptor>& GetRegisteredDescriptors();

  // Extract all registered context variables from registry:
  static std::vector<net::ContextVariableDto> ExtractAll(
      const entt::registry& registry, uint64_t frame_number = 0);
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_CONTEXT_INTROSPECTOR_H_
