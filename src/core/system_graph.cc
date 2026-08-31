/**
 * @file      system_graph.cc
 * @brief     System dependency graph implementation using EnTT flow
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/system_graph.h"

#include <algorithm>
#include <queue>
#include <vector>

namespace {

std::vector<entt::type_info> FindCausativeComponents(
    const omg::SystemResourceAccess& from,
    const omg::SystemResourceAccess& to) {
  std::vector<entt::type_info> result;

  auto add_if_not_present = [&result](const entt::type_info& info) {
    if (std::find(result.begin(), result.end(), info) == result.end()) {
      result.push_back(info);
    }
  };

  // RAW: from writes, to reads
  for (const auto& w : from.writes) {
    for (const auto& r : to.reads) {
      if (w.hash() == r.hash()) {
        add_if_not_present(w);
      }
    }
  }

  // WAW: from writes, to writes
  for (const auto& w1 : from.writes) {
    for (const auto& w2 : to.writes) {
      if (w1.hash() == w2.hash()) {
        add_if_not_present(w1);
      }
    }
  }

  // WAR: from reads, to writes
  for (const auto& r : from.reads) {
    for (const auto& w : to.writes) {
      if (r.hash() == w.hash()) {
        add_if_not_present(r);
      }
    }
  }

  return result;
}

}  // namespace

void omg::SystemGraph::BuildGraph(
    const std::vector<std::unique_ptr<omg::BaseSystem>>& systems) {
  nodes_.clear();
  execution_order_.clear();
  is_valid_dag_ = true;

  if (systems.empty()) {
    return;
  }

  nodes_.reserve(systems.size());
  for (size_t i = 0; i < systems.size(); ++i) {
    SystemNodeInfo node;
    node.original_index = i;
    node.name = systems[i]->name();
    node.access = systems[i]->GetResourceAccess();
    nodes_.push_back(std::move(node));
  }

  entt::flow flow_builder{};

  for (size_t i = 0; i < nodes_.size(); ++i) {
    flow_builder.bind(static_cast<entt::id_type>(i));
    if (nodes_[i].access.is_sync_point) {
      flow_builder.sync();
    }
    for (const auto& r : nodes_[i].access.reads) {
      flow_builder.ro(r.hash());
    }
    for (const auto& w : nodes_[i].access.writes) {
      flow_builder.rw(w.hash());
    }
  }

  entt::adjacency_matrix<entt::directed_tag> graph = flow_builder.graph();
  const size_t vertex_count = graph.size();

  // Populate dependency information
  for (size_t v = 0; v < vertex_count; ++v) {
    const size_t sys_idx = static_cast<size_t>(flow_builder[v]);

    // In-edges (u -> v): systems that must execute before v
    for (auto [u, to_v] : graph.in_edges(v)) {
      const size_t prereq_sys_idx = static_cast<size_t>(flow_builder[u]);
      SystemDependencyInfo dep;
      dep.system_index = prereq_sys_idx;
      dep.system_name = nodes_[prereq_sys_idx].name;
      dep.causative_components = FindCausativeComponents(
          nodes_[prereq_sys_idx].access, nodes_[sys_idx].access);
      nodes_[sys_idx].prerequisites.push_back(std::move(dep));
    }

    // Out-edges (v -> w): systems that must execute after v
    for (auto [from_v, w] : graph.out_edges(v)) {
      const size_t dep_sys_idx = static_cast<size_t>(flow_builder[w]);
      SystemDependencyInfo dep;
      dep.system_index = dep_sys_idx;
      dep.system_name = nodes_[dep_sys_idx].name;
      dep.causative_components = FindCausativeComponents(
          nodes_[sys_idx].access, nodes_[dep_sys_idx].access);
      nodes_[sys_idx].dependents.push_back(std::move(dep));
    }
  }

  // Topological sort using Kahn's algorithm on graph
  std::vector<size_t> in_degree(vertex_count, 0);
  for (size_t v = 0; v < vertex_count; ++v) {
    size_t deg = 0;
    for (auto _ : graph.in_edges(v)) {
      (void)_;
      ++deg;
    }
    in_degree[v] = deg;
  }

  std::queue<size_t> q;
  for (size_t v = 0; v < vertex_count; ++v) {
    if (in_degree[v] == 0) {
      q.push(v);
    }
  }

  while (!q.empty()) {
    size_t curr = q.front();
    q.pop();

    execution_order_.push_back(static_cast<size_t>(flow_builder[curr]));

    for (auto [_, next] : graph.out_edges(curr)) {
      (void)_;
      if (--in_degree[next] == 0) {
        q.push(next);
      }
    }
  }

  if (execution_order_.size() != vertex_count) {
    is_valid_dag_ = false;
    // Append any unvisited vertices to ensure every system is in the execution list
    for (size_t v = 0; v < vertex_count; ++v) {
      size_t sys_idx = static_cast<size_t>(flow_builder[v]);
      if (std::find(execution_order_.begin(), execution_order_.end(),
                    sys_idx) == execution_order_.end()) {
        execution_order_.push_back(sys_idx);
      }
    }
  }
}

const omg::SystemNodeInfo* omg::SystemGraph::GetNode(
    size_t system_index) const {
  if (system_index < nodes_.size()) {
    return &nodes_[system_index];
  }
  return nullptr;
}
