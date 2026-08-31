/**
 * @file      entt_visualizer_main.cc
 * @brief     Standalone Dear ImGui visualizer application for EnTT
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include <SDL2/SDL.h>
#include <SDL2/SDL_events.h>
#include <SDL2/SDL_render.h>
#include <SDL2/SDL_video.h>
#include <spdlog/spdlog.h>

#include <iostream>
#include <memory>
#include <vector>

#include <entt/entity/registry.hpp>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>

#include "core/entity_visualizer.h"
#include "core/sparse_set_visualizer.h"
#include "core/system_graph.h"
#include "core/system_visualizer.h"
#include "net/connection_visualizer.h"
#include "net/discovery_listener.h"
#include "net/visualizer_client.h"
#include "sys/collide.h"
#include "sys/despawn.h"
#include "sys/move.h"
#include "sys/render.h"
#include "sys/score.h"
#include "sys/spawn.h"
#include "sys/state.h"
#include "sys/sync.h"

int main(int argc, char* argv[]) {
#ifdef _DEBUG
  spdlog::set_level(spdlog::level::debug);
#endif  // _DEBUG

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
    std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
    return 1;
  }

  SDL_Window* window = SDL_CreateWindow(
      "EnTT Visualizer",
      SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
      1280, 800,
      SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);

  if (!window) {
    std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
    SDL_Quit();
    return 1;
  }

  SDL_Renderer* renderer = SDL_CreateRenderer(
      window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

  if (!renderer) {
    std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  (void)io;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  ImGui::StyleColorsDark();

  ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer2_Init(renderer);

  // Initialize EnTT registry
  entt::registry registry;

  // Initialize System Graph
  omg::SystemGraph system_graph;
  std::vector<std::unique_ptr<omg::BaseSystem>> systems;
  systems.push_back(std::make_unique<systems::Score>());
  systems.push_back(std::make_unique<systems::Spawn>());
  systems.push_back(std::make_unique<systems::Despawn>());
  systems.push_back(std::make_unique<systems::Move>());
  systems.push_back(std::make_unique<systems::Collide>());
  systems.push_back(std::make_unique<systems::State>());
  systems.push_back(std::make_unique<systems::Sync>());
  systems.push_back(std::make_unique<systems::Render>(nullptr));
  system_graph.BuildGraph(systems);

  // Network Discovery & Client
  omg::net::DiscoveryListener discovery_listener;
  discovery_listener.Start(omg::net::kDefaultDiscoveryPort);

  omg::net::VisualizerClient visualizer_client;
  omg::net::ConnectionVisualizer connection_visualizer;

  // Visualizers
  omg::SparseSetVisualizer sparse_set_visualizer;
  omg::EntityVisualizer entity_visualizer;
  omg::SystemVisualizer system_visualizer;

  bool show_connection_window = true;
  bool show_sparse_set_window = false;
  bool show_entity_inspector_window = false;
  bool show_system_order_window = false;

  bool running = true;
  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL2_ProcessEvent(&event);
      if (event.type == SDL_QUIT) {
        running = false;
      }
      if (event.type == SDL_WINDOWEVENT &&
          event.window.event == SDL_WINDOWEVENT_CLOSE &&
          event.window.windowID == SDL_GetWindowID(window)) {
        running = false;
      }
    }

    // Start ImGui frame
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    // Main Control Bar
    if (ImGui::BeginMainMenuBar()) {
      if (ImGui::BeginMenu("Windows")) {
        ImGui::MenuItem("Network Connection", nullptr, &show_connection_window);
        ImGui::MenuItem("Sparse Set Visualizer", nullptr, &show_sparse_set_window);
        ImGui::MenuItem("Entity Inspector", nullptr, &show_entity_inspector_window);
        ImGui::MenuItem("System Execution Order", nullptr, &show_system_order_window);
        ImGui::EndMenu();
      }

      ImGui::EndMainMenuBar();
    }

    // Render Windows
    if (show_connection_window) {
      connection_visualizer.Render(discovery_listener, visualizer_client, &show_connection_window);
    }
    if (show_sparse_set_window) {
      sparse_set_visualizer.Render(registry, &show_sparse_set_window);
    }
    if (show_entity_inspector_window) {
      entity_visualizer.Render(registry, &show_entity_inspector_window);
    }
    if (show_system_order_window) {
      system_visualizer.Render(system_graph, &show_system_order_window);
    }

    // Rendering
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer, 28, 28, 36, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
  }

  // Stop networking
  visualizer_client.Disconnect();
  discovery_listener.Stop();

  // Cleanup
  ImGui_ImplSDLRenderer2_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();

  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();

  return 0;
}
