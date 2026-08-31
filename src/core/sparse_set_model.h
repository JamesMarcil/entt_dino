/**
 * @file      sparse_set_model.h
 * @brief     Replicated in-memory model of EnTT sparse sets reconstructed from network telemetry
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_SPARSE_SET_MODEL_H_
#define ENTT_DINO_SRC_CORE_SPARSE_SET_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/sparse_set_introspector.h"
#include "net/packet.h"

namespace omg {

class SparseSetModel {
 public:
  SparseSetModel() = default;
  ~SparseSetModel() = default;

  SparseSetModel(const SparseSetModel&) = delete;
  SparseSetModel& operator=(const SparseSetModel&) = delete;

  // Apply a full baseline snapshot:
  void ApplySnapshot(const net::SparseSetSnapshotPayload& snapshot);

  // Apply an incremental delta update:
  bool ApplyDelta(const net::SparseSetDeltaPayload& delta);

  // Clear all stored data:
  void Clear();

  // Queries for UI rendering:
  std::vector<StoragePoolSummary> GetPoolSummaries() const;
  bool GetPoolSummary(uint32_t type_id, StoragePoolSummary& out_summary) const;
  std::vector<DenseSlotInfo> GetDenseSlots(uint32_t type_id) const;
  std::vector<SparseSlotInfo> GetSparseChunk(uint32_t type_id, size_t chunk_index, size_t chunk_size = 64) const;
  IndirectionTrace TraceLookup(uint32_t type_id, uint32_t entity_id) const;
  std::vector<net::EntitySummaryDto> GetAliveEntities() const;
  size_t GetTotalAliveCount() const;
  size_t GetTotalAllocatedPages() const;

  uint64_t last_sequence_id() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_sequence_id_;
  }

  double last_timestamp() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_timestamp_;
  }

  bool has_data() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return has_data_;
  }

 private:
  struct ReplicatedPool {
    StoragePoolSummary summary;
    std::vector<DenseSlotInfo> dense_slots;
    std::unordered_map<uint32_t, SparseSlotInfo> sparse_slots;
  };

  mutable std::mutex mutex_;
  std::unordered_map<uint32_t, ReplicatedPool> pools_;
  std::vector<uint32_t> pool_order_;
  std::unordered_map<uint32_t, net::EntitySummaryDto> alive_entities_;
  uint64_t last_sequence_id_{0};
  double last_timestamp_{0.0};
  size_t total_alive_entities_{0};
  size_t total_allocated_pages_{0};
  bool has_data_{false};
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_SPARSE_SET_MODEL_H_
