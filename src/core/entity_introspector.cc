/**
 * @file      entity_introspector.cc
 * @brief     Implementation of EnTT entity and storage pool introspector
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/entity_introspector.h"

#include <algorithm>
#include <iterator>

#include "comp/game/dark.h"
#include "comp/identifiers/cloud.h"
#include "comp/identifiers/dino.h"
#include "comp/identifiers/enemy.h"
#include "comp/identifiers/floor.h"
#include "comp/identifiers/moon.h"
#include "comp/identifiers/star.h"

namespace {

bool IsKnownTagType(entt::id_type hash) {
  return hash == entt::type_id<components::identifiers::Dino>().hash() ||
         hash == entt::type_id<components::identifiers::Enemy>().hash() ||
         hash == entt::type_id<components::identifiers::Floor>().hash() ||
         hash == entt::type_id<components::identifiers::Cloud>().hash() ||
         hash == entt::type_id<components::identifiers::Moon>().hash() ||
         hash == entt::type_id<components::identifiers::Star>().hash() ||
         hash == entt::type_id<components::game::Dark>().hash();
}

}  // namespace

std::string omg::EntityIntrospector::GetEntityTag(const entt::registry& registry,
                                                  entt::entity entity) {
  if (!registry.valid(entity)) {
    return "Invalid";
  }

  if (registry.all_of<components::identifiers::Dino>(entity)) {
    return "Dino";
  }
  if (registry.all_of<components::identifiers::Enemy>(entity)) {
    return "Enemy";
  }
  if (registry.all_of<components::identifiers::Floor>(entity)) {
    return "Floor";
  }
  if (registry.all_of<components::identifiers::Cloud>(entity)) {
    return "Cloud";
  }
  if (registry.all_of<components::identifiers::Moon>(entity)) {
    return "Moon";
  }
  if (registry.all_of<components::identifiers::Star>(entity)) {
    return "Star";
  }

  return "Entity";
}

size_t omg::EntityIntrospector::GetAliveEntityCount(const entt::registry& registry) {
  if (const auto* entity_storage = registry.storage<entt::entity>()) {
    return entity_storage->size();
  }
  return 0;
}

size_t omg::EntityIntrospector::GetStoragePoolCount(const entt::registry& registry) {
  return static_cast<size_t>(std::distance(registry.storage().cbegin(), registry.storage().cend()));
}

std::vector<omg::EntityInfo> omg::EntityIntrospector::InspectEntities(
    const entt::registry& registry) {
  std::vector<EntityInfo> result;

  const auto* entity_storage = registry.storage<entt::entity>();
  if (!entity_storage) {
    return result;
  }

  result.reserve(entity_storage->size());

  for (auto it = entity_storage->rbegin(); it != entity_storage->rend(); ++it) {
    entt::entity entity = *it;
    if (!registry.valid(entity)) {
      continue;
    }

    EntityInfo info;
    info.handle = entity;
    info.id = static_cast<uint32_t>(entt::to_entity(entity));
    info.version = static_cast<uint32_t>(entt::to_version(entity));
    info.tag_name = GetEntityTag(registry, entity);

    for (auto [id, storage] : registry.storage()) {
      if (storage.contains(entity)) {
        AttachedComponentInfo comp;
        comp.type_id = storage.info().hash();
        comp.type_name = storage.info().name();
        comp.is_tag = IsKnownTagType(comp.type_id);
        info.attached_components.push_back(comp);
      }
    }

    // Sort attached components alphabetically by name for consistent UI display
    std::sort(info.attached_components.begin(), info.attached_components.end(),
              [](const AttachedComponentInfo& a, const AttachedComponentInfo& b) {
                return a.type_name < b.type_name;
              });

    result.push_back(std::move(info));
  }

  // Sort entities by integral ID ascending
  std::sort(result.begin(), result.end(),
            [](const EntityInfo& a, const EntityInfo& b) {
              return a.id < b.id;
            });

  return result;
}
