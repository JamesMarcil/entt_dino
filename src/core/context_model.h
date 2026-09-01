/**
 * @file      context_model.h
 * @brief     Replicated in-memory model of EnTT context variables reconstructed from network telemetry
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_CONTEXT_MODEL_H_
#define ENTT_DINO_SRC_CORE_CONTEXT_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "net/packet.h"

namespace omg {

class ContextModel {
 public:
  ContextModel() = default;
  ~ContextModel() = default;

  ContextModel(const ContextModel&) = delete;
  ContextModel& operator=(const ContextModel&) = delete;

  // Apply a full baseline snapshot:
  void ApplySnapshot(const net::ContextSnapshotPayload& snapshot);

  // Apply an incremental delta update:
  bool ApplyDelta(const net::ContextDeltaPayload& delta);

  // Clear all stored data:
  void Clear();

  // Queries for UI rendering:
  std::vector<std::string> GetCategories() const;
  std::vector<net::ContextVariableDto> GetVariablesByCategory(const std::string& category) const;
  std::vector<net::ContextVariableDto> GetAllVariables() const;
  bool GetVariable(uint32_t type_id, net::ContextVariableDto& out_var) const;
  std::vector<std::pair<uint64_t, std::string>> GetHistory(uint32_t type_id) const;

  size_t total_variables() const;
  size_t active_variables_count() const;

  uint64_t last_sequence_id() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_sequence_id_;
  }

  double last_timestamp() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_timestamp_;
  }

  uint64_t last_frame_number() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_frame_number_;
  }

  std::string scene_name() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return scene_name_;
  }

  bool has_data() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return has_data_;
  }

 private:
  mutable std::mutex mutex_;
  std::unordered_map<uint32_t, net::ContextVariableDto> variables_;
  std::vector<uint32_t> variable_order_;
  std::unordered_map<uint32_t, std::vector<std::pair<uint64_t, std::string>>> history_;
  uint64_t last_sequence_id_{0};
  double last_timestamp_{0.0};
  uint64_t last_frame_number_{0};
  std::string scene_name_{"Dinosaur"};
  bool has_data_{false};
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_CONTEXT_MODEL_H_
