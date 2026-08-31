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

#include "comp/game/dark.h"
#include "comp/game/highscore.h"
#include "comp/game/score.h"
#include "comp/game/speed.h"
#include "comp/game/state.h"
#include "comp/graphics/animation.h"
#include "comp/graphics/bounds.h"
#include "comp/graphics/sprite.h"
#include "comp/graphics/transform.h"
#include "comp/identifiers/cloud.h"
#include "comp/identifiers/dino.h"
#include "comp/identifiers/enemy.h"
#include "comp/identifiers/floor.h"
#include "comp/identifiers/moon.h"
#include "comp/identifiers/star.h"
#include "comp/physics/collider.h"
#include "comp/physics/gravity.h"
#include "comp/physics/rigid_body.h"
#include "comp/physics/transform.h"
#include "core/entity_visualizer.h"
#include "core/sparse_set_visualizer.h"
#include "core/system_graph.h"
#include "core/system_visualizer.h"
#include "sys/collide.h"
#include "sys/despawn.h"
#include "sys/move.h"
#include "sys/render.h"
#include "sys/score.h"
#include "sys/spawn.h"
#include "sys/state.h"
#include "sys/sync.h"

namespace {

void PopulateSampleRegistry(entt::registry& registry) {
  // 1. Dino entity
  auto dino = registry.create();
  registry.emplace<components::identifiers::Dino>(dino);
  registry.emplace<components::physics::Transform>(dino, SDL_Rect{64, 192, 44, 47});
  registry.emplace<components::physics::RigidBody>(dino, vf2d{0.0, 0.0}, vf2d{0.0, 0.0});
  registry.emplace<components::physics::Collider>(dino, SDL_Rect{64, 192, 44, 47});
  registry.emplace<components::physics::Gravity>(dino, vf2d{0.0, 980.0});
  registry.emplace<components::graphics::Transform>(dino, SDL_Rect{64, 192, 44, 47});
  registry.emplace<components::graphics::Bounds>(dino, SDL_Rect{64, 192, 44, 47});

  // 2. Floor tiles
  for (int i = 0; i < 3; ++i) {
    auto floor = registry.create();
    registry.emplace<components::identifiers::Floor>(floor);
    registry.emplace<components::physics::Transform>(floor, SDL_Rect{i * 600, 200, 600, 16});
    registry.emplace<components::physics::Collider>(floor, SDL_Rect{i * 600, 200, 600, 16});
    registry.emplace<components::graphics::Transform>(floor, SDL_Rect{i * 600, 200, 600, 16});
  }

  // 3. Enemy obstacles
  auto enemy1 = registry.create();
  registry.emplace<components::identifiers::Enemy>(enemy1);
  registry.emplace<components::physics::Transform>(enemy1, SDL_Rect{850, 200, 17, 35});
  registry.emplace<components::physics::Collider>(enemy1, SDL_Rect{850, 200, 17, 35});
  registry.emplace<components::graphics::Transform>(enemy1, SDL_Rect{850, 200, 17, 35});

  auto enemy2 = registry.create();
  registry.emplace<components::identifiers::Enemy>(enemy2);
  registry.emplace<components::physics::Transform>(enemy2, SDL_Rect{1200, 200, 34, 35});
  registry.emplace<components::physics::Collider>(enemy2, SDL_Rect{1200, 200, 34, 35});
  registry.emplace<components::graphics::Transform>(enemy2, SDL_Rect{1200, 200, 34, 35});

  // 4. Background scenery
  for (int i = 0; i < 2; ++i) {
    auto cloud = registry.create();
    registry.emplace<components::identifiers::Cloud>(cloud);
    registry.emplace<components::physics::Transform>(cloud, SDL_Rect{200 + i * 400, 60 + i * 20, 46, 13});
    registry.emplace<components::graphics::Transform>(cloud, SDL_Rect{200 + i * 400, 60 + i * 20, 46, 13});
  }

  auto star = registry.create();
  registry.emplace<components::identifiers::Star>(star);
  registry.emplace<components::physics::Transform>(star, SDL_Rect{500, 40, 9, 9});
  registry.emplace<components::graphics::Transform>(star, SDL_Rect{500, 40, 9, 9});

  auto moon = registry.create();
  registry.emplace<components::identifiers::Moon>(moon);
  registry.emplace<components::physics::Transform>(moon, SDL_Rect{750, 30, 20, 40});
  registry.emplace<components::graphics::Transform>(moon, SDL_Rect{750, 30, 20, 40});

  // 5. Game state entities
  auto state_ent = registry.create();
  registry.emplace<components::game::Score>(state_ent, 250u);
  registry.emplace<components::game::Highscore>(state_ent, 1000u);
  registry.emplace<components::game::Speed>(state_ent, 6.0);
  registry.emplace<components::game::State>(state_ent, "running");
}

}  // namespace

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

  // Initialize EnTT registry and populate initial simulation state
  entt::registry registry;
  PopulateSampleRegistry(registry);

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

  // Visualizers
  omg::SparseSetVisualizer sparse_set_visualizer;
  omg::EntityVisualizer entity_visualizer;
  omg::SystemVisualizer system_visualizer;

  bool show_sparse_set_window = true;
  bool show_entity_inspector_window = true;
  bool show_system_order_window = true;
  bool show_demo_window = false;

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
        ImGui::MenuItem("Sparse Set Visualizer", nullptr, &show_sparse_set_window);
        ImGui::MenuItem("Entity Inspector", nullptr, &show_entity_inspector_window);
        ImGui::MenuItem("System Execution Order", nullptr, &show_system_order_window);
        ImGui::Separator();
        ImGui::MenuItem("Dear ImGui Demo", nullptr, &show_demo_window);
        ImGui::EndMenu();
      }

      if (ImGui::BeginMenu("Entity Simulation Controls")) {
        if (ImGui::MenuItem("Spawn Enemy Obstacle")) {
          auto enemy = registry.create();
          registry.emplace<components::identifiers::Enemy>(enemy);
          registry.emplace<components::physics::Transform>(enemy, SDL_Rect{900, 200, 17, 35});
          registry.emplace<components::physics::Collider>(enemy, SDL_Rect{900, 200, 17, 35});
          registry.emplace<components::graphics::Transform>(enemy, SDL_Rect{900, 200, 17, 35});
        }
        if (ImGui::MenuItem("Spawn Background Cloud")) {
          auto cloud = registry.create();
          registry.emplace<components::identifiers::Cloud>(cloud);
          registry.emplace<components::physics::Transform>(cloud, SDL_Rect{300, 50, 46, 13});
          registry.emplace<components::graphics::Transform>(cloud, SDL_Rect{300, 50, 46, 13});
        }
        if (ImGui::MenuItem("Despawn Oldest Enemy")) {
          auto view = registry.view<components::identifiers::Enemy>();
          if (!view.empty()) {
            registry.destroy(*view.begin());
          }
        }
        if (ImGui::MenuItem("Reset / Repopulate Simulation")) {
          registry.clear();
          PopulateSampleRegistry(registry);
        }
        ImGui::EndMenu();
      }

      ImGui::EndMainMenuBar();
    }

    // Render Windows
    if (show_sparse_set_window) {
      sparse_set_visualizer.Render(registry, &show_sparse_set_window);
    }
    if (show_entity_inspector_window) {
      entity_visualizer.Render(registry, &show_entity_inspector_window);
    }
    if (show_system_order_window) {
      system_visualizer.Render(system_graph, &show_system_order_window);
    }
    if (show_demo_window) {
      ImGui::ShowDemoWindow(&show_demo_window);
    }

    // Rendering
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer, 28, 28, 36, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
  }

  // Cleanup
  ImGui_ImplSDLRenderer2_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();

  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();

  return 0;
}
