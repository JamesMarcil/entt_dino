/**
 * @file      context_visualizer.h
 * @brief     Dear ImGui visualizer for EnTT context variables and values
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_CONTEXT_VISUALIZER_H_
#define ENTT_DINO_SRC_CORE_CONTEXT_VISUALIZER_H_

#include <cstdint>
#include <string>

#include "core/context_model.h"

namespace omg {

class ContextVisualizer {
 public:
  ContextVisualizer() = default;
  ~ContextVisualizer() = default;

  void Render(const ContextModel& model, bool is_connected = true, bool* is_open = nullptr);

 private:
  char filter_buffer_[128]{""};
  int selected_category_idx_{0};  // 0 = All
  uint32_t selected_type_id_{0};
  bool show_active_only_{false};
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_CONTEXT_VISUALIZER_H_
