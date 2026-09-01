/**
 * @file      context_delta_tracker.h
 * @brief     Differential tracker for EnTT context variables to produce delta telemetry
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_CONTEXT_DELTA_TRACKER_H_
#define ENTT_DINO_SRC_CORE_CONTEXT_DELTA_TRACKER_H_

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <entt/entity/registry.hpp>
#include "core/context_introspector.h"
#include "net/packet.h"

namespace omg {

class ContextDeltaTracker {
 public:
  ContextDeltaTracker() = default;
  ~ContextDeltaTracker() = default;

  // Capture full baseline snapshot and initialize shadow state:
  net::ContextSnapshotPayload CaptureSnapshot(
      const entt::registry& registry,
      uint64_t sequence_id,
      double timestamp,
      uint64_t frame_number = 0,
      const std::string& scene_name = "Dinosaur");

  // Compute delta between current registry context state and shadow state:
  bool ComputeDelta(
      const entt::registry& registry,
      uint64_t sequence_id,
      uint64_t frame_number,
      double timestamp,
      net::ContextDeltaPayload& out_delta);

  // Reset shadow state:
  void Reset();

 private:
  struct ShadowVariable {
    uint32_t type_id{0};
    bool is_present{false};
    std::string value_string;
  };

  uint64_t baseline_sequence_id_{1};
  std::unordered_map<uint32_t, ShadowVariable> shadow_variables_;
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_CONTEXT_DELTA_TRACKER_H_
