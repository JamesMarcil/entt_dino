/**
 * @file      context_introspector.cc
 * @brief     Type-safe introspector for EnTT context variables implementation
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-09-01
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/context_introspector.h"

#include <iomanip>
#include <sstream>

#include "comp/game/dark.h"
#include "comp/game/highscore.h"
#include "comp/game/score.h"
#include "comp/game/speed.h"
#include "comp/game/state.h"
#include "comp/graphics/bounds.h"

namespace omg {

namespace {

std::string FormatHex(uint32_t val) {
  std::ostringstream ss;
  ss << "0x" << std::uppercase << std::setfill('0') << std::setw(8) << std::hex << val;
  return ss.str();
}

std::vector<ContextTypeDescriptor> BuildDescriptors() {
  std::vector<ContextTypeDescriptor> descriptors;

  // 1. Score
  {
    ContextTypeDescriptor d;
    d.type_id = static_cast<uint32_t>(entt::type_id<components::game::Score>().hash());
    d.type_name = "components::game::Score";
    d.variable_name = "Score";
    d.category = "Game";
    d.value_type = "uint32_t";
    d.memory_size_bytes = sizeof(components::game::Score);
    d.inspect_fn = [](const entt::registry& reg, uint64_t frame, net::ContextVariableDto& out) {
      out.type_id = static_cast<uint32_t>(entt::type_id<components::game::Score>().hash());
      out.type_name = "components::game::Score";
      out.variable_name = "Score";
      out.category = "Game";
      out.value_type = "uint32_t";
      out.memory_size_bytes = sizeof(components::game::Score);
      out.last_modified_frame = frame;

      const auto* ptr = reg.ctx().find<components::game::Score>();
      if (ptr) {
        out.is_present = true;
        out.value_string = std::to_string(ptr->value) + " (" + FormatHex(ptr->value) + ")";
        out.value_json = nlohmann::json{{"value", ptr->value}, {"hex", FormatHex(ptr->value)}};
      } else {
        out.is_present = false;
        out.value_string = "(not in ctx)";
        out.value_json = nullptr;
      }
      return out.is_present;
    };
    descriptors.push_back(std::move(d));
  }

  // 2. Highscore
  {
    ContextTypeDescriptor d;
    d.type_id = static_cast<uint32_t>(entt::type_id<components::game::Highscore>().hash());
    d.type_name = "components::game::Highscore";
    d.variable_name = "Highscore";
    d.category = "Game";
    d.value_type = "uint32_t";
    d.memory_size_bytes = sizeof(components::game::Highscore);
    d.inspect_fn = [](const entt::registry& reg, uint64_t frame, net::ContextVariableDto& out) {
      out.type_id = static_cast<uint32_t>(entt::type_id<components::game::Highscore>().hash());
      out.type_name = "components::game::Highscore";
      out.variable_name = "Highscore";
      out.category = "Game";
      out.value_type = "uint32_t";
      out.memory_size_bytes = sizeof(components::game::Highscore);
      out.last_modified_frame = frame;

      const auto* ptr = reg.ctx().find<components::game::Highscore>();
      if (ptr) {
        out.is_present = true;
        out.value_string = std::to_string(ptr->value) + " (" + FormatHex(ptr->value) + ")";
        out.value_json = nlohmann::json{{"value", ptr->value}, {"hex", FormatHex(ptr->value)}};
      } else {
        out.is_present = false;
        out.value_string = "(not in ctx)";
        out.value_json = nullptr;
      }
      return out.is_present;
    };
    descriptors.push_back(std::move(d));
  }

  // 3. Speed
  {
    ContextTypeDescriptor d;
    d.type_id = static_cast<uint32_t>(entt::type_id<components::game::Speed>().hash());
    d.type_name = "components::game::Speed";
    d.variable_name = "Speed";
    d.category = "Game";
    d.value_type = "double";
    d.memory_size_bytes = sizeof(components::game::Speed);
    d.inspect_fn = [](const entt::registry& reg, uint64_t frame, net::ContextVariableDto& out) {
      out.type_id = static_cast<uint32_t>(entt::type_id<components::game::Speed>().hash());
      out.type_name = "components::game::Speed";
      out.variable_name = "Speed";
      out.category = "Game";
      out.value_type = "double";
      out.memory_size_bytes = sizeof(components::game::Speed);
      out.last_modified_frame = frame;

      const auto* ptr = reg.ctx().find<components::game::Speed>();
      if (ptr) {
        out.is_present = true;
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(3) << ptr->value;
        out.value_string = ss.str();
        out.value_json = nlohmann::json{{"value", ptr->value}};
      } else {
        out.is_present = false;
        out.value_string = "(not in ctx)";
        out.value_json = nullptr;
      }
      return out.is_present;
    };
    descriptors.push_back(std::move(d));
  }

  // 4. State
  {
    ContextTypeDescriptor d;
    d.type_id = static_cast<uint32_t>(entt::type_id<components::game::State>().hash());
    d.type_name = "components::game::State";
    d.variable_name = "State";
    d.category = "Game";
    d.value_type = "std::string";
    d.memory_size_bytes = sizeof(components::game::State);
    d.inspect_fn = [](const entt::registry& reg, uint64_t frame, net::ContextVariableDto& out) {
      out.type_id = static_cast<uint32_t>(entt::type_id<components::game::State>().hash());
      out.type_name = "components::game::State";
      out.variable_name = "State";
      out.category = "Game";
      out.value_type = "std::string";
      out.memory_size_bytes = sizeof(components::game::State);
      out.last_modified_frame = frame;

      const auto* ptr = reg.ctx().find<components::game::State>();
      if (ptr) {
        out.is_present = true;
        out.value_string = "\"" + ptr->value + "\"";
        out.value_json = nlohmann::json{{"value", ptr->value}};
      } else {
        out.is_present = false;
        out.value_string = "(not in ctx)";
        out.value_json = nullptr;
      }
      return out.is_present;
    };
    descriptors.push_back(std::move(d));
  }

  // 5. Dark (Day/Night tag)
  {
    ContextTypeDescriptor d;
    d.type_id = static_cast<uint32_t>(entt::type_id<components::game::Dark>().hash());
    d.type_name = "components::game::Dark";
    d.variable_name = "Dark";
    d.category = "Game";
    d.value_type = "bool (tag)";
    d.memory_size_bytes = sizeof(components::game::Dark);
    d.inspect_fn = [](const entt::registry& reg, uint64_t frame, net::ContextVariableDto& out) {
      out.type_id = static_cast<uint32_t>(entt::type_id<components::game::Dark>().hash());
      out.type_name = "components::game::Dark";
      out.variable_name = "Dark";
      out.category = "Game";
      out.value_type = "bool (tag)";
      out.memory_size_bytes = sizeof(components::game::Dark);
      out.last_modified_frame = frame;

      bool contains = reg.ctx().contains<components::game::Dark>();
      out.is_present = contains;
      out.value_string = contains ? "true (Night theme)" : "false (Day theme)";
      out.value_json = nlohmann::json{{"is_dark", contains}};
      return out.is_present;
    };
    descriptors.push_back(std::move(d));
  }

  // 6. Bounds
  {
    ContextTypeDescriptor d;
    d.type_id = static_cast<uint32_t>(entt::type_id<components::graphics::Bounds>().hash());
    d.type_name = "components::graphics::Bounds";
    d.variable_name = "Bounds";
    d.category = "Graphics";
    d.value_type = "SDL_Rect";
    d.memory_size_bytes = sizeof(components::graphics::Bounds);
    d.inspect_fn = [](const entt::registry& reg, uint64_t frame, net::ContextVariableDto& out) {
      out.type_id = static_cast<uint32_t>(entt::type_id<components::graphics::Bounds>().hash());
      out.type_name = "components::graphics::Bounds";
      out.variable_name = "Bounds";
      out.category = "Graphics";
      out.value_type = "SDL_Rect";
      out.memory_size_bytes = sizeof(components::graphics::Bounds);
      out.last_modified_frame = frame;

      const auto* ptr = reg.ctx().find<components::graphics::Bounds>();
      if (ptr) {
        out.is_present = true;
        std::ostringstream ss;
        ss << "{ x: " << ptr->position.x << ", y: " << ptr->position.y
           << ", w: " << ptr->position.w << ", h: " << ptr->position.h << " }";
        out.value_string = ss.str();
        out.value_json = nlohmann::json{
            {"x", ptr->position.x},
            {"y", ptr->position.y},
            {"w", ptr->position.w},
            {"h", ptr->position.h}};
      } else {
        out.is_present = false;
        out.value_string = "(not in ctx)";
        out.value_json = nullptr;
      }
      return out.is_present;
    };
    descriptors.push_back(std::move(d));
  }

  return descriptors;
}

}  // namespace

const std::vector<ContextTypeDescriptor>& ContextIntrospector::GetRegisteredDescriptors() {
  static const std::vector<ContextTypeDescriptor> kDescriptors = BuildDescriptors();
  return kDescriptors;
}

std::vector<net::ContextVariableDto> ContextIntrospector::ExtractAll(
    const entt::registry& registry, uint64_t frame_number) {
  const auto& descriptors = GetRegisteredDescriptors();
  std::vector<net::ContextVariableDto> result;
  result.reserve(descriptors.size());

  for (const auto& desc : descriptors) {
    net::ContextVariableDto dto;
    desc.inspect_fn(registry, frame_number, dto);
    result.push_back(std::move(dto));
  }
  return result;
}

}  // namespace omg
