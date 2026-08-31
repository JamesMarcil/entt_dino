/**
 * @file      component_inspector.cc
 * @brief     Implementation of read-only component inspector for Dear ImGui
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#include "core/component_inspector.h"

#include <imgui.h>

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

namespace {

void RenderPhysicsTransform(const components::physics::Transform& transform) {
  ImGui::Text("position: { x: %d, y: %d, w: %d, h: %d }",
              transform.position.x, transform.position.y,
              transform.position.w, transform.position.h);
}

void RenderGraphicsTransform(const components::graphics::Transform& transform) {
  ImGui::Text("position: { x: %d, y: %d, w: %d, h: %d }",
              transform.position.x, transform.position.y,
              transform.position.w, transform.position.h);
}

void RenderRigidBody(const components::physics::RigidBody& rb) {
  ImGui::Text("velocity:     (%.2f, %.2f)", rb.velocity.x, rb.velocity.y);
  ImGui::Text("acceleration: (%.2f, %.2f)", rb.acceleration.x, rb.acceleration.y);
}

void RenderCollider(const components::physics::Collider& collider) {
  ImGui::Text("box: { x: %d, y: %d, w: %d, h: %d }",
              collider.box.x, collider.box.y,
              collider.box.w, collider.box.h);
}

void RenderGravity(const components::physics::Gravity& gravity) {
  ImGui::Text("force: (%.2f, %.2f)", gravity.force.x, gravity.force.y);
}

void RenderSprite(const components::graphics::Sprite& sprite) {
  ImGui::Text("sheet texture: %p", static_cast<const void*>(sprite.sheet));
  ImGui::Text("clip: { x: %d, y: %d, w: %d, h: %d }",
              sprite.clip.x, sprite.clip.y,
              sprite.clip.w, sprite.clip.h);
}

void RenderAnimation(const components::graphics::Animation& anim) {
  ImGui::Text("current_frame:  %zu / %zu", anim.current_frame + 1, anim.frames.size());
  ImGui::Text("elapsed time:   %u ms / %u ms", anim.elapsed, anim.frame_duration);
}

void RenderBounds(const components::graphics::Bounds& bounds) {
  ImGui::Text("position: { x: %d, y: %d, w: %d, h: %d }",
              bounds.position.x, bounds.position.y,
              bounds.position.w, bounds.position.h);
}

void RenderScore(const components::game::Score& score) {
  ImGui::Text("value: %u", score.value);
}

void RenderHighscore(const components::game::Highscore& highscore) {
  ImGui::Text("value: %u", highscore.value);
}

void RenderSpeed(const components::game::Speed& speed) {
  ImGui::Text("value: %.2f", speed.value);
}

void RenderState(const components::game::State& state) {
  ImGui::Text("value: \"%s\"", state.value.c_str());
}

void RenderTagComponent() {
  ImGui::TextDisabled("(Tag component — no data payload)");
}

}  // namespace

void omg::ComponentInspector::RenderComponent(const entt::registry& registry,
                                             entt::entity entity,
                                             entt::id_type type_id) {
  // Identifiers (Tags)
  if (type_id == entt::type_id<components::identifiers::Dino>().hash()) {
    RenderTagComponent();
  } else if (type_id == entt::type_id<components::identifiers::Enemy>().hash()) {
    RenderTagComponent();
  } else if (type_id == entt::type_id<components::identifiers::Floor>().hash()) {
    RenderTagComponent();
  } else if (type_id == entt::type_id<components::identifiers::Cloud>().hash()) {
    RenderTagComponent();
  } else if (type_id == entt::type_id<components::identifiers::Moon>().hash()) {
    RenderTagComponent();
  } else if (type_id == entt::type_id<components::identifiers::Star>().hash()) {
    RenderTagComponent();
  } else if (type_id == entt::type_id<components::game::Dark>().hash()) {
    RenderTagComponent();
  }
  // Physics
  else if (type_id == entt::type_id<components::physics::Transform>().hash()) {
    if (const auto* comp = registry.try_get<components::physics::Transform>(entity)) {
      RenderPhysicsTransform(*comp);
    }
  } else if (type_id == entt::type_id<components::physics::RigidBody>().hash()) {
    if (const auto* comp = registry.try_get<components::physics::RigidBody>(entity)) {
      RenderRigidBody(*comp);
    }
  } else if (type_id == entt::type_id<components::physics::Collider>().hash()) {
    if (const auto* comp = registry.try_get<components::physics::Collider>(entity)) {
      RenderCollider(*comp);
    }
  } else if (type_id == entt::type_id<components::physics::Gravity>().hash()) {
    if (const auto* comp = registry.try_get<components::physics::Gravity>(entity)) {
      RenderGravity(*comp);
    }
  }
  // Graphics
  else if (type_id == entt::type_id<components::graphics::Transform>().hash()) {
    if (const auto* comp = registry.try_get<components::graphics::Transform>(entity)) {
      RenderGraphicsTransform(*comp);
    }
  } else if (type_id == entt::type_id<components::graphics::Sprite>().hash()) {
    if (const auto* comp = registry.try_get<components::graphics::Sprite>(entity)) {
      RenderSprite(*comp);
    }
  } else if (type_id == entt::type_id<components::graphics::Animation>().hash()) {
    if (const auto* comp = registry.try_get<components::graphics::Animation>(entity)) {
      RenderAnimation(*comp);
    }
  } else if (type_id == entt::type_id<components::graphics::Bounds>().hash()) {
    if (const auto* comp = registry.try_get<components::graphics::Bounds>(entity)) {
      RenderBounds(*comp);
    }
  }
  // Game
  else if (type_id == entt::type_id<components::game::Score>().hash()) {
    if (const auto* comp = registry.try_get<components::game::Score>(entity)) {
      RenderScore(*comp);
    }
  } else if (type_id == entt::type_id<components::game::Highscore>().hash()) {
    if (const auto* comp = registry.try_get<components::game::Highscore>(entity)) {
      RenderHighscore(*comp);
    }
  } else if (type_id == entt::type_id<components::game::Speed>().hash()) {
    if (const auto* comp = registry.try_get<components::game::Speed>(entity)) {
      RenderSpeed(*comp);
    }
  } else if (type_id == entt::type_id<components::game::State>().hash()) {
    if (const auto* comp = registry.try_get<components::game::State>(entity)) {
      RenderState(*comp);
    }
  }
  // Fallback
  else {
    ImGui::TextDisabled("(Opaque component data)");
  }
}
