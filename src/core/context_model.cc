/**
 * @file      context_model.cc
 * @brief     Replicated in-memory model of EnTT context variables implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/context_model.h"

#include <algorithm>

namespace omg {

namespace {
constexpr size_t kMaxHistoryEntries = 50;
}

void ContextModel::ApplySnapshot(const net::ContextSnapshotPayload& snapshot) {
  std::lock_guard<std::mutex> lock(mutex_);
  variables_.clear();
  variable_order_.clear();

  last_sequence_id_ = snapshot.sequence_id;
  last_timestamp_ = snapshot.timestamp;
  last_frame_number_ = snapshot.frame_number;
  scene_name_ = snapshot.scene_name;
  has_data_ = true;

  for (const auto& var_dto : snapshot.variables) {
    variables_[var_dto.type_id] = var_dto;
    variable_order_.push_back(var_dto.type_id);

    auto& hist = history_[var_dto.type_id];
    hist.push_back({snapshot.frame_number, var_dto.value_string});
    if (hist.size() > kMaxHistoryEntries) {
      hist.erase(hist.begin());
    }
  }
}

bool ContextModel::ApplyDelta(const net::ContextDeltaPayload& delta) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!has_data_) {
    return false;
  }

  last_sequence_id_ = delta.sequence_id;
  last_timestamp_ = delta.timestamp;
  last_frame_number_ = delta.frame_number;

  // Mark erased types:
  for (uint32_t erased_id : delta.erased_type_ids) {
    auto it = variables_.find(erased_id);
    if (it != variables_.end()) {
      it->second.is_present = false;
      it->second.last_modified_frame = delta.frame_number;
      it->second.value_string = "(erased / not in ctx)";

      auto& hist = history_[erased_id];
      hist.push_back({delta.frame_number, "(erased)"});
      if (hist.size() > kMaxHistoryEntries) {
        hist.erase(hist.begin());
      }
    }
  }

  // Update modified variables:
  for (const auto& var_dto : delta.updated_variables) {
    auto it = variables_.find(var_dto.type_id);
    if (it != variables_.end()) {
      it->second = var_dto;
    } else {
      variables_[var_dto.type_id] = var_dto;
      variable_order_.push_back(var_dto.type_id);
    }

    auto& hist = history_[var_dto.type_id];
    hist.push_back({delta.frame_number, var_dto.value_string});
    if (hist.size() > kMaxHistoryEntries) {
      hist.erase(hist.begin());
    }
  }

  return true;
}

void ContextModel::Clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  variables_.clear();
  variable_order_.clear();
  history_.clear();
  last_sequence_id_ = 0;
  last_timestamp_ = 0.0;
  last_frame_number_ = 0;
  has_data_ = false;
}

std::vector<std::string> ContextModel::GetCategories() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> categories;
  for (uint32_t type_id : variable_order_) {
    auto it = variables_.find(type_id);
    if (it != variables_.end()) {
      const std::string& cat = it->second.category;
      if (std::find(categories.begin(), categories.end(), cat) == categories.end()) {
        categories.push_back(cat);
      }
    }
  }
  return categories;
}

std::vector<net::ContextVariableDto> ContextModel::GetVariablesByCategory(const std::string& category) const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<net::ContextVariableDto> result;
  for (uint32_t type_id : variable_order_) {
    auto it = variables_.find(type_id);
    if (it != variables_.end() && it->second.category == category) {
      result.push_back(it->second);
    }
  }
  return result;
}

std::vector<net::ContextVariableDto> ContextModel::GetAllVariables() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<net::ContextVariableDto> result;
  for (uint32_t type_id : variable_order_) {
    auto it = variables_.find(type_id);
    if (it != variables_.end()) {
      result.push_back(it->second);
    }
  }
  return result;
}

bool ContextModel::GetVariable(uint32_t type_id, net::ContextVariableDto& out_var) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = variables_.find(type_id);
  if (it != variables_.end()) {
    out_var = it->second;
    return true;
  }
  return false;
}

std::vector<std::pair<uint64_t, std::string>> ContextModel::GetHistory(uint32_t type_id) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = history_.find(type_id);
  if (it != history_.end()) {
    return it->second;
  }
  return {};
}

size_t ContextModel::total_variables() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return variables_.size();
}

size_t ContextModel::active_variables_count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  size_t count = 0;
  for (const auto& kv : variables_) {
    if (kv.second.is_present) {
      count++;
    }
  }
  return count;
}

}  // namespace omg
