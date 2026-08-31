/**
 * @file      entity_introspector.h
 * @brief     Introspector for EnTT entities and storage pools
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_ENTITY_INTROSPECTOR_H_
#define ENTT_DINO_SRC_CORE_ENTITY_INTROSPECTOR_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <entt/core/type_info.hpp>
#include <entt/entity/registry.hpp>

namespace omg {

struct AttachedComponentInfo {
  entt::id_type type_id;
  std::string_view type_name;
  bool is_tag{false};
};

struct EntityInfo {
  entt::entity handle{entt::null};
  uint32_t id{0};
  uint32_t version{0};
  std::string tag_name;
  std::vector<AttachedComponentInfo> attached_components;
};

class EntityIntrospector {
 public:
  static std::vector<EntityInfo> InspectEntities(const entt::registry& registry);
  static std::string GetEntityTag(const entt::registry& registry, entt::entity entity);
  static size_t GetAliveEntityCount(const entt::registry& registry);
  static size_t GetStoragePoolCount(const entt::registry& registry);
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_ENTITY_INTROSPECTOR_H_
