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
#include <string>
#include <vector>

namespace {

std::vector<std::string> FindCausativeComponents(
    const omg::SystemResourceAccess& from,
    const omg::SystemResourceAccess& to) {
  std::vector<std::string> result;

  auto add_if_not_present = [&result](const entt::type_info& info) {
    std::string name = std::string(info.name());
    if (std::find(result.begin(), result.end(), name) == result.end()) {
      result.push_back(std::move(name));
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

  std::vector<omg::SystemResourceAccess> raw_accesses;
  raw_accesses.reserve(systems.size());

  nodes_.reserve(systems.size());
  for (size_t i = 0; i < systems.size(); ++i) {
    SystemNodeInfo node;
    node.original_index = i;
    node.name = std::string(systems[i]->name());

    omg::SystemResourceAccess access = systems[i]->GetResourceAccess();
    node.access.is_sync_point = access.is_sync_point;
    for (const auto& r : access.reads) {
      node.access.reads.emplace_back(r.name());
    }
    for (const auto& w : access.writes) {
      node.access.writes.emplace_back(w.name());
    }

    raw_accesses.push_back(std::move(access));
    nodes_.push_back(std::move(node));
  }

  entt::flow flow_builder{};

  for (size_t i = 0; i < raw_accesses.size(); ++i) {
    flow_builder.bind(static_cast<entt::id_type>(i));
    if (raw_accesses[i].is_sync_point) {
      flow_builder.sync();
    }
    for (const auto& r : raw_accesses[i].reads) {
      flow_builder.ro(r.hash());
    }
    for (const auto& w : raw_accesses[i].writes) {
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
          raw_accesses[prereq_sys_idx], raw_accesses[sys_idx]);
      nodes_[sys_idx].prerequisites.push_back(std::move(dep));
    }

    // Out-edges (v -> w): systems that must execute after v
    for (auto [from_v, w] : graph.out_edges(v)) {
      const size_t dep_sys_idx = static_cast<size_t>(flow_builder[w]);
      SystemDependencyInfo dep;
      dep.system_index = dep_sys_idx;
      dep.system_name = nodes_[dep_sys_idx].name;
      dep.causative_components = FindCausativeComponents(
          raw_accesses[sys_idx], raw_accesses[dep_sys_idx]);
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

omg::net::SystemGraphSnapshotPayload omg::SystemGraph::ToSnapshot(
    const std::string& scene_name) const {
  omg::net::SystemGraphSnapshotPayload snapshot;
  snapshot.scene_name = scene_name;
  snapshot.is_valid_dag = is_valid_dag_;
  snapshot.execution_order = execution_order_;

  snapshot.nodes.reserve(nodes_.size());
  for (const auto& node : nodes_) {
    omg::net::SystemNodeDto dto;
    dto.original_index = node.original_index;
    dto.name = node.name;
    dto.is_sync_point = node.access.is_sync_point;
    dto.reads = node.access.reads;
    dto.writes = node.access.writes;

    dto.prerequisites.reserve(node.prerequisites.size());
    for (const auto& p : node.prerequisites) {
      omg::net::SystemDependencyDto dep_dto;
      dep_dto.system_index = p.system_index;
      dep_dto.system_name = p.system_name;
      dep_dto.causative_components = p.causative_components;
      dto.prerequisites.push_back(std::move(dep_dto));
    }

    dto.dependents.reserve(node.dependents.size());
    for (const auto& d : node.dependents) {
      omg::net::SystemDependencyDto dep_dto;
      dep_dto.system_index = d.system_index;
      dep_dto.system_name = d.system_name;
      dep_dto.causative_components = d.causative_components;
      dto.dependents.push_back(std::move(dep_dto));
    }

    snapshot.nodes.push_back(std::move(dto));
  }

  return snapshot;
}

void omg::SystemGraph::FromSnapshot(
    const omg::net::SystemGraphSnapshotPayload& snapshot) {
  nodes_.clear();
  execution_order_ = snapshot.execution_order;
  is_valid_dag_ = snapshot.is_valid_dag;

  nodes_.reserve(snapshot.nodes.size());
  for (const auto& dto : snapshot.nodes) {
    SystemNodeInfo node;
    node.original_index = dto.original_index;
    node.name = dto.name;
    node.access.is_sync_point = dto.is_sync_point;
    node.access.reads = dto.reads;
    node.access.writes = dto.writes;

    node.prerequisites.reserve(dto.prerequisites.size());
    for (const auto& p : dto.prerequisites) {
      SystemDependencyInfo dep;
      dep.system_index = p.system_index;
      dep.system_name = p.system_name;
      dep.causative_components = p.causative_components;
      node.prerequisites.push_back(std::move(dep));
    }

    node.dependents.reserve(dto.dependents.size());
    for (const auto& d : dto.dependents) {
      SystemDependencyInfo dep;
      dep.system_index = d.system_index;
      dep.system_name = d.system_name;
      dep.causative_components = d.causative_components;
      node.dependents.push_back(std::move(dep));
    }

    nodes_.push_back(std::move(node));
  }
}

const omg::SystemNodeInfo* omg::SystemGraph::GetNode(
    size_t system_index) const {
  if (system_index < nodes_.size()) {
    return &nodes_[system_index];
  }
  return nullptr;
}
