/**
 * @file      game.cc
 * @brief     Game logic and event loop
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2025-09-15
 * @copyright Copyright © 2025 Tobias Backer Dirks
 */

#include "core/game.h"

#include <SDL2/SDL_events.h>
#include <SDL2/SDL_pixels.h>
#include <SDL2/SDL_render.h>
#include <SDL2/SDL_timer.h>

#include <memory>

#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>

#include "core/res_manager.h"
#include "core/scene_manager.h"
#include "core/window.h"
#include "scenes/closing_credits.h"
#include "scenes/dinosaur.h"
#include "scenes/opening_credits.h"

omg::Game::Game(const int kWindowWidth, const int kWindowHeight)
    : over_ {false},
      fps_ {0},
      window_ {"entt_dino", kWindowWidth, kWindowHeight},
      scene_manager_ {this} {
  // Ensure resources are loaded before any scene is initialized
  res_manager_.Init(window_.renderer());

  // Start network server for external visualizer profiler connections
  game_server_.Start(omg::net::kDefaultServerPort, omg::net::kDefaultDiscoveryPort);

  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  (void)io;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  ImGui::StyleColorsDark();

  ImGui_ImplSDL2_InitForSDLRenderer(window_.window(), window_.renderer());
  ImGui_ImplSDLRenderer2_Init(window_.renderer());
}

omg::Game::~Game() {
  game_server_.Stop();
  ImGui_ImplSDLRenderer2_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();
}

uint32_t omg::Game::fps() { return fps_; }

omg::ResourceManager& omg::Game::res_manager() { return res_manager_; }

omg::SceneManager& omg::Game::scene_manager() { return scene_manager_; }

omg::Window& omg::Game::window() { return window_; }

omg::net::GameServer& omg::Game::game_server() { return game_server_; }

void omg::Game::Run() {
  constexpr double kMSPerUpdate {1000.0 / kUpdatesPerSecond_};
  double previous_time = SDL_GetTicks();  // Casting to double
  double accumulator = 0.0;
  uint32_t frame_count_ = 0;
  double fps_interval_ = 0.0;

  scene_manager_.AddScene(std::make_unique<scenes::OpeningCredits>());
  scene_manager_.AddScene(std::make_unique<scenes::ClosingCredits>());
  scene_manager_.AddScene(std::make_unique<scenes::Dinosaur>());
  scene_manager_.SetCurrentScene("opening_credits");

  while (!over_) {
    // Update only once per kMSPerUpdate
    const double kCurrentTime = SDL_GetTicks();  // Casting to double
    const double kFrameTime = kCurrentTime - previous_time;
    previous_time = kCurrentTime;
    accumulator += kFrameTime;

    auto scene = scene_manager_.current_scene();

    // HandleEvents as often as possible
    scene->HandleEvents();

    while (accumulator >= kMSPerUpdate) {
      scene->Update(kMSPerUpdate);
      accumulator -= kMSPerUpdate;
    }

    // Publish telemetry to connected visualizer profilers via lock-free outbox
    game_server_.PublishTelemetry(
        frame_count_, kCurrentTime / 1000.0, fps_,
        0, scene ? scene->name() : "None",
        "EnTT Dino Simulation Heartbeat");

    // Render as often as possible
    scene->Render(kFrameTime);

    fps_interval_ += kFrameTime;
    frame_count_++;

    // Frame rate counter (updates every 250ms)
    if (fps_interval_ > 250.0) {
      fps_ = frame_count_ / (fps_interval_ / 1000);
      frame_count_ = 0;
      fps_interval_ = 0.0;
    }
  }
}

void omg::Game::Quit() { over_ = true; }
