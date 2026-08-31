/**
 * @file      component_inspector.h
 * @brief     Type-safe read-only component inspector for Dear ImGui
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_COMPONENT_INSPECTOR_H_
#define ENTT_DINO_SRC_CORE_COMPONENT_INSPECTOR_H_

#include <entt/core/type_info.hpp>
#include <entt/entity/registry.hpp>

namespace omg {

class ComponentInspector {
 public:
  static void RenderComponent(const entt::registry& registry,
                              entt::entity entity,
                              entt::id_type type_id);
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_COMPONENT_INSPECTOR_H_
