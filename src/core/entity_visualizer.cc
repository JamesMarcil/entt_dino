/**
 * @file      entity_visualizer.cc
 * @brief     Dear ImGui visualizer implementation for EnTT entities and components
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/entity_visualizer.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "core/component_inspector.h"
#include "core/entity_introspector.h"

namespace {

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

}  // namespace

void omg::EntityVisualizer::Render(const entt::registry& registry, bool* is_open) {
  if (is_open && !*is_open) {
    return;
  }

  ImGui::SetNextWindowSize(ImVec2(720, 500), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Entity Inspector", is_open)) {
    ImGui::End();
    return;
  }

  const auto entities = EntityIntrospector::InspectEntities(registry);
  const size_t alive_count = EntityIntrospector::GetAliveEntityCount(registry);
  const size_t pool_count = EntityIntrospector::GetStoragePoolCount(registry);

  // Top header status bar
  ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Alive Entities: %zu", alive_count);
  ImGui::SameLine();
  ImGui::Text("| Storage Pools: %zu", pool_count);

  ImGui::Separator();

  // Search filter
  ImGui::InputTextWithHint("##EntitySearchFilter", "Filter by ID, tag, or component name...", filter_buffer_, sizeof(filter_buffer_));
  ImGui::SameLine();
  if (ImGui::Button("Clear")) {
    filter_buffer_[0] = '\0';
  }

  ImGui::SameLine();
  if (ImGui::Button("Expand All")) {
    expand_collapse_state_ = 1;
  }
  ImGui::SameLine();
  if (ImGui::Button("Collapse All")) {
    expand_collapse_state_ = -1;
  }

  std::string_view query{filter_buffer_};

  ImGui::Separator();

  // Child region for scrollable entity list
  if (ImGui::BeginChild("EntityListScrollRegion", ImVec2(0, 0), true)) {
    size_t matching_entities = 0;

    for (const auto& ent_info : entities) {
      // Filter logic
      bool matches = query.empty();
      if (!matches) {
        std::string id_str = std::to_string(ent_info.id);
        if (StringContainsCaseInsensitive(id_str, query) ||
            StringContainsCaseInsensitive(ent_info.tag_name, query)) {
          matches = true;
        } else {
          for (const auto& comp : ent_info.attached_components) {
            if (StringContainsCaseInsensitive(comp.type_name, query)) {
              matches = true;
              break;
            }
          }
        }
      }

      if (!matches) {
        continue;
      }
      matching_entities++;

      // Configure expand/collapse override if triggered
      if (expand_collapse_state_ == 1) {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
      } else if (expand_collapse_state_ == -1) {
        ImGui::SetNextItemOpen(false, ImGuiCond_Always);
      }

      // Entity Tree Header
      std::string header_label = "Entity #" + std::to_string(ent_info.id) +
                                 " (v" + std::to_string(ent_info.version) + ") [" +
                                 ent_info.tag_name + "] — " +
                                 std::to_string(ent_info.attached_components.size()) +
                                 " Components";

      ImGui::PushID(static_cast<int>(ent_info.id));

      ImVec4 tag_color = GetTagColor(ent_info.tag_name);
      ImGui::PushStyleColor(ImGuiCol_Text, tag_color);
      bool entity_open = ImGui::TreeNodeEx(header_label.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
      ImGui::PopStyleColor();

      if (entity_open) {
        ImGui::Indent(12.0f);

        for (const auto& comp : ent_info.attached_components) {
          std::string comp_label = std::string(comp.type_name);
          if (comp.is_tag) {
            comp_label += "  [Tag Component]";
          }

          if (expand_collapse_state_ == 1) {
            ImGui::SetNextItemOpen(true, ImGuiCond_Always);
          } else if (expand_collapse_state_ == -1) {
            ImGui::SetNextItemOpen(false, ImGuiCond_Always);
          }

          ImGui::PushID(static_cast<int>(comp.type_id));
          bool comp_open = ImGui::TreeNodeEx(comp_label.c_str(), ImGuiTreeNodeFlags_None);

          if (comp_open) {
            ImGui::Indent(10.0f);
            ComponentInspector::RenderComponent(registry, ent_info.handle, comp.type_id);
            ImGui::Unindent(10.0f);
            ImGui::TreePop();
          }
          ImGui::PopID();
        }

        ImGui::Unindent(12.0f);
        ImGui::TreePop();
      }

      ImGui::PopID();
    }

    if (matching_entities == 0) {
      ImGui::TextDisabled("No entities matching '%s'", filter_buffer_);
    }
  }
  ImGui::EndChild();

  // Reset transient expand/collapse trigger
  expand_collapse_state_ = 0;

  ImGui::End();
}
