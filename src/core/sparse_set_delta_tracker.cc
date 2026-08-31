/**
 * @file      sparse_set_delta_tracker.cc
 * @brief     Implementation of differential tracker for EnTT sparse set storage pools
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/sparse_set_delta_tracker.h"

#include "core/entity_introspector.h"
#include "core/sparse_set_introspector.h"

namespace omg {

net::SparseSetSnapshotPayload SparseSetDeltaTracker::CaptureSnapshot(
    const entt::registry& registry, uint64_t sequence_id, double timestamp) {
  net::SparseSetSnapshotPayload snapshot;
  snapshot.sequence_id = sequence_id;
  snapshot.timestamp = timestamp;
  baseline_sequence_id_ = sequence_id;

  shadow_alive_entities_.clear();
  shadow_pools_.clear();

  // 1. Alive Entities
  const auto alive = EntityIntrospector::InspectEntities(registry);
  snapshot.total_alive_entities = alive.size();
  snapshot.total_allocated_pages = SparseSetIntrospector::GetTotalAllocatedPages(registry);

  snapshot.alive_entities.reserve(alive.size());
  for (const auto& ent : alive) {
    net::EntitySummaryDto dto;
    dto.id = ent.id;
    dto.version = ent.version;
    dto.tag_name = ent.tag_name;
    snapshot.alive_entities.push_back(dto);
    shadow_alive_entities_[dto.id] = dto;
  }

  // 2. Storage Pools
  const auto pools = SparseSetIntrospector::InspectPools(registry);
  snapshot.pools.reserve(pools.size());

  for (const auto& pool : pools) {
    net::PoolSnapshotDto pool_dto;
    pool_dto.summary.type_id = pool.type_id;
    pool_dto.summary.type_name = pool.type_name;
    pool_dto.summary.category = static_cast<uint8_t>(pool.category);
    pool_dto.summary.size = pool.size;
    pool_dto.summary.capacity = pool.capacity;
    pool_dto.summary.extent = pool.extent;
    pool_dto.summary.page_size = pool.page_size;
    pool_dto.summary.allocated_pages = pool.allocated_pages;
    pool_dto.summary.policy = static_cast<uint8_t>(pool.policy);
    pool_dto.summary.is_contiguous = pool.is_contiguous;
    pool_dto.summary.estimated_memory_bytes = pool.estimated_memory_bytes;

    ShadowPool shadow;
    shadow.type_id = pool.type_id;
    shadow.summary = pool;

    // Dense Slots
    const auto dense_slots = SparseSetIntrospector::InspectDenseArray(registry, pool.type_id);
    pool_dto.dense_slots.reserve(dense_slots.size());
    shadow.dense_slots.reserve(dense_slots.size());

    for (const auto& slot : dense_slots) {
      net::DenseSlotDto slot_dto;
      slot_dto.dense_index = slot.dense_index;
      slot_dto.entity_id = slot.entity_id;
      slot_dto.version = slot.version;
      slot_dto.tag_name = slot.tag_name;
      slot_dto.payload_preview = slot.payload_preview;
      slot_dto.is_linked = slot.is_linked;
      pool_dto.dense_slots.push_back(slot_dto);

      ShadowDenseSlot shadow_slot;
      shadow_slot.entity_id = slot.entity_id;
      shadow_slot.version = slot.version;
      shadow_slot.tag_name = slot.tag_name;
      shadow_slot.payload_preview = slot.payload_preview;
      shadow.dense_slots.push_back(std::move(shadow_slot));
    }

    // Sparse Slots (for active extent chunks up to max alive entity + buffer)
    size_t chunk_count = (pool.extent > 0) ? (pool.extent + 63) / 64 : 1;
    if (chunk_count > 4) chunk_count = 4; // Snapshot initial pages

    for (size_t c = 0; c < chunk_count; ++c) {
      auto sparse_chunk = SparseSetIntrospector::InspectSparsePage(registry, pool.type_id, c, 64);
      for (const auto& slot : sparse_chunk) {
        net::SparseSlotDto slot_dto;
        slot_dto.entity_id = slot.entity_id;
        slot_dto.is_alive_in_registry = slot.is_alive_in_registry;
        slot_dto.is_assigned = slot.is_assigned;
        slot_dto.mapped_dense_index = slot.mapped_dense_index;
        slot_dto.stored_version = slot.stored_version;
        slot_dto.version_matches = slot.version_matches;
        pool_dto.sparse_slots.push_back(slot_dto);
        shadow.sparse_slots[slot.entity_id] = slot;
      }
    }

    snapshot.pools.push_back(std::move(pool_dto));
    shadow_pools_[pool.type_id] = std::move(shadow);
  }

  is_initialized_ = true;
  return snapshot;
}

bool SparseSetDeltaTracker::ComputeDelta(
    const entt::registry& registry,
    uint64_t sequence_id,
    uint64_t frame_number,
    double timestamp,
    net::SparseSetDeltaPayload& out_delta) {
  if (!is_initialized_) {
    return false;
  }

  out_delta.sequence_id = sequence_id;
  out_delta.base_sequence_id = baseline_sequence_id_;
  out_delta.frame_number = frame_number;
  out_delta.timestamp = timestamp;
  out_delta.spawned_entities.clear();
  out_delta.destroyed_entity_ids.clear();
  out_delta.pool_deltas.clear();

  // 1. Check Alive Entities Lifecycle
  const auto current_alive = EntityIntrospector::InspectEntities(registry);
  std::unordered_map<uint32_t, net::EntitySummaryDto> current_alive_map;
  current_alive_map.reserve(current_alive.size());

  for (const auto& ent : current_alive) {
    net::EntitySummaryDto dto;
    dto.id = ent.id;
    dto.version = ent.version;
    dto.tag_name = ent.tag_name;
    current_alive_map[dto.id] = dto;

    if (shadow_alive_entities_.find(dto.id) == shadow_alive_entities_.end()) {
      out_delta.spawned_entities.push_back(dto);
    }
  }

  for (const auto& [id, old_dto] : shadow_alive_entities_) {
    if (current_alive_map.find(id) == current_alive_map.end()) {
      out_delta.destroyed_entity_ids.push_back(id);
    }
  }
  shadow_alive_entities_ = current_alive_map;

  // 2. Check Storage Pools Mutations
  const auto current_pools = SparseSetIntrospector::InspectPools(registry);

  for (const auto& pool : current_pools) {
    auto shadow_it = shadow_pools_.find(pool.type_id);
    if (shadow_it == shadow_pools_.end()) {
      // New pool appeared
      ShadowPool new_shadow;
      new_shadow.type_id = pool.type_id;
      new_shadow.summary = pool;
      shadow_pools_[pool.type_id] = std::move(new_shadow);
      shadow_it = shadow_pools_.find(pool.type_id);
    }

    auto& shadow = shadow_it->second;
    net::PoolDeltaDto pool_delta;
    pool_delta.type_id = pool.type_id;

    bool metadata_changed = (pool.size != shadow.summary.size ||
                             pool.capacity != shadow.summary.capacity ||
                             pool.extent != shadow.summary.extent ||
                             pool.allocated_pages != shadow.summary.allocated_pages ||
                             pool.estimated_memory_bytes != shadow.summary.estimated_memory_bytes);

    if (metadata_changed) {
      pool_delta.metadata_changed = true;
      pool_delta.new_size = pool.size;
      pool_delta.new_capacity = pool.capacity;
      pool_delta.new_extent = pool.extent;
      pool_delta.new_allocated_pages = pool.allocated_pages;
      pool_delta.new_estimated_memory_bytes = pool.estimated_memory_bytes;
      shadow.summary = pool;
    }

    // Inspect Dense Array
    const auto current_dense = SparseSetIntrospector::InspectDenseArray(registry, pool.type_id);
    std::vector<ShadowDenseSlot> new_shadow_dense;
    new_shadow_dense.reserve(current_dense.size());

    for (size_t i = 0; i < current_dense.size(); ++i) {
      const auto& cur_slot = current_dense[i];
      ShadowDenseSlot cur_shadow;
      cur_shadow.entity_id = cur_slot.entity_id;
      cur_shadow.version = cur_slot.version;
      cur_shadow.tag_name = cur_slot.tag_name;
      cur_shadow.payload_preview = cur_slot.payload_preview;

      bool slot_changed = false;
      if (i >= shadow.dense_slots.size()) {
        slot_changed = true;
      } else {
        const auto& old_slot = shadow.dense_slots[i];
        if (old_slot.entity_id != cur_slot.entity_id ||
            old_slot.version != cur_slot.version ||
            old_slot.payload_preview != cur_slot.payload_preview) {
          slot_changed = true;
        }
      }

      if (slot_changed) {
        net::DenseSlotDto slot_dto;
        slot_dto.dense_index = cur_slot.dense_index;
        slot_dto.entity_id = cur_slot.entity_id;
        slot_dto.version = cur_slot.version;
        slot_dto.tag_name = cur_slot.tag_name;
        slot_dto.payload_preview = cur_slot.payload_preview;
        slot_dto.is_linked = cur_slot.is_linked;
        pool_delta.updated_dense_slots.push_back(std::move(slot_dto));
      }

      new_shadow_dense.push_back(std::move(cur_shadow));
    }
    shadow.dense_slots = std::move(new_shadow_dense);

    // Inspect Sparse Slots for changed/active entities
    size_t chunk_count = (pool.extent > 0) ? (pool.extent + 63) / 64 : 1;
    if (chunk_count > 4) chunk_count = 4;

    for (size_t c = 0; c < chunk_count; ++c) {
      auto sparse_chunk = SparseSetIntrospector::InspectSparsePage(registry, pool.type_id, c, 64);
      for (const auto& slot : sparse_chunk) {
        auto old_sp_it = shadow.sparse_slots.find(slot.entity_id);
        bool sp_changed = false;

        if (old_sp_it == shadow.sparse_slots.end()) {
          sp_changed = true;
        } else {
          const auto& old_sp = old_sp_it->second;
          if (old_sp.is_alive_in_registry != slot.is_alive_in_registry ||
              old_sp.is_assigned != slot.is_assigned ||
              old_sp.mapped_dense_index != slot.mapped_dense_index ||
              old_sp.stored_version != slot.stored_version ||
              old_sp.version_matches != slot.version_matches) {
            sp_changed = true;
          }
        }

        if (sp_changed) {
          net::SparseSlotDto slot_dto;
          slot_dto.entity_id = slot.entity_id;
          slot_dto.is_alive_in_registry = slot.is_alive_in_registry;
          slot_dto.is_assigned = slot.is_assigned;
          slot_dto.mapped_dense_index = slot.mapped_dense_index;
          slot_dto.stored_version = slot.stored_version;
          slot_dto.version_matches = slot.version_matches;
          pool_delta.updated_sparse_slots.push_back(slot_dto);
          shadow.sparse_slots[slot.entity_id] = slot;
        }
      }
    }

    if (pool_delta.metadata_changed ||
        !pool_delta.updated_dense_slots.empty() ||
        !pool_delta.updated_sparse_slots.empty()) {
      out_delta.pool_deltas.push_back(std::move(pool_delta));
    }
  }

  return true;
}

void SparseSetDeltaTracker::Reset() {
  shadow_alive_entities_.clear();
  shadow_pools_.clear();
  is_initialized_ = false;
  baseline_sequence_id_ = 1;
}

}  // namespace omg
