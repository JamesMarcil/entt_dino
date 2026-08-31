/**
 * @file      sparse_set_introspector.cc
 * @brief     Implementation of EnTT sparse set data structures introspector
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/sparse_set_introspector.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "comp/game/dark.h"
#include "comp/game/highscore.h"
#include "comp/game/score.h"
#include "comp/game/speed.h"
#include "comp/game/state.h"
#include "comp/graphics/animation.h"
#include "comp/graphics/bounds.h"
#include "comp/graphics/sprite.h"
#include "comp/graphics/transform.h"
#include "comp/identifiers/cloud.h"
#include "comp/identifiers/dino.h"
#include "comp/identifiers/enemy.h"
#include "comp/identifiers/floor.h"
#include "comp/identifiers/moon.h"
#include "comp/identifiers/star.h"
#include "comp/physics/collider.h"
#include "comp/physics/gravity.h"
#include "comp/physics/rigid_body.h"
#include "comp/physics/transform.h"
#include "core/entity_introspector.h"

namespace {

constexpr size_t kSparsePageSize = 4096;

bool IsKnownTagType(entt::id_type hash) {
  return hash == entt::type_id<components::identifiers::Dino>().hash() ||
         hash == entt::type_id<components::identifiers::Enemy>().hash() ||
         hash == entt::type_id<components::identifiers::Floor>().hash() ||
         hash == entt::type_id<components::identifiers::Cloud>().hash() ||
         hash == entt::type_id<components::identifiers::Moon>().hash() ||
         hash == entt::type_id<components::identifiers::Star>().hash() ||
         hash == entt::type_id<components::game::Dark>().hash();
}

size_t GetComponentTypeSize(entt::id_type hash) {
  if (hash == entt::type_id<components::physics::Transform>().hash()) {
    return sizeof(components::physics::Transform);
  }
  if (hash == entt::type_id<components::physics::RigidBody>().hash()) {
    return sizeof(components::physics::RigidBody);
  }
  if (hash == entt::type_id<components::physics::Collider>().hash()) {
    return sizeof(components::physics::Collider);
  }
  if (hash == entt::type_id<components::physics::Gravity>().hash()) {
    return sizeof(components::physics::Gravity);
  }
  if (hash == entt::type_id<components::graphics::Transform>().hash()) {
    return sizeof(components::graphics::Transform);
  }
  if (hash == entt::type_id<components::graphics::Sprite>().hash()) {
    return sizeof(components::graphics::Sprite);
  }
  if (hash == entt::type_id<components::graphics::Animation>().hash()) {
    return sizeof(components::graphics::Animation);
  }
  if (hash == entt::type_id<components::graphics::Bounds>().hash()) {
    return sizeof(components::graphics::Bounds);
  }
  if (hash == entt::type_id<components::game::Score>().hash()) {
    return sizeof(components::game::Score);
  }
  if (hash == entt::type_id<components::game::Highscore>().hash()) {
    return sizeof(components::game::Highscore);
  }
  if (hash == entt::type_id<components::game::Speed>().hash()) {
    return sizeof(components::game::Speed);
  }
  if (hash == entt::type_id<components::game::State>().hash()) {
    return sizeof(components::game::State);
  }
  return 0;  // Tag components or unknown
}

}  // namespace

std::string omg::SparseSetIntrospector::FormatPayloadPreview(
    const entt::registry& registry, entt::entity entity, entt::id_type type_id) {
  char buf[256];

  if (type_id == entt::type_id<components::physics::Transform>().hash()) {
    if (const auto* c = registry.try_get<components::physics::Transform>(entity)) {
      std::snprintf(buf, sizeof(buf), "x:%d y:%d w:%d h:%d",
                    c->position.x, c->position.y, c->position.w, c->position.h);
      return buf;
    }
  } else if (type_id == entt::type_id<components::graphics::Transform>().hash()) {
    if (const auto* c = registry.try_get<components::graphics::Transform>(entity)) {
      std::snprintf(buf, sizeof(buf), "x:%d y:%d w:%d h:%d",
                    c->position.x, c->position.y, c->position.w, c->position.h);
      return buf;
    }
  } else if (type_id == entt::type_id<components::physics::RigidBody>().hash()) {
    if (const auto* c = registry.try_get<components::physics::RigidBody>(entity)) {
      std::snprintf(buf, sizeof(buf), "vel=(%.2f, %.2f) acc=(%.2f, %.2f)",
                    c->velocity.x, c->velocity.y, c->acceleration.x, c->acceleration.y);
      return buf;
    }
  } else if (type_id == entt::type_id<components::physics::Collider>().hash()) {
    if (const auto* c = registry.try_get<components::physics::Collider>(entity)) {
      std::snprintf(buf, sizeof(buf), "box={%d, %d, %d, %d}",
                    c->box.x, c->box.y, c->box.w, c->box.h);
      return buf;
    }
  } else if (type_id == entt::type_id<components::physics::Gravity>().hash()) {
    if (const auto* c = registry.try_get<components::physics::Gravity>(entity)) {
      std::snprintf(buf, sizeof(buf), "force=(%.2f, %.2f)", c->force.x, c->force.y);
      return buf;
    }
  } else if (type_id == entt::type_id<components::graphics::Sprite>().hash()) {
    if (const auto* c = registry.try_get<components::graphics::Sprite>(entity)) {
      std::snprintf(buf, sizeof(buf), "clip={%d, %d, %d, %d}",
                    c->clip.x, c->clip.y, c->clip.w, c->clip.h);
      return buf;
    }
  } else if (type_id == entt::type_id<components::graphics::Animation>().hash()) {
    if (const auto* c = registry.try_get<components::graphics::Animation>(entity)) {
      std::snprintf(buf, sizeof(buf), "frame=%zu/%zu elapsed=%ums",
                    c->current_frame + 1, c->frames.size(), c->elapsed);
      return buf;
    }
  } else if (type_id == entt::type_id<components::graphics::Bounds>().hash()) {
    if (const auto* c = registry.try_get<components::graphics::Bounds>(entity)) {
      std::snprintf(buf, sizeof(buf), "bounds={%d, %d, %d, %d}",
                    c->position.x, c->position.y, c->position.w, c->position.h);
      return buf;
    }
  } else if (type_id == entt::type_id<components::game::Score>().hash()) {
    if (const auto* c = registry.try_get<components::game::Score>(entity)) {
      std::snprintf(buf, sizeof(buf), "value=%u", c->value);
      return buf;
    }
  } else if (type_id == entt::type_id<components::game::Highscore>().hash()) {
    if (const auto* c = registry.try_get<components::game::Highscore>(entity)) {
      std::snprintf(buf, sizeof(buf), "value=%u", c->value);
      return buf;
    }
  } else if (type_id == entt::type_id<components::game::Speed>().hash()) {
    if (const auto* c = registry.try_get<components::game::Speed>(entity)) {
      std::snprintf(buf, sizeof(buf), "value=%.2f", c->value);
      return buf;
    }
  } else if (type_id == entt::type_id<components::game::State>().hash()) {
    if (const auto* c = registry.try_get<components::game::State>(entity)) {
      std::snprintf(buf, sizeof(buf), "state=\"%s\"", c->value.c_str());
      return buf;
    }
  } else if (IsKnownTagType(type_id)) {
    return "[Tag Component]";
  } else if (type_id == kEntityPoolTypeId) {
    return "[Entity Handle]";
  }

  return "[Opaque Data]";
}

std::vector<omg::StoragePoolSummary> omg::SparseSetIntrospector::InspectPools(
    const entt::registry& registry) {
  std::vector<StoragePoolSummary> result;

  // 1. Inspect Entity Storage Pool
  if (const auto* entity_storage = registry.storage<entt::entity>()) {
    StoragePoolSummary summary;
    summary.type_id = kEntityPoolTypeId;
    summary.type_name = "[Entity Pool] (entt::entity)";
    summary.category = StorageCategory::EntityStorage;
    summary.size = entity_storage->size();
    summary.capacity = entity_storage->capacity();
    summary.extent = entity_storage->extent();
    summary.page_size = kSparsePageSize;
    summary.allocated_pages = summary.extent > 0 ? (summary.extent + kSparsePageSize - 1) / kSparsePageSize : 0;
    summary.policy = entity_storage->policy();
    summary.is_contiguous = entity_storage->contiguous();
    summary.estimated_memory_bytes = (summary.capacity * sizeof(entt::entity)) +
                                     (summary.allocated_pages * kSparsePageSize * sizeof(entt::entity));
    result.push_back(summary);
  }

  // 2. Inspect Component Pools
  for (auto [id, storage] : registry.storage()) {
    StoragePoolSummary summary;
    summary.type_id = id;
    summary.type_name = std::string(storage.info().name());
    summary.category = IsKnownTagType(id) ? StorageCategory::TagComponent : StorageCategory::DataComponent;
    summary.size = storage.size();
    summary.capacity = storage.capacity();
    summary.extent = storage.extent();
    summary.page_size = kSparsePageSize;
    summary.allocated_pages = summary.extent > 0 ? (summary.extent + kSparsePageSize - 1) / kSparsePageSize : 0;
    summary.policy = storage.policy();
    summary.is_contiguous = storage.contiguous();

    size_t comp_size = GetComponentTypeSize(id);
    summary.estimated_memory_bytes = (summary.capacity * sizeof(entt::entity)) +
                                     (summary.allocated_pages * kSparsePageSize * sizeof(entt::entity)) +
                                     (summary.capacity * comp_size);
    result.push_back(summary);
  }

  // Sort component pools: Data components first, then Tag components, sorted alphabetically
  std::sort(result.begin() + 1, result.end(),
            [](const StoragePoolSummary& a, const StoragePoolSummary& b) {
              if (a.category != b.category) {
                return static_cast<int>(a.category) < static_cast<int>(b.category);
              }
              return a.type_name < b.type_name;
            });

  return result;
}

std::vector<omg::DenseSlotInfo> omg::SparseSetIntrospector::InspectDenseArray(
    const entt::registry& registry, entt::id_type type_id) {
  std::vector<DenseSlotInfo> result;

  if (type_id == kEntityPoolTypeId) {
    const auto* entity_storage = registry.storage<entt::entity>();
    if (!entity_storage) return result;

    result.reserve(entity_storage->size());
    for (size_t i = 0; i < entity_storage->size(); ++i) {
      entt::entity ent = (*entity_storage)[i];
      DenseSlotInfo slot;
      slot.dense_index = i;
      slot.entity = ent;
      slot.entity_id = static_cast<uint32_t>(entt::to_entity(ent));
      slot.version = static_cast<uint32_t>(entt::to_version(ent));
      slot.tag_name = EntityIntrospector::GetEntityTag(registry, ent);
      slot.payload_preview = FormatPayloadPreview(registry, ent, type_id);
      slot.is_linked = entity_storage->contains(ent) && entity_storage->index(ent) == i;
      result.push_back(std::move(slot));
    }
    return result;
  }

  for (auto [id, storage] : registry.storage()) {
    if (id == type_id) {
      result.reserve(storage.size());
      for (size_t i = 0; i < storage.size(); ++i) {
        entt::entity ent = storage[i];
        DenseSlotInfo slot;
        slot.dense_index = i;
        slot.entity = ent;
        slot.entity_id = static_cast<uint32_t>(entt::to_entity(ent));
        slot.version = static_cast<uint32_t>(entt::to_version(ent));
        slot.tag_name = EntityIntrospector::GetEntityTag(registry, ent);
        slot.payload_preview = FormatPayloadPreview(registry, ent, type_id);
        slot.is_linked = storage.contains(ent) && storage.index(ent) == i;
        result.push_back(std::move(slot));
      }
      break;
    }
  }

  return result;
}

std::vector<omg::SparseSlotInfo> omg::SparseSetIntrospector::InspectSparsePage(
    const entt::registry& registry,
    entt::id_type type_id,
    size_t chunk_index,
    size_t chunk_size) {
  std::vector<SparseSlotInfo> result;
  result.reserve(chunk_size);

  uint32_t start_id = static_cast<uint32_t>(chunk_index * chunk_size);
  uint32_t end_id = start_id + static_cast<uint32_t>(chunk_size);

  if (type_id == kEntityPoolTypeId) {
    const auto* entity_storage = registry.storage<entt::entity>();
    for (uint32_t id = start_id; id < end_id; ++id) {
      SparseSlotInfo slot;
      slot.entity_id = id;

      entt::entity slot_dummy = entt::entt_traits<entt::entity>::construct(id, 0);
      auto current_ver = registry.current(slot_dummy);
      entt::entity current_ent = entt::entt_traits<entt::entity>::construct(id, current_ver);

      slot.is_alive_in_registry = registry.valid(current_ent);
      slot.stored_version = static_cast<uint32_t>(current_ver);

      if (slot.is_alive_in_registry && entity_storage && entity_storage->contains(current_ent)) {
        slot.is_assigned = true;
        slot.mapped_dense_index = entity_storage->index(current_ent);
        slot.version_matches = true;
      }
      result.push_back(slot);
    }
    return result;
  }

  for (auto [id, storage] : registry.storage()) {
    if (id == type_id) {
      for (uint32_t ent_id = start_id; ent_id < end_id; ++ent_id) {
        SparseSlotInfo slot;
        slot.entity_id = ent_id;

        entt::entity slot_dummy = entt::entt_traits<entt::entity>::construct(ent_id, 0);
        auto current_ver = registry.current(slot_dummy);
        entt::entity current_ent = entt::entt_traits<entt::entity>::construct(ent_id, current_ver);

        slot.is_alive_in_registry = registry.valid(current_ent);
        slot.stored_version = static_cast<uint32_t>(current_ver);

        if (slot.is_alive_in_registry && storage.contains(current_ent)) {
          slot.is_assigned = true;
          slot.mapped_dense_index = storage.index(current_ent);
          slot.version_matches = true;
        } else {
          auto storage_ver = storage.current(slot_dummy);
          entt::entity storage_ent = entt::entt_traits<entt::entity>::construct(ent_id, storage_ver);
          if (storage.contains(storage_ent)) {
            slot.is_assigned = true;
            slot.mapped_dense_index = storage.index(storage_ent);
            slot.stored_version = static_cast<uint32_t>(storage_ver);
            slot.version_matches = (storage_ver == current_ver);
          }
        }
        result.push_back(slot);
      }
      break;
    }
  }

  return result;
}

omg::IndirectionTrace omg::SparseSetIntrospector::TraceLookup(
    const entt::registry& registry, entt::id_type type_id, entt::entity entity) {
  IndirectionTrace trace;
  trace.target_entity = entity;

  if (entity == entt::null) {
    return trace;
  }

  trace.entity_id = static_cast<uint32_t>(entt::to_entity(entity));
  trace.entity_version = static_cast<uint32_t>(entt::to_version(entity));
  trace.page_index = trace.entity_id / kSparsePageSize;
  trace.offset_in_page = trace.entity_id % kSparsePageSize;

  if (type_id == kEntityPoolTypeId) {
    const auto* entity_storage = registry.storage<entt::entity>();
    if (entity_storage) {
      trace.has_page = (trace.page_index * kSparsePageSize < entity_storage->extent());
      trace.is_contained = entity_storage->contains(entity);
      if (trace.is_contained) {
        trace.dense_index = entity_storage->index(entity);
        trace.sparse_version = static_cast<uint32_t>(entity_storage->current(entity));
        trace.version_valid = (trace.sparse_version == trace.entity_version);
        if (trace.dense_index < entity_storage->size()) {
          trace.dense_entity = (*entity_storage)[trace.dense_index];
        }
        trace.payload_preview = FormatPayloadPreview(registry, entity, type_id);
      }
    }
    return trace;
  }

  for (auto [id, storage] : registry.storage()) {
    if (id == type_id) {
      trace.has_page = (trace.page_index * kSparsePageSize < storage.extent());
      trace.is_contained = storage.contains(entity);
      if (trace.is_contained) {
        trace.dense_index = storage.index(entity);
        trace.sparse_version = static_cast<uint32_t>(storage.current(entity));
        trace.version_valid = (trace.sparse_version == trace.entity_version);
        if (trace.dense_index < storage.size()) {
          trace.dense_entity = storage[trace.dense_index];
        }
        trace.payload_preview = FormatPayloadPreview(registry, entity, type_id);
      }
      break;
    }
  }

  return trace;
}

size_t omg::SparseSetIntrospector::GetTotalAllocatedPages(const entt::registry& registry) {
  size_t total = 0;
  if (const auto* entity_storage = registry.storage<entt::entity>()) {
    if (entity_storage->extent() > 0) {
      total += (entity_storage->extent() + kSparsePageSize - 1) / kSparsePageSize;
    }
  }
  for (auto [id, storage] : registry.storage()) {
    if (storage.extent() > 0) {
      total += (storage.extent() + kSparsePageSize - 1) / kSparsePageSize;
    }
  }
  return total;
}
