/**
 * @file      sparse_set_model.cc
 * @brief     Implementation of replicated in-memory model of EnTT sparse sets
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/sparse_set_model.h"

#include <algorithm>

namespace omg {

void SparseSetModel::ApplySnapshot(const net::SparseSetSnapshotPayload& snapshot) {
  std::lock_guard<std::mutex> lock(mutex_);

  pools_.clear();
  pool_order_.clear();
  alive_entities_.clear();

  last_sequence_id_ = snapshot.sequence_id;
  last_timestamp_ = snapshot.timestamp;
  total_alive_entities_ = snapshot.total_alive_entities;
  total_allocated_pages_ = snapshot.total_allocated_pages;
  has_data_ = true;

  for (const auto& e : snapshot.alive_entities) {
    alive_entities_[e.id] = e;
  }

  for (const auto& pool_snapshot : snapshot.pools) {
    uint32_t type_id = pool_snapshot.summary.type_id;
    pool_order_.push_back(type_id);

    ReplicatedPool rep;
    rep.summary.type_id = pool_snapshot.summary.type_id;
    rep.summary.type_name = pool_snapshot.summary.type_name;
    rep.summary.category = static_cast<StorageCategory>(pool_snapshot.summary.category);
    rep.summary.size = pool_snapshot.summary.size;
    rep.summary.capacity = pool_snapshot.summary.capacity;
    rep.summary.extent = pool_snapshot.summary.extent;
    rep.summary.page_size = pool_snapshot.summary.page_size;
    rep.summary.allocated_pages = pool_snapshot.summary.allocated_pages;
    rep.summary.policy = static_cast<entt::deletion_policy>(pool_snapshot.summary.policy);
    rep.summary.is_contiguous = pool_snapshot.summary.is_contiguous;
    rep.summary.estimated_memory_bytes = pool_snapshot.summary.estimated_memory_bytes;

    rep.dense_slots.reserve(pool_snapshot.dense_slots.size());
    for (const auto& slot : pool_snapshot.dense_slots) {
      DenseSlotInfo info;
      info.dense_index = slot.dense_index;
      info.entity = entt::entt_traits<entt::entity>::construct(slot.entity_id, slot.version);
      info.entity_id = slot.entity_id;
      info.version = slot.version;
      info.tag_name = slot.tag_name;
      info.payload_preview = slot.payload_preview;
      info.is_linked = slot.is_linked;
      rep.dense_slots.push_back(std::move(info));
    }

    for (const auto& slot : pool_snapshot.sparse_slots) {
      SparseSlotInfo info;
      info.entity_id = slot.entity_id;
      info.is_alive_in_registry = slot.is_alive_in_registry;
      info.is_assigned = slot.is_assigned;
      info.mapped_dense_index = slot.mapped_dense_index;
      info.stored_version = slot.stored_version;
      info.version_matches = slot.version_matches;
      rep.sparse_slots[slot.entity_id] = info;
    }

    pools_[type_id] = std::move(rep);
  }
}

bool SparseSetModel::ApplyDelta(const net::SparseSetDeltaPayload& delta) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (!has_data_) {
    return false;
  }

  last_sequence_id_ = delta.sequence_id;
  last_timestamp_ = delta.timestamp;

  // 1. Apply Entity Lifecycle Changes
  for (const auto& e : delta.spawned_entities) {
    alive_entities_[e.id] = e;
  }
  for (uint32_t id : delta.destroyed_entity_ids) {
    alive_entities_.erase(id);
  }
  total_alive_entities_ = alive_entities_.size();

  // 2. Apply Storage Pool Deltas
  for (const auto& pool_delta : delta.pool_deltas) {
    auto it = pools_.find(pool_delta.type_id);
    if (it == pools_.end()) {
      continue;
    }

    auto& rep = it->second;

    if (pool_delta.metadata_changed) {
      rep.summary.size = pool_delta.new_size;
      rep.summary.capacity = pool_delta.new_capacity;
      rep.summary.extent = pool_delta.new_extent;
      rep.summary.allocated_pages = pool_delta.new_allocated_pages;
      rep.summary.estimated_memory_bytes = pool_delta.new_estimated_memory_bytes;
    }

    // Apply dense array mutations
    for (const auto& slot_dto : pool_delta.updated_dense_slots) {
      DenseSlotInfo info;
      info.dense_index = slot_dto.dense_index;
      info.entity = entt::entt_traits<entt::entity>::construct(slot_dto.entity_id, slot_dto.version);
      info.entity_id = slot_dto.entity_id;
      info.version = slot_dto.version;
      info.tag_name = slot_dto.tag_name;
      info.payload_preview = slot_dto.payload_preview;
      info.is_linked = slot_dto.is_linked;

      if (slot_dto.dense_index < rep.dense_slots.size()) {
        rep.dense_slots[slot_dto.dense_index] = std::move(info);
      } else if (slot_dto.dense_index == rep.dense_slots.size()) {
        rep.dense_slots.push_back(std::move(info));
      } else {
        rep.dense_slots.resize(slot_dto.dense_index + 1);
        rep.dense_slots[slot_dto.dense_index] = std::move(info);
      }
    }

    if (rep.summary.size < rep.dense_slots.size()) {
      rep.dense_slots.resize(rep.summary.size);
    }

    // Apply sparse array mutations
    for (const auto& sparse_dto : pool_delta.updated_sparse_slots) {
      SparseSlotInfo info;
      info.entity_id = sparse_dto.entity_id;
      info.is_alive_in_registry = sparse_dto.is_alive_in_registry;
      info.is_assigned = sparse_dto.is_assigned;
      info.mapped_dense_index = sparse_dto.mapped_dense_index;
      info.stored_version = sparse_dto.stored_version;
      info.version_matches = sparse_dto.version_matches;
      rep.sparse_slots[sparse_dto.entity_id] = info;
    }
  }

  // Recalculate total allocated pages
  size_t total_pages = 0;
  for (const auto& [id, pool] : pools_) {
    total_pages += pool.summary.allocated_pages;
  }
  total_allocated_pages_ = total_pages;

  return true;
}

void SparseSetModel::Clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  pools_.clear();
  pool_order_.clear();
  alive_entities_.clear();
  last_sequence_id_ = 0;
  last_timestamp_ = 0.0;
  total_alive_entities_ = 0;
  total_allocated_pages_ = 0;
  has_data_ = false;
}

std::vector<StoragePoolSummary> SparseSetModel::GetPoolSummaries() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<StoragePoolSummary> result;
  result.reserve(pool_order_.size());

  for (uint32_t id : pool_order_) {
    auto it = pools_.find(id);
    if (it != pools_.end()) {
      result.push_back(it->second.summary);
    }
  }
  return result;
}

bool SparseSetModel::GetPoolSummary(uint32_t type_id, StoragePoolSummary& out_summary) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = pools_.find(type_id);
  if (it != pools_.end()) {
    out_summary = it->second.summary;
    return true;
  }
  return false;
}

std::vector<DenseSlotInfo> SparseSetModel::GetDenseSlots(uint32_t type_id) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = pools_.find(type_id);
  if (it != pools_.end()) {
    return it->second.dense_slots;
  }
  return {};
}

std::vector<SparseSlotInfo> SparseSetModel::GetSparseChunk(
    uint32_t type_id, size_t chunk_index, size_t chunk_size) const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<SparseSlotInfo> result;
  result.reserve(chunk_size);

  uint32_t start_id = static_cast<uint32_t>(chunk_index * chunk_size);
  uint32_t end_id = start_id + static_cast<uint32_t>(chunk_size);

  auto pool_it = pools_.find(type_id);
  const ReplicatedPool* pool = (pool_it != pools_.end()) ? &pool_it->second : nullptr;

  for (uint32_t id = start_id; id < end_id; ++id) {
    if (pool) {
      auto slot_it = pool->sparse_slots.find(id);
      if (slot_it != pool->sparse_slots.end()) {
        result.push_back(slot_it->second);
        continue;
      }
    }

    SparseSlotInfo slot;
    slot.entity_id = id;
    auto ent_it = alive_entities_.find(id);
    if (ent_it != alive_entities_.end()) {
      slot.is_alive_in_registry = true;
      slot.stored_version = ent_it->second.version;
      slot.is_assigned = false;
      slot.version_matches = false;
    } else {
      slot.is_alive_in_registry = false;
      slot.is_assigned = false;
      slot.stored_version = 0;
      slot.version_matches = false;
    }
    result.push_back(slot);
  }

  return result;
}

IndirectionTrace SparseSetModel::TraceLookup(uint32_t type_id, uint32_t entity_id) const {
  std::lock_guard<std::mutex> lock(mutex_);
  IndirectionTrace trace;
  trace.entity_id = entity_id;

  auto ent_it = alive_entities_.find(entity_id);
  if (ent_it != alive_entities_.end()) {
    trace.entity_version = ent_it->second.version;
    trace.target_entity = entt::entt_traits<entt::entity>::construct(entity_id, trace.entity_version);
  } else {
    trace.entity_version = 0;
    trace.target_entity = entt::entt_traits<entt::entity>::construct(entity_id, 0);
  }

  constexpr size_t kPageSize = 4096;
  trace.page_index = entity_id / kPageSize;
  trace.offset_in_page = entity_id % kPageSize;

  auto pool_it = pools_.find(type_id);
  if (pool_it != pools_.end()) {
    const auto& pool = pool_it->second;
    trace.has_page = (trace.page_index * kPageSize < pool.summary.extent);

    auto slot_it = pool.sparse_slots.find(entity_id);
    if (slot_it != pool.sparse_slots.end() && slot_it->second.is_assigned) {
      const auto& slot = slot_it->second;
      trace.is_contained = true;
      trace.dense_index = slot.mapped_dense_index;
      trace.sparse_version = slot.stored_version;
      trace.version_valid = slot.version_matches;

      if (trace.dense_index < pool.dense_slots.size()) {
        const auto& dense_slot = pool.dense_slots[trace.dense_index];
        trace.dense_entity = dense_slot.entity;
        trace.payload_preview = dense_slot.payload_preview;
      }
    }
  }

  return trace;
}

std::vector<net::EntitySummaryDto> SparseSetModel::GetAliveEntities() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<net::EntitySummaryDto> result;
  result.reserve(alive_entities_.size());
  for (const auto& [id, e] : alive_entities_) {
    result.push_back(e);
  }
  std::sort(result.begin(), result.end(), [](const net::EntitySummaryDto& a, const net::EntitySummaryDto& b) {
    return a.id < b.id;
  });
  return result;
}

size_t SparseSetModel::GetTotalAliveCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return total_alive_entities_;
}

size_t SparseSetModel::GetTotalAllocatedPages() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return total_allocated_pages_;
}

}  // namespace omg
