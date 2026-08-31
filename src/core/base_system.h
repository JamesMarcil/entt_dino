/**
 * @file      base_system.h
 * @brief     Base system
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2025-09-15
 * @copyright Copyright © 2025 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_BASE_SYSTEM_H_
#define ENTT_DINO_SRC_CORE_BASE_SYSTEM_H_

#include <string_view>
#include <vector>

#include <entt/core/type_info.hpp>
#include <entt/entity/registry.hpp>
#include <entt/signal/dispatcher.hpp>

#include "core/fwd.h"

namespace omg {

struct SystemResourceAccess {
  std::vector<entt::type_info> reads;
  std::vector<entt::type_info> writes;
  bool is_sync_point{false};
};

class BaseSystem {
 public:
  BaseSystem() = default;
  virtual ~BaseSystem() = default;

  void Init(omg::Game* game, entt::registry* registry,
            entt::dispatcher* dispatcher);

  inline virtual void Update(const double dt) {}

  virtual std::string_view name() const { return "BaseSystem"; }
  virtual SystemResourceAccess GetResourceAccess() const {
    return SystemResourceAccess{};
  }

 protected:
  inline virtual void OnInit() {}

  template <typename... Components>
  static void DeclareReads(SystemResourceAccess& access) {
    (access.reads.push_back(entt::type_id<Components>()), ...);
  }

  template <typename... Components>
  static void DeclareWrites(SystemResourceAccess& access) {
    (access.writes.push_back(entt::type_id<Components>()), ...);
  }

  omg::Game* game_;
  entt::registry* registry_;
  entt::dispatcher* dispatcher_;
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_BASE_SYSTEM_H_
