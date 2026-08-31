/**
 * @file      system_visualizer.cc
 * @brief     Dear ImGui visualizer implementation for EnTT system execution order
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/system_visualizer.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

namespace {

bool StringContainsCaseInsensitive(std::string_view str, std::string_view query) {
  if (query.empty()) return true;
  auto it = std::search(
      str.begin(), str.end(),
      query.begin(), query.end(),
      [](char ch1, char ch2) { return std::tolower(ch1) == std::tolower(ch2); });
  return (it != str.end());
}

}  // namespace

void omg::SystemVisualizer::Render(const omg::SystemGraph& graph, bool is_connected, bool* is_open) {
  if (is_open && !*is_open) {
    return;
  }

  ImGui::SetNextWindowSize(ImVec2(750, 520), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("System Execution Order", is_open)) {
    ImGui::End();
    return;
  }

  // Header status banner
  if (is_connected) {
    if (graph.system_count() == 0) {
      ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.25f, 1.0f), "[Connected - Waiting for System Graph]");
    } else if (graph.is_valid_dag()) {
      ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.3f, 1.0f), "[Live Connected - ✓ Valid DAG]");
    } else {
      ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "[Live Connected - ⚠ Cycle Detected!]");
    }
  } else {
    if (graph.system_count() > 0) {
      ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.25f, 1.0f), "[Disconnected - Showing Cached State]");
    } else {
      ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.65f, 1.0f), "[Disconnected - No Systems Loaded]");
    }
  }
  ImGui::SameLine();
  ImGui::Text("| Total Systems: %zu", graph.system_count());

  ImGui::SameLine();
  ImGui::Spacing();
  ImGui::SameLine();
  ImGui::TextDisabled("(Generated via EnTT flow graph & topological scheduler)");

  ImGui::Separator();

  // Search filter
  ImGui::InputTextWithHint("##SearchFilter", "Filter systems or components...", filter_buffer_, sizeof(filter_buffer_));
  ImGui::SameLine();
  if (ImGui::Button("Clear")) {
    filter_buffer_[0] = '\0';
  }

  std::string_view filter_str{filter_buffer_};

  ImGui::Separator();

  const auto& order = graph.execution_order();
  const auto& nodes = graph.nodes();

  // Main table
  static const ImGuiTableFlags table_flags =
      ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
      ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

  if (ImGui::BeginTable("SystemsExecutionTable", 5, table_flags, ImVec2(0, 240))) {
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 35.0f);
    ImGui::TableSetupColumn("System Name", ImGuiTableColumnFlags_WidthStretch, 0.30f);
    ImGui::TableSetupColumn("Read (RO)", ImGuiTableColumnFlags_WidthStretch, 0.25f);
    ImGui::TableSetupColumn("Write (RW)", ImGuiTableColumnFlags_WidthStretch, 0.25f);
    ImGui::TableSetupColumn("Dependencies", ImGuiTableColumnFlags_WidthStretch, 0.20f);
    ImGui::TableHeadersRow();

    for (size_t step = 0; step < order.size(); ++step) {
      size_t sys_idx = order[step];
      if (sys_idx >= nodes.size()) continue;

      const auto& node = nodes[sys_idx];

      // Filter check against system name and components
      bool matches_filter = filter_str.empty() || StringContainsCaseInsensitive(node.name, filter_str);
      if (!matches_filter) {
        for (const auto& r : node.access.reads) {
          if (StringContainsCaseInsensitive(r, filter_str)) {
            matches_filter = true;
            break;
          }
        }
      }
      if (!matches_filter) {
        for (const auto& w : node.access.writes) {
          if (StringContainsCaseInsensitive(w, filter_str)) {
            matches_filter = true;
            break;
          }
        }
      }

      if (!matches_filter) continue;

      ImGui::TableNextRow();

      // Column 0: Execution Index
      ImGui::TableSetColumnIndex(0);
      ImGui::Text("%zu", step + 1);

      // Column 1: System Name (Selectable)
      ImGui::TableSetColumnIndex(1);
      bool is_selected = (selected_system_idx_ == static_cast<int>(sys_idx));
      std::string label = node.name;
      if (node.access.is_sync_point) {
        label += " [SYNC]";
      }
      if (ImGui::Selectable(label.c_str(), is_selected, ImGuiSelectableFlags_SpanAllColumns)) {
        selected_system_idx_ = static_cast<int>(sys_idx);
      }

      // Column 2: Read Components
      ImGui::TableSetColumnIndex(2);
      if (node.access.reads.empty()) {
        ImGui::TextDisabled("none");
      } else {
        std::string reads_summary;
        for (size_t i = 0; i < node.access.reads.size(); ++i) {
          if (i > 0) reads_summary += ", ";
          // Strip prefix namespace for concise table column
          std::string_view full = node.access.reads[i];
          auto last_colon = full.find_last_of(':');
          reads_summary += (last_colon != std::string_view::npos) ? full.substr(last_colon + 1) : full;
        }
        ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", reads_summary.c_str());
      }

      // Column 3: Write Components
      ImGui::TableSetColumnIndex(3);
      if (node.access.writes.empty()) {
        ImGui::TextDisabled("none");
      } else {
        std::string writes_summary;
        for (size_t i = 0; i < node.access.writes.size(); ++i) {
          if (i > 0) writes_summary += ", ";
          std::string_view full = node.access.writes[i];
          auto last_colon = full.find_last_of(':');
          writes_summary += (last_colon != std::string_view::npos) ? full.substr(last_colon + 1) : full;
        }
        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.25f, 1.0f), "%s", writes_summary.c_str());
      }

      // Column 4: Dependency Summary
      ImGui::TableSetColumnIndex(4);
      ImGui::Text("%zu in / %zu out", node.prerequisites.size(), node.dependents.size());
    }

    ImGui::EndTable();
  }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Text("System Details & Dependency Inspector");

  // Detail panel for selected system
  if (selected_system_idx_ >= 0 && selected_system_idx_ < static_cast<int>(nodes.size())) {
    const auto& selected_node = nodes[selected_system_idx_];

    // Find execution step for selected system
    size_t exec_step = 0;
    for (size_t i = 0; i < order.size(); ++i) {
      if (order[i] == static_cast<size_t>(selected_system_idx_)) {
        exec_step = i + 1;
        break;
      }
    }

    ImGui::Text("Selected: ");
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.4f, 1.0f), "%s", selected_node.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("(Execution Step #%zu of %zu)", exec_step, order.size());

    // Reads list
    if (ImGui::TreeNodeEx("Read Components (RO)", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (selected_node.access.reads.empty()) {
        ImGui::TextDisabled("  No read component dependencies.");
      } else {
        for (const auto& r : selected_node.access.reads) {
          ImGui::Bullet();
          ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "[RO] %s", r.c_str());
        }
      }
      ImGui::TreePop();
    }

    // Writes list
    if (ImGui::TreeNodeEx("Write Components (RW)", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (selected_node.access.writes.empty()) {
        ImGui::TextDisabled("  No written components.");
      } else {
        for (const auto& w : selected_node.access.writes) {
          ImGui::Bullet();
          ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.25f, 1.0f), "[RW] %s", w.c_str());
        }
      }
      ImGui::TreePop();
    }

    // Prerequisites (Depends on)
    if (ImGui::TreeNodeEx("Depends On (Runs After)", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (selected_node.prerequisites.empty()) {
        ImGui::TextDisabled("  No prerequisite systems (Can run in parallel / first).");
      } else {
        for (const auto& dep : selected_node.prerequisites) {
          ImGui::Bullet();
          ImGui::Text("%s", dep.system_name.c_str());
          if (!dep.causative_components.empty()) {
            ImGui::SameLine();
            std::string comps;
            for (size_t c = 0; c < dep.causative_components.size(); ++c) {
              if (c > 0) comps += ", ";
              comps += dep.causative_components[c];
            }
            ImGui::TextDisabled("via (%s)", comps.c_str());
          }
        }
      }
      ImGui::TreePop();
    }

    // Dependents (Blocks)
    if (ImGui::TreeNodeEx("Blocks (Runs Before)", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (selected_node.dependents.empty()) {
        ImGui::TextDisabled("  No dependent systems waiting on this.");
      } else {
        for (const auto& dep : selected_node.dependents) {
          ImGui::Bullet();
          ImGui::Text("%s", dep.system_name.c_str());
          if (!dep.causative_components.empty()) {
            ImGui::SameLine();
            std::string comps;
            for (size_t c = 0; c < dep.causative_components.size(); ++c) {
              if (c > 0) comps += ", ";
              comps += dep.causative_components[c];
            }
            ImGui::TextDisabled("via (%s)", comps.c_str());
          }
        }
      }
      ImGui::TreePop();
    }
  } else {
    ImGui::TextDisabled("Select a system in the table above to inspect its component access and dependencies.");
  }

  ImGui::End();
}
