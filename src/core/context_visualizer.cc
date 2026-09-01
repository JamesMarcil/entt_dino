/**
 * @file      context_visualizer.cc
 * @brief     Dear ImGui visualizer for EnTT context variables implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/context_visualizer.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <vector>

#include <imgui.h>

namespace omg {

namespace {

bool StringContainsCaseInsensitive(std::string_view str, std::string_view query) {
  if (query.empty()) return true;
  auto it = std::search(
      str.begin(), str.end(),
      query.begin(), query.end(),
      [](char ch1, char ch2) { return std::tolower(ch1) == std::tolower(ch2); });
  return (it != str.end());
}

std::string FormatHex(uint32_t val) {
  std::ostringstream ss;
  ss << "0x" << std::uppercase << std::setfill('0') << std::setw(8) << std::hex << val;
  return ss.str();
}

}  // namespace

void ContextVisualizer::Render(const ContextModel& model, bool is_connected, bool* is_open) {
  if (is_open && !*is_open) {
    return;
  }

  ImGui::SetNextWindowSize(ImVec2(880, 600), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Context Variables", is_open)) {
    ImGui::End();
    return;
  }

  // 1. Connection Status Banner
  if (is_connected && model.has_data()) {
    ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f),
                       "[ Live Connected - Streaming 60 Hz (Seq #%llu, Frame #%llu) ]",
                       static_cast<unsigned long long>(model.last_sequence_id()),
                       static_cast<unsigned long long>(model.last_frame_number()));
  } else if (!is_connected && model.has_data()) {
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f),
                       "[ Disconnected - Showing Cached State from Seq #%llu (Frame #%llu) ]",
                       static_cast<unsigned long long>(model.last_sequence_id()),
                       static_cast<unsigned long long>(model.last_frame_number()));
  } else {
    ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f),
                       "[ Disconnected - Waiting for entt_dino connection ]");
  }

  // 2. Metrics Summary Bar
  size_t total_vars = model.total_variables();
  size_t active_vars = model.active_variables_count();
  auto categories = model.GetCategories();

  ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Registered: %zu", total_vars);
  ImGui::SameLine();
  ImGui::Text("| Active in Ctx: %zu", active_vars);
  ImGui::SameLine();
  ImGui::Text("| Inactive: %zu", (total_vars >= active_vars ? total_vars - active_vars : 0));
  ImGui::SameLine();
  ImGui::Text("| Categories: %zu", categories.size());
  ImGui::SameLine();
  ImGui::Text("| Scene: %s", model.scene_name().c_str());

  ImGui::Separator();

  // 3. Filter and Control Bar
  ImGui::InputTextWithHint("##CtxFilter", "Filter variables by name or type...",
                          filter_buffer_, sizeof(filter_buffer_));
  ImGui::SameLine();
  if (ImGui::Button("Clear")) {
    filter_buffer_[0] = '\0';
  }

  ImGui::SameLine();
  std::vector<std::string> cat_options = {"All Categories"};
  for (const auto& cat : categories) {
    cat_options.push_back(cat);
  }
  std::vector<const char*> cat_cstrs;
  for (const auto& s : cat_options) {
    cat_cstrs.push_back(s.c_str());
  }

  ImGui::SetNextItemWidth(150.0f);
  ImGui::Combo("##CategoryFilter", &selected_category_idx_, cat_cstrs.data(), static_cast<int>(cat_cstrs.size()));

  ImGui::SameLine();
  ImGui::Checkbox("Active Only", &show_active_only_);

  std::string_view query{filter_buffer_};

  // 4. Main Categorized Tables View
  for (const auto& category : categories) {
    if (selected_category_idx_ > 0 &&
        selected_category_idx_ - 1 < static_cast<int>(categories.size()) &&
        categories[selected_category_idx_ - 1] != category) {
      continue;
    }

    auto vars = model.GetVariablesByCategory(category);
    std::string header_title = category + " Contexts (" + std::to_string(vars.size()) + " Variables)";

    if (ImGui::CollapsingHeader(header_title.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
      std::string table_id = "Table_" + category;
      if (ImGui::BeginTable(table_id.c_str(), 6,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
                            ImVec2(0, 140.0f))) {
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 60.0f);
        ImGui::TableSetupColumn("Variable Name", ImGuiTableColumnFlags_WidthFixed, 120.0f);
        ImGui::TableSetupColumn("C++ Type Name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Value Type", ImGuiTableColumnFlags_WidthFixed, 90.0f);
        ImGui::TableSetupColumn("Current Value", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();

        for (const auto& var : vars) {
          if (!query.empty()) {
            if (!StringContainsCaseInsensitive(var.variable_name, query) &&
                !StringContainsCaseInsensitive(var.type_name, query) &&
                !StringContainsCaseInsensitive(var.category, query)) {
              continue;
            }
          }

          if (show_active_only_ && !var.is_present) {
            continue;
          }

          ImGui::TableNextRow();

          // Column 0: Status
          ImGui::TableSetColumnIndex(0);
          if (var.is_present) {
            ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "[ ON ]");
          } else {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "[ OFF]");
          }

          // Column 1: Variable Name
          ImGui::TableSetColumnIndex(1);
          ImGui::Text("%s", var.variable_name.c_str());

          // Column 2: C++ Type Name
          ImGui::TableSetColumnIndex(2);
          ImGui::TextColored(ImVec4(0.7f, 0.85f, 1.0f, 1.0f), "%s", var.type_name.c_str());

          // Column 3: Value Type
          ImGui::TableSetColumnIndex(3);
          ImGui::TextColored(ImVec4(0.9f, 0.7f, 0.3f, 1.0f), "%s", var.value_type.c_str());

          // Column 4: Current Value
          ImGui::TableSetColumnIndex(4);
          if (var.is_present) {
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.5f, 1.0f), "%s", var.value_string.c_str());
          } else {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", var.value_string.c_str());
          }

          // Column 5: Action (Inspect)
          ImGui::TableSetColumnIndex(5);
          std::string btn_label = "Inspect##" + std::to_string(var.type_id);
          if (ImGui::SmallButton(btn_label.c_str())) {
            selected_type_id_ = var.type_id;
          }
        }
        ImGui::EndTable();
      }
    }
  }

  // 5. Detail Inspector Panel (Selected Variable)
  ImGui::Separator();
  net::ContextVariableDto selected_var;
  if (selected_type_id_ != 0 && model.GetVariable(selected_type_id_, selected_var)) {
    std::string inspector_title = "DETAIL INSPECTOR: " + selected_var.type_name + " (" + selected_var.variable_name + ")";
    if (ImGui::CollapsingHeader(inspector_title.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
      if (ImGui::BeginTable("InspectorTable", 2, ImGuiTableFlags_None)) {
        ImGui::TableSetupColumn("Left", ImGuiTableColumnFlags_WidthFixed, 360.0f);
        ImGui::TableSetupColumn("Right", ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Text("Variable Name:   ");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "%s", selected_var.variable_name.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("Type Hash (ID):  ");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f), "%s", FormatHex(selected_var.type_id).c_str());

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Text("C++ Type Name:   ");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.8f, 1.0f), "%s", selected_var.type_name.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("Memory Size:     ");
        ImGui::SameLine();
        ImGui::Text("%zu bytes", selected_var.memory_size_bytes);

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Text("Category:        ");
        ImGui::SameLine();
        ImGui::Text("%s", selected_var.category.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("Presence Status: ");
        ImGui::SameLine();
        if (selected_var.is_present) {
          ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "Active in registry.ctx()");
        } else {
          ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Erased / Inactive");
        }

        ImGui::EndTable();
      }

      ImGui::Separator();

      // Formatted Value Breakdown:
      ImGui::Text("Current Value Preview: ");
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.4f, 1.0f), "%s", selected_var.value_string.c_str());

      if (!selected_var.value_json.is_null() && !selected_var.value_json.empty()) {
        ImGui::Text("Structured JSON Payload: %s", selected_var.value_json.dump(2).c_str());
      }

      // Mutation History:
      auto history = model.GetHistory(selected_var.type_id);
      if (!history.empty()) {
        ImGui::Text("Recent Mutation History (%zu entries):", history.size());
        if (ImGui::BeginChild("HistList", ImVec2(0, 90.0f), ImGuiChildFlags_Borders)) {
          for (auto it = history.rbegin(); it != history.rend(); ++it) {
            ImGui::Text("[Frame #%llu] -> %s",
                        static_cast<unsigned long long>(it->first),
                        it->second.c_str());
          }
        }
        ImGui::EndChild();
      }
    }
  } else {
    ImGui::TextDisabled("Select a context variable above to inspect properties and mutation history.");
  }

  ImGui::End();
}

}  // namespace omg
