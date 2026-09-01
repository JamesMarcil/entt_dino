/**
 * @file      context_delta_tracker.cc
 * @brief     Differential tracker for EnTT context variables implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/context_delta_tracker.h"

namespace omg {

net::ContextSnapshotPayload ContextDeltaTracker::CaptureSnapshot(
    const entt::registry& registry,
    uint64_t sequence_id,
    double timestamp,
    uint64_t frame_number,
    const std::string& scene_name) {
  baseline_sequence_id_ = sequence_id;
  shadow_variables_.clear();

  net::ContextSnapshotPayload snapshot;
  snapshot.sequence_id = sequence_id;
  snapshot.timestamp = timestamp;
  snapshot.frame_number = frame_number;
  snapshot.scene_name = scene_name;
  snapshot.variables = ContextIntrospector::ExtractAll(registry, frame_number);

  for (const auto& var_dto : snapshot.variables) {
    shadow_variables_[var_dto.type_id] = ShadowVariable{
        var_dto.type_id,
        var_dto.is_present,
        var_dto.value_string};
  }

  return snapshot;
}

bool ContextDeltaTracker::ComputeDelta(
    const entt::registry& registry,
    uint64_t sequence_id,
    uint64_t frame_number,
    double timestamp,
    net::ContextDeltaPayload& out_delta) {
  std::vector<net::ContextVariableDto> current_vars =
      ContextIntrospector::ExtractAll(registry, frame_number);

  std::vector<net::ContextVariableDto> updated_vars;
  std::vector<uint32_t> erased_ids;

  for (const auto& var : current_vars) {
    auto it = shadow_variables_.find(var.type_id);
    if (it == shadow_variables_.end()) {
      // Newly encountered variable
      if (var.is_present) {
        updated_vars.push_back(var);
        shadow_variables_[var.type_id] = ShadowVariable{var.type_id, var.is_present, var.value_string};
      }
    } else {
      // Compare presence and string value
      if (it->second.is_present != var.is_present || it->second.value_string != var.value_string) {
        if (!var.is_present && it->second.is_present) {
          erased_ids.push_back(var.type_id);
        } else {
          updated_vars.push_back(var);
        }
        it->second.is_present = var.is_present;
        it->second.value_string = var.value_string;
      }
    }
  }

  if (updated_vars.empty() && erased_ids.empty()) {
    return false;
  }

  out_delta.sequence_id = sequence_id;
  out_delta.base_sequence_id = baseline_sequence_id_;
  out_delta.timestamp = timestamp;
  out_delta.frame_number = frame_number;
  out_delta.updated_variables = std::move(updated_vars);
  out_delta.erased_type_ids = std::move(erased_ids);

  return true;
}

void ContextDeltaTracker::Reset() {
  baseline_sequence_id_ = 1;
  shadow_variables_.clear();
}

}  // namespace omg
