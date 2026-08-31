/**
 * @file      system_graph.h
 * @brief     System dependency graph and topological scheduler using EnTT flow
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_SYSTEM_GRAPH_H_
#define ENTT_DINO_SRC_CORE_SYSTEM_GRAPH_H_

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <entt/core/type_info.hpp>
#include <entt/graph/adjacency_matrix.hpp>
#include <entt/graph/flow.hpp>

#include "core/base_system.h"
#include "net/packet.h"

namespace omg {

struct SystemDependencyInfo {
  size_t system_index{0};
  std::string system_name;
  std::vector<std::string> causative_components;
};

struct SystemResourceAccessInfo {
  std::vector<std::string> reads;
  std::vector<std::string> writes;
  bool is_sync_point{false};
};

struct SystemNodeInfo {
  size_t original_index{0};
  std::string name;
  SystemResourceAccessInfo access;
  std::vector<SystemDependencyInfo> prerequisites;  // In-edges (Runs after)
  std::vector<SystemDependencyInfo> dependents;     // Out-edges (Runs before)
};

class SystemGraph {
 public:
  SystemGraph() = default;
  ~SystemGraph() = default;

  void BuildGraph(
      const std::vector<std::unique_ptr<omg::BaseSystem>>& systems);

  [[nodiscard]] omg::net::SystemGraphSnapshotPayload ToSnapshot(
      const std::string& scene_name = "Dinosaur") const;
  void FromSnapshot(const omg::net::SystemGraphSnapshotPayload& snapshot);

  [[nodiscard]] bool is_valid_dag() const { return is_valid_dag_; }
  [[nodiscard]] size_t system_count() const { return nodes_.size(); }
  [[nodiscard]] const std::vector<size_t>& execution_order() const {
    return execution_order_;
  }
  [[nodiscard]] const std::vector<SystemNodeInfo>& nodes() const {
    return nodes_;
  }
  [[nodiscard]] const SystemNodeInfo* GetNode(size_t system_index) const;

 private:
  bool is_valid_dag_{true};
  std::vector<SystemNodeInfo> nodes_;
  std::vector<size_t> execution_order_;
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_SYSTEM_GRAPH_H_
