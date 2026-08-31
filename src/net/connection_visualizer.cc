/**
 * @file      connection_visualizer.cc
 * @brief     Dear ImGui interface implementation for network connection management
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "net/connection_visualizer.h"

#include <imgui.h>
#include <spdlog/spdlog.h>

namespace omg::net {

ConnectionVisualizer::ConnectionVisualizer() = default;

void ConnectionVisualizer::Render(DiscoveryListener& listener, VisualizerClient& client, bool* is_open) {
  if (is_open && !*is_open) {
    return;
  }

  // Consume any newly arrived telemetry packets from the lock-free inbox
  std::vector<DummyTelemetryPayload> new_packets = client.ConsumeReceivedTelemetry();
  for (auto& pkt : new_packets) {
    telemetry_history_.push_front(std::move(pkt));
    if (telemetry_history_.size() > kMaxTelemetryHistory) {
      telemetry_history_.pop_back();
    }
  }

  ImGui::SetNextWindowSize(ImVec2(880, 680), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Network Connection", is_open)) {
    ImGui::End();
    return;
  }

  RenderSummaryBar(client);
  ImGui::Separator();

  if (ImGui::CollapsingHeader("Auto-Discovered Clients", ImGuiTreeNodeFlags_DefaultOpen)) {
    RenderDiscoveredClientsTable(listener, client);
  }

  if (ImGui::CollapsingHeader("Manual Connection", ImGuiTreeNodeFlags_DefaultOpen)) {
    RenderManualConnectionForm(client);
  }

  if (ImGui::CollapsingHeader("Live Dummy Telemetry Stream", ImGuiTreeNodeFlags_DefaultOpen)) {
    RenderTelemetryStream(client);
  }

  ImGui::End();
}

void ConnectionVisualizer::RenderSummaryBar(VisualizerClient& client) {
  ConnectionState state = client.state();

  ImVec4 status_color = ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
  switch (state) {
    case ConnectionState::Connected:
      status_color = ImVec4(0.2f, 0.9f, 0.3f, 1.0f);  // Green
      break;
    case ConnectionState::Connecting:
      status_color = ImVec4(1.0f, 0.85f, 0.2f, 1.0f); // Yellow
      break;
    case ConnectionState::ConnectionError:
      status_color = ImVec4(0.95f, 0.25f, 0.25f, 1.0f); // Red
      break;
    default:
      status_color = ImVec4(0.6f, 0.6f, 0.65f, 1.0f); // Gray
      break;
  }

  ImGui::Text("Status:");
  ImGui::SameLine();
  ImGui::TextColored(status_color, "[ %s ]", ConnectionStateToString(state));

  if (state == ConnectionState::Connected) {
    ImGui::SameLine();
    ImGui::Text("| Endpoint: %s:%u", client.connected_host().c_str(), client.connected_port());

    ImGui::SameLine();
    ImGui::Text("| Ping: %.2f ms", client.ping_ms());

    ImGui::SameLine();
    if (ImGui::SmallButton("Send Ping")) {
      client.SendPing();
    }

    ImGui::SameLine();
    ImGui::Text("| Rate: %.1f pkts/s (Total: %llu pkts, %.1f KB)",
                client.packets_per_second(),
                static_cast<unsigned long long>(client.total_packets_received()),
                client.total_bytes_received() / 1024.0);
  } else if (state == ConnectionState::ConnectionError) {
    std::string err = client.last_error_message();
    if (!err.empty()) {
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "| %s", err.c_str());
    }
  }
}

void ConnectionVisualizer::RenderDiscoveredClientsTable(DiscoveryListener& listener, VisualizerClient& client) {
  std::vector<DiscoveredClient> discovered = listener.GetDiscoveredClients();

  if (ImGui::BeginTable("DiscoveredClientsTable", 8,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("App Name", ImGuiTableColumnFlags_WidthFixed, 90.0f);
    ImGui::TableSetupColumn("PID", ImGuiTableColumnFlags_WidthFixed, 60.0f);
    ImGui::TableSetupColumn("Host Address", ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableSetupColumn("Port", ImGuiTableColumnFlags_WidthFixed, 60.0f);
    ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthFixed, 80.0f);
    ImGui::TableSetupColumn("Entities", ImGuiTableColumnFlags_WidthFixed, 65.0f);
    ImGui::TableSetupColumn("Last Seen", ImGuiTableColumnFlags_WidthFixed, 85.0f);
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    if (discovered.empty()) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextDisabled("No active broadcasting clients discovered on port %u.", kDefaultDiscoveryPort);
    } else {
      for (size_t i = 0; i < discovered.size(); ++i) {
        const auto& item = discovered[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::Text("%s", item.app_name.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%u", item.pid);

        ImGui::TableSetColumnIndex(2);
        ImGui::Text("%s", item.address.ip().c_str());

        ImGui::TableSetColumnIndex(3);
        ImGui::Text("%u", item.tcp_port);

        ImGui::TableSetColumnIndex(4);
        ImGui::Text("%s", item.current_scene.c_str());

        ImGui::TableSetColumnIndex(5);
        ImGui::Text("%u", item.active_entities);

        ImGui::TableSetColumnIndex(6);
        if (item.is_stale) {
          ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.0f), "%.1fs ago", item.last_seen_seconds_ago);
        } else {
          ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.3f, 1.0f), "%.1fs ago", item.last_seen_seconds_ago);
        }

        ImGui::TableSetColumnIndex(7);
        bool is_current = (client.IsConnected() &&
                           client.connected_host() == item.address.ip() &&
                           client.connected_port() == item.tcp_port);
        if (is_current) {
          ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.3f, 1.0f), "ACTIVE SESSION");
        } else {
          if (ImGui::Button("Connect")) {
            client.Connect(item.address.ip(), item.tcp_port);
          }
        }

        ImGui::PopID();
      }
    }

    ImGui::EndTable();
  }

  if (ImGui::Button("Clear Inactive Hosts")) {
    listener.ClearClients();
  }
}

void ConnectionVisualizer::RenderManualConnectionForm(VisualizerClient& client) {
  ImGui::SetNextItemWidth(180.0f);
  ImGui::InputText("Host IP", host_input_buf_, sizeof(host_input_buf_));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(90.0f);
  ImGui::InputInt("Port", &port_input_);
  ImGui::SameLine();

  if (client.IsConnected()) {
    if (ImGui::Button("Disconnect")) {
      client.Disconnect();
    }
  } else {
    bool connecting = (client.state() == ConnectionState::Connecting);
    if (connecting) {
      ImGui::BeginDisabled();
    }
    if (ImGui::Button("Connect Manual")) {
      client.Connect(host_input_buf_, static_cast<uint16_t>(port_input_));
    }
    if (connecting) {
      ImGui::EndDisabled();
    }
  }
}

void ConnectionVisualizer::RenderTelemetryStream(VisualizerClient& client) {
  ImGui::Checkbox("Auto-scroll", &auto_scroll_);
  ImGui::SameLine();
  if (ImGui::Button("Clear Telemetry Log")) {
    telemetry_history_.clear();
  }

  if (ImGui::BeginTable("TelemetryStreamTable", 7,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                        ImVec2(0, 240))) {
    ImGui::TableSetupColumn("Seq", ImGuiTableColumnFlags_WidthFixed, 60.0f);
    ImGui::TableSetupColumn("Time (s)", ImGuiTableColumnFlags_WidthFixed, 75.0f);
    ImGui::TableSetupColumn("Frame", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("FPS", ImGuiTableColumnFlags_WidthFixed, 50.0f);
    ImGui::TableSetupColumn("Entities", ImGuiTableColumnFlags_WidthFixed, 65.0f);
    ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthFixed, 180.0f);
    ImGui::TableSetupColumn("Extra Data Preview", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    if (telemetry_history_.empty()) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextDisabled("No telemetry received yet. Connect to entt_dino to begin streaming.");
    } else {
      for (const auto& item : telemetry_history_) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Text("#%llu", static_cast<unsigned long long>(item.sequence_id));

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%.2f", item.elapsed_seconds);

        ImGui::TableSetColumnIndex(2);
        ImGui::Text("#%llu", static_cast<unsigned long long>(item.frame_number));

        ImGui::TableSetColumnIndex(3);
        ImGui::Text("%u", item.fps);

        ImGui::TableSetColumnIndex(4);
        ImGui::Text("%u", item.entity_count);

        ImGui::TableSetColumnIndex(5);
        ImGui::Text("%s", item.dummy_message.c_str());

        ImGui::TableSetColumnIndex(6);
        std::string extra_str = item.extra_debug_data.empty() ? "{}" : item.extra_debug_data.dump();
        ImGui::TextUnformatted(extra_str.c_str());
      }
    }

    if (auto_scroll_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
      ImGui::SetScrollHereY(1.0f);
    }

    ImGui::EndTable();
  }
}

}  // namespace omg::net
