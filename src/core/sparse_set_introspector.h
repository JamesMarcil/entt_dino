/**
 * @file      sparse_set_introspector.h
 * @brief     Introspector for EnTT sparse set data structures and storage pools
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_CORE_SPARSE_SET_INTROSPECTOR_H_
#define ENTT_DINO_SRC_CORE_SPARSE_SET_INTROSPECTOR_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <entt/core/type_info.hpp>
#include <entt/entity/registry.hpp>
#include <entt/entity/sparse_set.hpp>

namespace omg {

enum class StorageCategory {
  EntityStorage,
  DataComponent,
  TagComponent
};

struct StoragePoolSummary {
  entt::id_type type_id{0};
  std::string type_name;
  StorageCategory category{StorageCategory::DataComponent};
  size_t size{0};
  size_t capacity{0};
  size_t extent{0};
  size_t page_size{0};
  size_t allocated_pages{0};
  entt::deletion_policy policy{entt::deletion_policy::swap_and_pop};
  bool is_contiguous{true};
  size_t estimated_memory_bytes{0};
};

struct DenseSlotInfo {
  size_t dense_index{0};
  entt::entity entity{entt::null};
  uint32_t entity_id{0};
  uint32_t version{0};
  std::string tag_name;
  std::string payload_preview;
  bool is_linked{false};
};

struct SparseSlotInfo {
  uint32_t entity_id{0};
  bool is_alive_in_registry{false};
  bool is_assigned{false};
  size_t mapped_dense_index{0};
  uint32_t stored_version{0};
  bool version_matches{false};
};

struct IndirectionTrace {
  entt::entity target_entity{entt::null};
  uint32_t entity_id{0};
  uint32_t entity_version{0};
  size_t page_index{0};
  size_t offset_in_page{0};
  bool has_page{false};
  bool is_contained{false};
  size_t dense_index{0};
  uint32_t sparse_version{0};
  bool version_valid{false};
  entt::entity dense_entity{entt::null};
  std::string payload_preview;
};

class SparseSetIntrospector {
 public:
  static constexpr entt::id_type kEntityPoolTypeId = 0;

  static std::vector<StoragePoolSummary> InspectPools(const entt::registry& registry);

  static std::vector<DenseSlotInfo> InspectDenseArray(
      const entt::registry& registry, entt::id_type type_id);

  static std::vector<SparseSlotInfo> InspectSparsePage(
      const entt::registry& registry,
      entt::id_type type_id,
      size_t chunk_index,
      size_t chunk_size = 64);

  static IndirectionTrace TraceLookup(
      const entt::registry& registry, entt::id_type type_id, entt::entity entity);

  static size_t GetTotalAllocatedPages(const entt::registry& registry);

  static std::string FormatPayloadPreview(
      const entt::registry& registry, entt::entity entity, entt::id_type type_id);
};

}  // namespace omg

#endif  // ENTT_DINO_SRC_CORE_SPARSE_SET_INTROSPECTOR_H_
