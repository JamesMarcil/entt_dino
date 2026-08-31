/**
 * @file      entity_visualizer.h
 * @brief     Dear ImGui visualizer for EnTT entities and attached components
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_ENTITY_VISUALIZER_H_
#define ENTT_DINO_SRC_CORE_ENTITY_VISUALIZER_H_

#include <entt/entity/registry.hpp>

namespace omg {

class EntityVisualizer {
 public:
  EntityVisualizer() = default;
  ~EntityVisualizer() = default;

  void Render(const entt::registry& registry, bool* is_open = nullptr);

 private:
  char filter_buffer_[128]{""};
  int expand_collapse_state_{0};  // 0: none, 1: expand all, -1: collapse all
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_ENTITY_VISUALIZER_H_
