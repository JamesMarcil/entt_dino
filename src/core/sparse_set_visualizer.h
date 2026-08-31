/**
 * @file      sparse_set_visualizer.h
 * @brief     Dear ImGui visualizer for EnTT sparse set data structures and storage pools
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_SPARSE_SET_VISUALIZER_H_
#define ENTT_DINO_SRC_CORE_SPARSE_SET_VISUALIZER_H_

#include <cstddef>
#include <cstdint>
#include <string>

#include <entt/core/type_info.hpp>
#include <entt/entity/registry.hpp>

#include "core/sparse_set_model.h"

namespace omg {

class SparseSetVisualizer {
 public:
  SparseSetVisualizer() = default;
  ~SparseSetVisualizer() = default;

  void Render(const SparseSetModel& model, bool is_connected = true, bool* is_open = nullptr);
  void Render(const entt::registry& registry, bool* is_open = nullptr);

 private:
  entt::id_type selected_pool_type_id_{0};  // 0 = Entity pool
  int selected_dense_idx_{-1};
  int selected_sparse_entity_id_{-1};
  int sparse_chunk_index_{0};
  uint32_t tracer_entity_id_{0};
  char pool_filter_buffer_[128]{""};
  int show_tag_components_filter_{0};  // 0 = All, 1 = Data Only, 2 = Tags Only
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_SPARSE_SET_VISUALIZER_H_
