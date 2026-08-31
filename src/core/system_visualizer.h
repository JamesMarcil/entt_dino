/**
 * @file      system_visualizer.h
 * @brief     Dear ImGui visualizer for EnTT system execution order and dependencies
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_SYSTEM_VISUALIZER_H_
#define ENTT_DINO_SRC_CORE_SYSTEM_VISUALIZER_H_

#include <cstddef>
#include <string>

#include "core/system_graph.h"

namespace omg {

class SystemVisualizer {
 public:
  SystemVisualizer() = default;
  ~SystemVisualizer() = default;

  void Render(const omg::SystemGraph& graph, bool is_connected = true, bool* is_open = nullptr);

 private:
  int selected_system_idx_{-1};
  char filter_buffer_[128]{""};
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_SYSTEM_VISUALIZER_H_
