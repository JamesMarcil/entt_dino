/**
 * @file      sparse_set_delta_tracker.h
 * @brief     Differential tracker for EnTT sparse set storage pools to produce delta telemetry
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_SPARSE_SET_DELTA_TRACKER_H_
#define ENTT_DINO_SRC_CORE_SPARSE_SET_DELTA_TRACKER_H_

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <entt/entity/registry.hpp>
#include "core/sparse_set_introspector.h"
#include "net/packet.h"

namespace omg {

class SparseSetDeltaTracker {
 public:
  SparseSetDeltaTracker() = default;
  ~SparseSetDeltaTracker() = default;

  // Capture full baseline snapshot and initialize shadow state:
  net::SparseSetSnapshotPayload CaptureSnapshot(
      const entt::registry& registry, uint64_t sequence_id, double timestamp);

  // Compute delta between current registry state and shadow state:
  bool ComputeDelta(
      const entt::registry& registry,
      uint64_t sequence_id,
      uint64_t frame_number,
      double timestamp,
      net::SparseSetDeltaPayload& out_delta);

  // Reset shadow state:
  void Reset();

 private:
  struct ShadowDenseSlot {
    uint32_t entity_id{0};
    uint32_t version{0};
    std::string tag_name;
    std::string payload_preview;
  };

  struct ShadowPool {
    uint32_t type_id{0};
    StoragePoolSummary summary;
    std::vector<ShadowDenseSlot> dense_slots;
    std::unordered_map<uint32_t, SparseSlotInfo> sparse_slots;
  };

  uint64_t baseline_sequence_id_{1};
  std::unordered_map<uint32_t, net::EntitySummaryDto> shadow_alive_entities_;
  std::unordered_map<uint32_t, ShadowPool> shadow_pools_;
  bool is_initialized_{false};
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_SPARSE_SET_DELTA_TRACKER_H_
