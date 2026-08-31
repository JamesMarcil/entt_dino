/**
 * @file      sparse_set_visualizer.cc
 * @brief     Implementation of Dear ImGui visualizer for EnTT sparse set data structures
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/sparse_set_visualizer.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "core/component_inspector.h"
#include "core/entity_introspector.h"
#include "core/sparse_set_introspector.h"

namespace {

constexpr size_t kSparseChunkSize = 64;

bool StringContainsCaseInsensitive(std::string_view str, std::string_view query) {
  if (query.empty()) return true;
  auto it = std::search(
      str.begin(), str.end(),
      query.begin(), query.end(),
      [](char ch1, char ch2) { return std::tolower(ch1) == std::tolower(ch2); });
  return (it != str.end());
}

ImVec4 GetTagColor(std::string_view tag) {
  if (tag == "Dino") {
    return ImVec4(0.3f, 0.9f, 0.4f, 1.0f);  // Green
  }
  if (tag == "Enemy") {
    return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);  // Red
  }
  if (tag == "Floor") {
    return ImVec4(0.9f, 0.7f, 0.3f, 1.0f);  // Orange / Yellow
  }
  if (tag == "Cloud") {
    return ImVec4(0.4f, 0.8f, 1.0f, 1.0f);  // Sky Blue
  }
  if (tag == "Moon" || tag == "Star") {
    return ImVec4(1.0f, 0.9f, 0.5f, 1.0f);  // Gold
  }
  return ImVec4(0.7f, 0.7f, 0.7f, 1.0f);    // Gray
}

const char* GetPolicyString(entt::deletion_policy policy) {
  switch (policy) {
    case entt::deletion_policy::swap_and_pop:
      return "swap_and_pop";
    case entt::deletion_policy::in_place:
      return "in_place";
    case entt::deletion_policy::swap_only:
      return "swap_only";
    default:
      return "unknown";
  }
}

}  // namespace

void omg::SparseSetVisualizer::Render(const SparseSetModel& model, bool is_connected, bool* is_open) {
  if (is_open && !*is_open) {
    return;
  }

  ImGui::SetNextWindowSize(ImVec2(880, 620), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Sparse Set Visualizer", is_open)) {
    ImGui::End();
    return;
  }

  // 1. Connection Status Banner
  if (is_connected && model.has_data()) {
    ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "[ Live Connected - Delta Streaming 60 Hz (Seq #%llu) ]",
                       static_cast<unsigned long long>(model.last_sequence_id()));
  } else if (!is_connected && model.has_data()) {
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "[ Disconnected - Showing Cached State from Seq #%llu ]",
                       static_cast<unsigned long long>(model.last_sequence_id()));
  } else {
    ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "[ Disconnected - Waiting for entt_dino connection ]");
  }

  const auto pools = model.GetPoolSummaries();
  const size_t alive_count = model.GetTotalAliveCount();
  const size_t total_pages = model.GetTotalAllocatedPages();

  // 2. Top Metrics Summary Bar
  ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Storage Pools: %zu", pools.size());
  ImGui::SameLine();
  ImGui::Text("| Alive Entities: %zu", alive_count);
  ImGui::SameLine();
  ImGui::Text("| Page Size: 4096 (16 KB/page)");
  ImGui::SameLine();
  ImGui::Text("| Total Allocated Pages: %zu", total_pages);

  ImGui::Separator();

  // 3. Filter Bar
  ImGui::InputTextWithHint("##PoolSearchFilter", "Filter storage pools by name...",
                          pool_filter_buffer_, sizeof(pool_filter_buffer_));
  ImGui::SameLine();
  if (ImGui::Button("Clear")) {
    pool_filter_buffer_[0] = '\0';
  }
  ImGui::SameLine();
  const char* filter_items[] = {"All Pools", "Data Only", "Tags Only"};
  ImGui::SetNextItemWidth(120.0f);
  ImGui::Combo("##CategoryFilter", &show_tag_components_filter_, filter_items, IM_ARRAYSIZE(filter_items));

  std::string_view pool_query{pool_filter_buffer_};

  // 4. Storage Pool Overview Table
  if (ImGui::CollapsingHeader("Storage Pool Overview", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (ImGui::BeginTable("StoragePoolsTable", 9,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                          ImVec2(0, 140.0f))) {
      ImGui::TableSetupColumn("Type / Component Name", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthFixed, 80.0f);
      ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 45.0f);
      ImGui::TableSetupColumn("Capacity", ImGuiTableColumnFlags_WidthFixed, 60.0f);
      ImGui::TableSetupColumn("Extent", ImGuiTableColumnFlags_WidthFixed, 55.0f);
      ImGui::TableSetupColumn("Pages", ImGuiTableColumnFlags_WidthFixed, 50.0f);
      ImGui::TableSetupColumn("Policy", ImGuiTableColumnFlags_WidthFixed, 90.0f);
      ImGui::TableSetupColumn("Est. Memory", ImGuiTableColumnFlags_WidthFixed, 85.0f);
      ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 65.0f);
      ImGui::TableHeadersRow();

      for (const auto& pool : pools) {
        if (!pool_query.empty() && !StringContainsCaseInsensitive(pool.type_name, pool_query)) {
          continue;
        }

        if (show_tag_components_filter_ == 1 && pool.category == StorageCategory::TagComponent) {
          continue;
        }
        if (show_tag_components_filter_ == 2 && pool.category == StorageCategory::DataComponent) {
          continue;
        }

        ImGui::TableNextRow();

        bool is_selected = (selected_pool_type_id_ == pool.type_id);
        if (is_selected) {
          ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.2f, 0.4f, 0.6f, 0.4f)));
        }

        // Col 0: Name
        ImGui::TableNextColumn();
        if (is_selected) {
          ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.4f, 1.0f), "> %s", pool.type_name.c_str());
        } else {
          ImGui::Text("%s", pool.type_name.c_str());
        }

        // Col 1: Category
        ImGui::TableNextColumn();
        if (pool.category == StorageCategory::EntityStorage) {
          ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Entity");
        } else if (pool.category == StorageCategory::TagComponent) {
          ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Tag");
        } else {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "Data");
        }

        // Col 2: Size
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.size);

        // Col 3: Capacity
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.capacity);

        // Col 4: Extent
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.extent);

        // Col 5: Pages
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.allocated_pages);

        // Col 6: Policy
        ImGui::TableNextColumn();
        ImGui::Text("%s", GetPolicyString(pool.policy));

        // Col 7: Memory
        ImGui::TableNextColumn();
        float kb = static_cast<float>(pool.estimated_memory_bytes) / 1024.0f;
        ImGui::Text("%.2f KB", kb);

        // Col 8: Action button
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(pool.type_id));
        if (is_selected) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[ACTIVE]");
        } else {
          if (ImGui::SmallButton("Inspect")) {
            selected_pool_type_id_ = pool.type_id;
            selected_dense_idx_ = -1;
            selected_sparse_entity_id_ = -1;
          }
        }
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
  }

  ImGui::Separator();

  // Find selected pool details
  StoragePoolSummary active_pool;
  for (const auto& p : pools) {
    if (p.type_id == selected_pool_type_id_) {
      active_pool = p;
      break;
    }
  }

  // 5. Dual-Array Visualizer Section (Dense Packed Array vs Sparse Paged Array)
  std::string pool_header = "Selected Pool: " + active_pool.type_name +
                            " — " + std::to_string(active_pool.size) + " Active Elements (Cap: " +
                            std::to_string(active_pool.capacity) + ", Extent: " +
                            std::to_string(active_pool.extent) + ")";

  if (ImGui::CollapsingHeader(pool_header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
    float half_width = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;

    // Left Column: Dense Packed Array
    ImGui::BeginChild("DensePackedArrayChild", ImVec2(half_width, 220.0f), true);
    ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "DENSE PACKED ARRAY (packed[i])");
    ImGui::SameLine();
    ImGui::TextDisabled("(Contiguous Buffer)");

    const auto dense_slots = model.GetDenseSlots(selected_pool_type_id_);

    if (ImGui::BeginTable("DenseArrayTable", 5,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_ScrollY, ImVec2(0, 180.0f))) {
      ImGui::TableSetupColumn("Idx", ImGuiTableColumnFlags_WidthFixed, 35.0f);
      ImGui::TableSetupColumn("Entity", ImGuiTableColumnFlags_WidthFixed, 90.0f);
      ImGui::TableSetupColumn("Tag", ImGuiTableColumnFlags_WidthFixed, 55.0f);
      ImGui::TableSetupColumn("Payload Preview", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Sparse Link", ImGuiTableColumnFlags_WidthFixed, 75.0f);
      ImGui::TableHeadersRow();

      for (const auto& slot : dense_slots) {
        ImGui::TableNextRow();

        bool is_row_highlighted = (selected_dense_idx_ == static_cast<int>(slot.dense_index)) ||
                                  (selected_sparse_entity_id_ == static_cast<int>(slot.entity_id));
        if (is_row_highlighted) {
          ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.8f, 0.7f, 0.2f, 0.45f)));
        }

        // Col 0: Dense Index
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(slot.dense_index));
        char idx_label[16];
        std::snprintf(idx_label, sizeof(idx_label), "[%zu]", slot.dense_index);
        if (ImGui::Selectable(idx_label, is_row_highlighted, ImGuiSelectableFlags_SpanAllColumns)) {
          selected_dense_idx_ = static_cast<int>(slot.dense_index);
          selected_sparse_entity_id_ = static_cast<int>(slot.entity_id);
          tracer_entity_id_ = slot.entity_id;
          sparse_chunk_index_ = static_cast<int>(slot.entity_id / kSparseChunkSize);
        }
        ImGui::PopID();

        // Col 1: Entity
        ImGui::TableNextColumn();
        ImGui::Text("#%u (v%u)", slot.entity_id, slot.version);

        // Col 2: Tag
        ImGui::TableNextColumn();
        ImVec4 tag_color = GetTagColor(slot.tag_name);
        ImGui::TextColored(tag_color, "%s", slot.tag_name.c_str());

        // Col 3: Payload
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(slot.payload_preview.c_str());

        // Col 4: Sparse Link
        ImGui::TableNextColumn();
        if (slot.is_linked) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "-> #%u (OK)", slot.entity_id);
        } else {
          ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "BROKEN");
        }
      }
      ImGui::EndTable();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right Column: Sparse Paged Array
    ImGui::BeginChild("SparsePagedArrayChild", ImVec2(half_width, 220.0f), true);
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "SPARSE PAGED ARRAY (sparse[p][off])");

    // Chunk selector
    size_t max_chunks = (active_pool.extent > 0) ? (active_pool.extent + kSparseChunkSize - 1) / kSparseChunkSize : 1;
    if (max_chunks == 0) max_chunks = 1;

    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f);
    char chunk_combo_label[64];
    std::snprintf(chunk_combo_label, sizeof(chunk_combo_label), "IDs %zu..%zu",
                  sparse_chunk_index_ * kSparseChunkSize,
                  (sparse_chunk_index_ + 1) * kSparseChunkSize - 1);

    if (ImGui::BeginCombo("##ChunkCombo", chunk_combo_label)) {
      for (size_t c = 0; c < max_chunks; ++c) {
        char item_name[64];
        std::snprintf(item_name, sizeof(item_name), "IDs %zu..%zu",
                      c * kSparseChunkSize, (c + 1) * kSparseChunkSize - 1);
        bool is_chunk_sel = (sparse_chunk_index_ == static_cast<int>(c));
        if (ImGui::Selectable(item_name, is_chunk_sel)) {
          sparse_chunk_index_ = static_cast<int>(c);
        }
      }
      ImGui::EndCombo();
    }

    const auto sparse_slots = model.GetSparseChunk(
        selected_pool_type_id_, static_cast<size_t>(sparse_chunk_index_), kSparseChunkSize);

    if (ImGui::BeginTable("SparseArrayTable", 5,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_ScrollY, ImVec2(0, 180.0f))) {
      ImGui::TableSetupColumn("Ent ID", ImGuiTableColumnFlags_WidthFixed, 50.0f);
      ImGui::TableSetupColumn("Registry", ImGuiTableColumnFlags_WidthFixed, 60.0f);
      ImGui::TableSetupColumn("Sparse Slot Value", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthFixed, 55.0f);
      ImGui::TableSetupColumn("Dense Link", ImGuiTableColumnFlags_WidthFixed, 75.0f);
      ImGui::TableHeadersRow();

      for (const auto& slot : sparse_slots) {
        ImGui::TableNextRow();

        bool is_row_highlighted = (selected_sparse_entity_id_ == static_cast<int>(slot.entity_id)) ||
                                  (slot.is_assigned && selected_dense_idx_ == static_cast<int>(slot.mapped_dense_index));
        if (is_row_highlighted) {
          ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.8f, 0.7f, 0.2f, 0.45f)));
        }

        // Col 0: Entity ID
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(slot.entity_id));
        char id_label[16];
        std::snprintf(id_label, sizeof(id_label), "#%u", slot.entity_id);
        if (ImGui::Selectable(id_label, is_row_highlighted, ImGuiSelectableFlags_SpanAllColumns)) {
          selected_sparse_entity_id_ = static_cast<int>(slot.entity_id);
          tracer_entity_id_ = slot.entity_id;
          if (slot.is_assigned) {
            selected_dense_idx_ = static_cast<int>(slot.mapped_dense_index);
          } else {
            selected_dense_idx_ = -1;
          }
        }
        ImGui::PopID();

        // Col 1: Registry Alive State
        ImGui::TableNextColumn();
        if (slot.is_alive_in_registry) {
          ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "Alive");
        } else {
          ImGui::TextDisabled("Free/Dead");
        }

        // Col 2: Sparse Slot Content
        ImGui::TableNextColumn();
        if (slot.is_assigned) {
          ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "-> Packed[%zu]", slot.mapped_dense_index);
        } else {
          ImGui::TextDisabled("[ null / Unassigned ]");
        }

        // Col 3: Stored Version
        ImGui::TableNextColumn();
        if (slot.is_assigned) {
          if (slot.version_matches) {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "v%u (OK)", slot.stored_version);
          } else {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "v%u (MIS)", slot.stored_version);
          }
        } else {
          ImGui::TextDisabled("-");
        }

        // Col 4: Dense Link
        ImGui::TableNextColumn();
        if (slot.is_assigned) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "<-- [%zu]", slot.mapped_dense_index);
        } else {
          ImGui::TextDisabled("-");
        }
      }
      ImGui::EndTable();
    }
    ImGui::EndChild();
  }

  ImGui::Separator();

  // 6. Live O(1) Indirection & Lookup Tracer
  if (ImGui::CollapsingHeader("Live O(1) Indirection Lookup Tracer", ImGuiTreeNodeFlags_DefaultOpen)) {
    const auto alive_entities = model.GetAliveEntities();

    // Entity selector
    ImGui::Text("Select Entity to Trace:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(250.0f);

    std::string tracer_label = "Entity #" + std::to_string(tracer_entity_id_);
    for (const auto& e : alive_entities) {
      if (e.id == tracer_entity_id_) {
        tracer_label = "Entity #" + std::to_string(e.id) + " (v" + std::to_string(e.version) + ") [" + e.tag_name + "]";
        break;
      }
    }

    if (ImGui::BeginCombo("##TracerEntityCombo", tracer_label.c_str())) {
      for (const auto& e : alive_entities) {
        std::string item_name = "Entity #" + std::to_string(e.id) + " (v" + std::to_string(e.version) + ") [" + e.tag_name + "]";
        bool is_e_sel = (tracer_entity_id_ == e.id);
        if (ImGui::Selectable(item_name.c_str(), is_e_sel)) {
          tracer_entity_id_ = e.id;
          selected_sparse_entity_id_ = static_cast<int>(e.id);
          sparse_chunk_index_ = static_cast<int>(e.id / kSparseChunkSize);
        }
      }
      ImGui::EndCombo();
    }

    auto trace = model.TraceLookup(selected_pool_type_id_, tracer_entity_id_);

    ImGui::Indent(10.0f);
    ImGui::Text("1. Input Entity Handle:     Entity #%u (Version: %u)",
                trace.entity_id, trace.entity_version);

    ImGui::Text("2. Paging Coordinates:      Page Index = %zu (of 4096)  |  Offset in Page = %zu",
                trace.page_index, trace.offset_in_page);

    if (trace.is_contained) {
      ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                         "3. Sparse Table Probe:      sparse[%zu][%zu] -> Mapped Dense Index = %zu, Sparse Version = %u",
                         trace.page_index, trace.offset_in_page, trace.dense_index, trace.sparse_version);

      if (trace.version_valid) {
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                           "4. Version Check:           Registry Version (%u) == Sparse Version (%u) -> [OK: VALID MATCH]",
                           trace.entity_version, trace.sparse_version);
      } else {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                           "4. Version Check:           Registry Version (%u) != Sparse Version (%u) -> [ERROR: STALE/TOMBSTONE]",
                           trace.entity_version, trace.sparse_version);
      }

      ImGui::Text("5. Dense Packed Array Jump: packed[%zu] = Entity #%u (v%u)",
                  trace.dense_index,
                  static_cast<uint32_t>(entt::to_entity(trace.dense_entity)),
                  static_cast<uint32_t>(entt::to_version(trace.dense_entity)));

      ImGui::Text("6. Component Payload Read:  %s", trace.payload_preview.c_str());

      ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f),
                         "7. Invariant Verification:  storage.contains(Entity #%u) == true && storage.index(Entity #%u) == %zu",
                         trace.entity_id, trace.entity_id, trace.dense_index);
    } else {
      ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f),
                         "3. Sparse Table Probe:      sparse[%zu][%zu] = [ null / Unassigned ] (Entity does not possess this component)",
                         trace.page_index, trace.offset_in_page);
      ImGui::TextDisabled("4. Indirection Resolution:  Lookup halted in O(1) time without accessing dense payload.");
    }
    ImGui::Unindent(10.0f);
  }

  ImGui::End();
}

void omg::SparseSetVisualizer::Render(const entt::registry& registry, bool* is_open) {
  if (is_open && !*is_open) {
    return;
  }

  ImGui::SetNextWindowSize(ImVec2(880, 620), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Sparse Set Visualizer", is_open)) {
    ImGui::End();
    return;
  }

  const auto pools = SparseSetIntrospector::InspectPools(registry);
  const size_t alive_count = EntityIntrospector::GetAliveEntityCount(registry);
  const size_t total_pages = SparseSetIntrospector::GetTotalAllocatedPages(registry);

  // 1. Top Metrics Summary Bar
  ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Storage Pools: %zu", pools.size());
  ImGui::SameLine();
  ImGui::Text("| Alive Entities: %zu", alive_count);
  ImGui::SameLine();
  ImGui::Text("| Page Size: 4096 (16 KB/page)");
  ImGui::SameLine();
  ImGui::Text("| Total Allocated Pages: %zu", total_pages);

  ImGui::Separator();

  // 2. Filter Bar
  ImGui::InputTextWithHint("##PoolSearchFilter", "Filter storage pools by name...",
                          pool_filter_buffer_, sizeof(pool_filter_buffer_));
  ImGui::SameLine();
  if (ImGui::Button("Clear")) {
    pool_filter_buffer_[0] = '\0';
  }
  ImGui::SameLine();
  const char* filter_items[] = {"All Pools", "Data Only", "Tags Only"};
  ImGui::SetNextItemWidth(120.0f);
  ImGui::Combo("##CategoryFilter", &show_tag_components_filter_, filter_items, IM_ARRAYSIZE(filter_items));

  std::string_view pool_query{pool_filter_buffer_};

  // 3. Storage Pool Overview Table
  if (ImGui::CollapsingHeader("Storage Pool Overview", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (ImGui::BeginTable("StoragePoolsTable", 9,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                          ImVec2(0, 140.0f))) {
      ImGui::TableSetupColumn("Type / Component Name", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthFixed, 80.0f);
      ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 45.0f);
      ImGui::TableSetupColumn("Capacity", ImGuiTableColumnFlags_WidthFixed, 60.0f);
      ImGui::TableSetupColumn("Extent", ImGuiTableColumnFlags_WidthFixed, 55.0f);
      ImGui::TableSetupColumn("Pages", ImGuiTableColumnFlags_WidthFixed, 50.0f);
      ImGui::TableSetupColumn("Policy", ImGuiTableColumnFlags_WidthFixed, 90.0f);
      ImGui::TableSetupColumn("Est. Memory", ImGuiTableColumnFlags_WidthFixed, 85.0f);
      ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 65.0f);
      ImGui::TableHeadersRow();

      for (const auto& pool : pools) {
        if (!pool_query.empty() && !StringContainsCaseInsensitive(pool.type_name, pool_query)) {
          continue;
        }

        if (show_tag_components_filter_ == 1 && pool.category == StorageCategory::TagComponent) {
          continue;
        }
        if (show_tag_components_filter_ == 2 && pool.category == StorageCategory::DataComponent) {
          continue;
        }

        ImGui::TableNextRow();

        bool is_selected = (selected_pool_type_id_ == pool.type_id);
        if (is_selected) {
          ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.2f, 0.4f, 0.6f, 0.4f)));
        }

        // Col 0: Name
        ImGui::TableNextColumn();
        if (is_selected) {
          ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.4f, 1.0f), "> %s", pool.type_name.c_str());
        } else {
          ImGui::Text("%s", pool.type_name.c_str());
        }

        // Col 1: Category
        ImGui::TableNextColumn();
        if (pool.category == StorageCategory::EntityStorage) {
          ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Entity");
        } else if (pool.category == StorageCategory::TagComponent) {
          ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Tag");
        } else {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "Data");
        }

        // Col 2: Size
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.size);

        // Col 3: Capacity
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.capacity);

        // Col 4: Extent
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.extent);

        // Col 5: Pages
        ImGui::TableNextColumn();
        ImGui::Text("%zu", pool.allocated_pages);

        // Col 6: Policy
        ImGui::TableNextColumn();
        ImGui::Text("%s", GetPolicyString(pool.policy));

        // Col 7: Memory
        ImGui::TableNextColumn();
        float kb = static_cast<float>(pool.estimated_memory_bytes) / 1024.0f;
        ImGui::Text("%.2f KB", kb);

        // Col 8: Action button
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(pool.type_id));
        if (is_selected) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[ACTIVE]");
        } else {
          if (ImGui::SmallButton("Inspect")) {
            selected_pool_type_id_ = pool.type_id;
            selected_dense_idx_ = -1;
            selected_sparse_entity_id_ = -1;
          }
        }
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
  }

  ImGui::Separator();

  // Find selected pool details
  StoragePoolSummary active_pool;
  for (const auto& p : pools) {
    if (p.type_id == selected_pool_type_id_) {
      active_pool = p;
      break;
    }
  }

  // 4. Dual-Array Visualizer Section (Dense Packed Array vs Sparse Paged Array)
  std::string pool_header = "Selected Pool: " + active_pool.type_name +
                            " — " + std::to_string(active_pool.size) + " Active Elements (Cap: " +
                            std::to_string(active_pool.capacity) + ", Extent: " +
                            std::to_string(active_pool.extent) + ")";

  if (ImGui::CollapsingHeader(pool_header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
    float half_width = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;

    // Left Column: Dense Packed Array
    ImGui::BeginChild("DensePackedArrayChild", ImVec2(half_width, 220.0f), true);
    ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "DENSE PACKED ARRAY (packed[i])");
    ImGui::SameLine();
    ImGui::TextDisabled("(Contiguous Buffer)");

    const auto dense_slots = SparseSetIntrospector::InspectDenseArray(registry, selected_pool_type_id_);

    if (ImGui::BeginTable("DenseArrayTable", 5,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_ScrollY, ImVec2(0, 180.0f))) {
      ImGui::TableSetupColumn("Idx", ImGuiTableColumnFlags_WidthFixed, 35.0f);
      ImGui::TableSetupColumn("Entity", ImGuiTableColumnFlags_WidthFixed, 90.0f);
      ImGui::TableSetupColumn("Tag", ImGuiTableColumnFlags_WidthFixed, 55.0f);
      ImGui::TableSetupColumn("Payload Preview", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Sparse Link", ImGuiTableColumnFlags_WidthFixed, 75.0f);
      ImGui::TableHeadersRow();

      for (const auto& slot : dense_slots) {
        ImGui::TableNextRow();

        bool is_row_highlighted = (selected_dense_idx_ == static_cast<int>(slot.dense_index)) ||
                                  (selected_sparse_entity_id_ == static_cast<int>(slot.entity_id));
        if (is_row_highlighted) {
          ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.8f, 0.7f, 0.2f, 0.45f)));
        }

        // Col 0: Dense Index
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(slot.dense_index));
        char idx_label[16];
        std::snprintf(idx_label, sizeof(idx_label), "[%zu]", slot.dense_index);
        if (ImGui::Selectable(idx_label, is_row_highlighted, ImGuiSelectableFlags_SpanAllColumns)) {
          selected_dense_idx_ = static_cast<int>(slot.dense_index);
          selected_sparse_entity_id_ = static_cast<int>(slot.entity_id);
          tracer_entity_id_ = slot.entity_id;
          sparse_chunk_index_ = static_cast<int>(slot.entity_id / kSparseChunkSize);
        }
        ImGui::PopID();

        // Col 1: Entity
        ImGui::TableNextColumn();
        ImGui::Text("#%u (v%u)", slot.entity_id, slot.version);

        // Col 2: Tag
        ImGui::TableNextColumn();
        ImVec4 tag_color = GetTagColor(slot.tag_name);
        ImGui::TextColored(tag_color, "%s", slot.tag_name.c_str());

        // Col 3: Payload
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(slot.payload_preview.c_str());

        // Col 4: Sparse Link
        ImGui::TableNextColumn();
        if (slot.is_linked) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "-> #%u (OK)", slot.entity_id);
        } else {
          ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "BROKEN");
        }
      }
      ImGui::EndTable();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right Column: Sparse Paged Array
    ImGui::BeginChild("SparsePagedArrayChild", ImVec2(half_width, 220.0f), true);
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "SPARSE PAGED ARRAY (sparse[p][off])");

    // Chunk selector
    size_t max_chunks = (active_pool.extent > 0) ? (active_pool.extent + kSparseChunkSize - 1) / kSparseChunkSize : 1;
    if (max_chunks == 0) max_chunks = 1;

    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f);
    char chunk_combo_label[64];
    std::snprintf(chunk_combo_label, sizeof(chunk_combo_label), "IDs %zu..%zu",
                  sparse_chunk_index_ * kSparseChunkSize,
                  (sparse_chunk_index_ + 1) * kSparseChunkSize - 1);

    if (ImGui::BeginCombo("##ChunkCombo", chunk_combo_label)) {
      for (size_t c = 0; c < max_chunks; ++c) {
        char item_name[64];
        std::snprintf(item_name, sizeof(item_name), "IDs %zu..%zu",
                      c * kSparseChunkSize, (c + 1) * kSparseChunkSize - 1);
        bool is_chunk_sel = (sparse_chunk_index_ == static_cast<int>(c));
        if (ImGui::Selectable(item_name, is_chunk_sel)) {
          sparse_chunk_index_ = static_cast<int>(c);
        }
      }
      ImGui::EndCombo();
    }

    const auto sparse_slots = SparseSetIntrospector::InspectSparsePage(
        registry, selected_pool_type_id_, static_cast<size_t>(sparse_chunk_index_), kSparseChunkSize);

    if (ImGui::BeginTable("SparseArrayTable", 5,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_ScrollY, ImVec2(0, 180.0f))) {
      ImGui::TableSetupColumn("Ent ID", ImGuiTableColumnFlags_WidthFixed, 50.0f);
      ImGui::TableSetupColumn("Registry", ImGuiTableColumnFlags_WidthFixed, 60.0f);
      ImGui::TableSetupColumn("Sparse Slot Value", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthFixed, 55.0f);
      ImGui::TableSetupColumn("Dense Link", ImGuiTableColumnFlags_WidthFixed, 75.0f);
      ImGui::TableHeadersRow();

      for (const auto& slot : sparse_slots) {
        ImGui::TableNextRow();

        bool is_row_highlighted = (selected_sparse_entity_id_ == static_cast<int>(slot.entity_id)) ||
                                  (slot.is_assigned && selected_dense_idx_ == static_cast<int>(slot.mapped_dense_index));
        if (is_row_highlighted) {
          ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.8f, 0.7f, 0.2f, 0.45f)));
        }

        // Col 0: Entity ID
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(slot.entity_id));
        char id_label[16];
        std::snprintf(id_label, sizeof(id_label), "#%u", slot.entity_id);
        if (ImGui::Selectable(id_label, is_row_highlighted, ImGuiSelectableFlags_SpanAllColumns)) {
          selected_sparse_entity_id_ = static_cast<int>(slot.entity_id);
          tracer_entity_id_ = slot.entity_id;
          if (slot.is_assigned) {
            selected_dense_idx_ = static_cast<int>(slot.mapped_dense_index);
          } else {
            selected_dense_idx_ = -1;
          }
        }
        ImGui::PopID();

        // Col 1: Registry Alive State
        ImGui::TableNextColumn();
        if (slot.is_alive_in_registry) {
          ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "Alive");
        } else {
          ImGui::TextDisabled("Free/Dead");
        }

        // Col 2: Sparse Slot Content
        ImGui::TableNextColumn();
        if (slot.is_assigned) {
          ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "-> Packed[%zu]", slot.mapped_dense_index);
        } else {
          ImGui::TextDisabled("[ null / Unassigned ]");
        }

        // Col 3: Stored Version
        ImGui::TableNextColumn();
        if (slot.is_assigned) {
          if (slot.version_matches) {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "v%u (OK)", slot.stored_version);
          } else {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "v%u (MIS)", slot.stored_version);
          }
        } else {
          ImGui::TextDisabled("-");
        }

        // Col 4: Dense Link
        ImGui::TableNextColumn();
        if (slot.is_assigned) {
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "<-- [%zu]", slot.mapped_dense_index);
        } else {
          ImGui::TextDisabled("-");
        }
      }
      ImGui::EndTable();
    }
    ImGui::EndChild();
  }

  ImGui::Separator();

  // 5. Live O(1) Indirection & Lookup Tracer
  if (ImGui::CollapsingHeader("Live O(1) Indirection Lookup Tracer", ImGuiTreeNodeFlags_DefaultOpen)) {
    const auto alive_entities = EntityIntrospector::InspectEntities(registry);

    // Entity selector
    ImGui::Text("Select Entity to Trace:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(250.0f);

    std::string tracer_label = "Entity #" + std::to_string(tracer_entity_id_);
    for (const auto& e : alive_entities) {
      if (e.id == tracer_entity_id_) {
        tracer_label = "Entity #" + std::to_string(e.id) + " (v" + std::to_string(e.version) + ") [" + e.tag_name + "]";
        break;
      }
    }

    if (ImGui::BeginCombo("##TracerEntityCombo", tracer_label.c_str())) {
      for (const auto& e : alive_entities) {
        std::string item_name = "Entity #" + std::to_string(e.id) + " (v" + std::to_string(e.version) + ") [" + e.tag_name + "]";
        bool is_e_sel = (tracer_entity_id_ == e.id);
        if (ImGui::Selectable(item_name.c_str(), is_e_sel)) {
          tracer_entity_id_ = e.id;
          selected_sparse_entity_id_ = static_cast<int>(e.id);
          sparse_chunk_index_ = static_cast<int>(e.id / kSparseChunkSize);
        }
      }
      ImGui::EndCombo();
    }

    entt::entity target_ent = entt::null;
    for (const auto& e : alive_entities) {
      if (e.id == tracer_entity_id_) {
        target_ent = e.handle;
        break;
      }
    }
    if (target_ent == entt::null) {
      auto current_ver = registry.current(entt::entt_traits<entt::entity>::construct(tracer_entity_id_, 0));
      target_ent = entt::entt_traits<entt::entity>::construct(tracer_entity_id_, current_ver);
    }
    auto trace = SparseSetIntrospector::TraceLookup(registry, selected_pool_type_id_, target_ent);

    ImGui::Indent(10.0f);
    ImGui::Text("1. Input Entity Handle:     Entity #%u (Version: %u)",
                trace.entity_id, trace.entity_version);

    ImGui::Text("2. Paging Coordinates:      Page Index = %zu (of 4096)  |  Offset in Page = %zu",
                trace.page_index, trace.offset_in_page);

    if (trace.is_contained) {
      ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                         "3. Sparse Table Probe:      sparse[%zu][%zu] -> Mapped Dense Index = %zu, Sparse Version = %u",
                         trace.page_index, trace.offset_in_page, trace.dense_index, trace.sparse_version);

      if (trace.version_valid) {
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                           "4. Version Check:           Registry Version (%u) == Sparse Version (%u) -> [OK: VALID MATCH]",
                           trace.entity_version, trace.sparse_version);
      } else {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                           "4. Version Check:           Registry Version (%u) != Sparse Version (%u) -> [ERROR: STALE/TOMBSTONE]",
                           trace.entity_version, trace.sparse_version);
      }

      ImGui::Text("5. Dense Packed Array Jump: packed[%zu] = Entity #%u (v%u)",
                  trace.dense_index,
                  static_cast<uint32_t>(entt::to_entity(trace.dense_entity)),
                  static_cast<uint32_t>(entt::to_version(trace.dense_entity)));

      ImGui::Text("6. Component Payload Read:  %s", trace.payload_preview.c_str());

      ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f),
                         "7. Invariant Verification:  storage.contains(Entity #%u) == true && storage.index(Entity #%u) == %zu",
                         trace.entity_id, trace.entity_id, trace.dense_index);
    } else {
      ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f),
                         "3. Sparse Table Probe:      sparse[%zu][%zu] = [ null / Unassigned ] (Entity does not possess this component)",
                         trace.page_index, trace.offset_in_page);
      ImGui::TextDisabled("4. Indirection Resolution:  Lookup halted in O(1) time without accessing dense payload.");
    }
    ImGui::Unindent(10.0f);
  }

  ImGui::End();
}
