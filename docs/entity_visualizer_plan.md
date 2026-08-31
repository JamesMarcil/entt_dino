# Implementation Plan: ImGui Visualization of EnTT Entities & Components

## 1. Overview & Objectives

This document specifies the architecture, data sourcing, UI/UX specification, and step-by-step atomic implementation plan for creating an interactive, read-only **Dear ImGui visualizer for EnTT entities and their attached components** within `entt_dino`.

### Key Objectives
1. **Direct EnTT Storage Introspection (No `entt::meta`)**: Inspect alive entities and attached components directly from `entt::registry` using EnTT 3.16's built-in sparse sets (`registry.storage()`, `storage.contains()`, `storage.info()`) and `entt::type_info` with a type-safe static visitor pattern, completely avoiding `entt::meta` runtime reflection overhead and boilerplate.
2. **Dedicated Read-Only Window**: Implement a standalone ImGui window titled `"Entity Inspector"` open by default alongside `"System Execution Order"`, with an independent close button and toggle.
3. **Hierarchical Expandable Visualization**:
   - List all alive entities with human-readable identification badges (e.g. `[Dino]`, `[Enemy]`, `[Floor]`, `[Cloud]`).
   - Provide expandable toggle nodes (`ImGui::TreeNode`) for each entity to reveal all attached components using fully qualified names (e.g. `components::physics::Transform`).
   - Display all component member values (e.g. position, velocity, frames, bounding boxes) in a clean, read-only format.
4. **Strict Entity & Component Focus**: Focus exclusively on alive entities and attached components (global context variables via `registry.ctx()` are deferred to a dedicated future visualizer).
5. **Interactive Filtering & Search**: Support real-time filtering of entities by Entity ID, tag name, or attached component type name.
6. **Atomic & Incremental Execution**: Divide work into self-contained, individually compilable commits where the application compiles and runs cleanly at every stage.

---

## 2. Technical Architecture & EnTT Built-in Integration

```mermaid
flowchart TD
    subgraph Registry["entt::registry"]
        ES["Entity Storage: basic_sparse_set&lt;entity&gt;"]
        SP["Component Pools: dense_map&lt;id_type, basic_sparse_set&gt;"]
    end

    subgraph Introspection["omg::EntityIntrospector"]
        EIter["Iterate Alive Entities\n(registry.view&lt;entt::entity&gt;())"]
        TagCheck["Identify Entity Tag\n(Dino, Enemy, Floor, Cloud, Moon, Star)"]
        PoolScan["Scan Attached Pools\n(storage.contains(entity))"]
    end

    subgraph Formatting["omg::ComponentInspector"]
        CompVisitor["Type-Safe Component Visitor Map"]
        FmtVals["Format Struct Members Read-Only\n(SDL_Rect, vf2d, scalars, strings)"]
    end

    subgraph UI["omg::EntityVisualizer (Dear ImGui)"]
        Filter["Search Filter & Summary Bar"]
        EntityNodes["Collapsible Entity Tree Nodes"]
        CompNodes["Component Details & Property Rows"]
    end

    Registry --> Introspection
    Introspection --> UI
    Formatting --> UI
```

### 2.1 Entity Enumeration & Lifecycle Tracking
- **Alive Entities**: Queried via `registry.view<entt::entity>()` or `registry.storage<entt::entity>()`.
- **Entity Identification**:
  - `entt::to_integral(entity)`: Integral identifier for display and ImGui ID scoping.
  - `entt::to_version(entity)`: Entity generation/version to distinguish recycled entity slots.
  - `registry.valid(entity)`: Guarantees that only valid, active entities are rendered.
- **Friendly Entity Naming**:
  The introspector inspects tag components to assign a semantic role to each entity:
  - `components::identifiers::Dino` $\rightarrow$ `"Dino"`
  - `components::identifiers::Enemy` $\rightarrow$ `"Enemy"`
  - `components::identifiers::Floor` $\rightarrow$ `"Floor"`
  - `components::identifiers::Cloud` $\rightarrow$ `"Cloud"`
  - `components::identifiers::Moon` $\rightarrow$ `"Moon"`
  - `components::identifiers::Star` $\rightarrow$ `"Star"`
  - Entities without tag components $\rightarrow$ `"Entity #<ID>"`

### 2.2 Component Discovery via EnTT Storage Iteration (No `entt::meta`)
EnTT stores each component type in a type-erased `basic_sparse_set` pool:
- `registry.storage()` provides an iterable range of `std::pair<entt::id_type, basic_sparse_set&>`.
- For each entity $E$, calling `storage.contains(E)` determines if that component is attached.
- `storage.info().name()` provides the fully-qualified C++ type name (e.g. `components::physics::Transform`).
- `storage.info().hash()` provides the unique type ID for fast dispatching.

> [!NOTE]
> This architecture intentionally uses direct storage pool iteration and `entt::type_info` rather than `entt::meta`. This keeps component structs in `src/comp/` as clean plain-old-data (POD) types and avoids runtime reflection registration overhead.

### 2.3 Read-Only Component Property Formatting
To render component internal fields without modifying game state, a type-safe component visitor (`ComponentInspector`) registers render delegates for all project component types:
- **Physics**: `components::physics::Transform`, `RigidBody`, `Collider`, `Gravity`
- **Graphics**: `components::graphics::Transform`, `Sprite`, `Animation`, `Bounds`
- **Game State**: `components::game::Score`, `Highscore`, `Speed`, `State`, `Dark`
- **Identifiers**: `components::identifiers::Dino`, `Enemy`, `Floor`, `Cloud`, `Moon`, `Star` (displayed as `[Tag Component]`)
- **Fallback**: Any unregistered component is safely rendered with its fully qualified type name and storage presence.

---

## 3. Comprehensive Data Sources Mapping

Every UI field rendered in the visualizer is mapped to its exact C++ data source:

| UI Element | Display Format | C++ Data Type | Exact Source / Extraction Method |
| :--- | :--- | :--- | :--- |
| **Window Header Title** | Text Header | `const char*` | `"Entity Inspector"` in `ImGui::Begin()` |
| **Total Alive Entities** | Counter badge | `size_t` | `registry.storage<entt::entity>()->size()` or `view<entt::entity>().size_hint()` |
| **Total Component Pools**| Counter badge | `size_t` | `std::distance(registry.storage().begin(), registry.storage().end())` |
| **Entity Node Header** | Expandable Tree Node | `std::string` | `Entity #<ID> (v<ver>) [<Tag>] — <N> Components` |
| **Entity Integral ID** | Integer | `uint32_t` | `entt::to_integral(entity)` |
| **Entity Version** | Integer | `uint32_t` | `entt::to_version(entity)` |
| **Entity Tag Badge** | Styled Tag | `std::string_view` | Evaluated via `registry.all_of<components::identifiers::Tag>(entity)` |
| **Attached Component Count**| Integer badge | `size_t` | Count of `storage.contains(entity) == true` across all pools |
| **Component Name** | Monospace Header | `std::string_view` | Fully qualified name from `storage.info().name()` (e.g. `components::physics::Transform`) |
| **Component Type Hash** | Hex subtext | `entt::id_type` | `storage.info().hash()` |
| **Physics Transform** | Key-Value Table | `SDL_Rect` | `registry.get<components::physics::Transform>(e).position` (`x, y, w, h`) |
| **Graphics Transform** | Key-Value Table | `SDL_Rect` | `registry.get<components::graphics::Transform>(e).position` (`x, y, w, h`) |
| **Physics RigidBody** | Vectors `(x, y)` | `vf2d` | `registry.get<components::physics::RigidBody>(e).velocity`, `.acceleration` |
| **Physics Collider** | Box `(x, y, w, h)` | `SDL_Rect` | `registry.get<components::physics::Collider>(e).box` |
| **Physics Gravity** | Vector `(x, y)` | `vf2d` | `registry.get<components::physics::Gravity>(e).force` |
| **Graphics Sprite** | Rect + Pointer | `SDL_Rect`, `SDL_Texture*` | `registry.get<components::graphics::Sprite>(e).clip`, `.sheet` |
| **Graphics Animation** | Frame stats | `Animation` struct | `registry.get<components::graphics::Animation>(e)` (`current_frame`, `frames.size()`, `elapsed`, `frame_duration`) |
| **Graphics Bounds** | Rect `(x, y, w, h)` | `SDL_Rect` | `registry.get<components::graphics::Bounds>(e).position` |
| **Game Score / Highscore**| Scalar integer | `uint32_t` | `registry.get<components::game::Score>(e).value` |
| **Game Speed** | Floating point | `double` | `registry.get<components::game::Speed>(e).value` |
| **Game State** | String | `std::string` | `registry.get<components::game::State>(e).value` |
| **Tag Components** | Gray badge | `void` / empty struct | `"(Tag component — no data payload)"` |

---

## 4. UI / UX Design Specification & ASCII Mockup

```
+---------------------------------------------------------------------------------------------+
| Entity Inspector                                                                   [-] [x]  |
+---------------------------------------------------------------------------------------------+
| Alive Entities: 14   |   Storage Pools: 19   |   Filtered: 14 entities                      |
| [ Filter entities by ID, tag, or component: _____________________________ ]  [ Clear ]      |
| [X] Auto-expand all    [ Collapse all ]    Filter by Type: [ All Components           |v]   |
|=============================================================================================|
| ▼ Entity #0 (v1) [Dino] — 6 Components attached                                             |
|   |-- ▶ components::identifiers::Dino                [Tag Component]                        |
|   |-- ▼ components::physics::Transform                                                      |
|   |     position.x: 64         position.y: 192                                              |
|   |     position.w: 44         position.h: 47                                               |
|   |-- ▼ components::physics::RigidBody                                                      |
|   |     velocity:     (0.00, 0.00)                                                          |
|   |     acceleration: (0.00, 0.00)                                                          |
|   |-- ▼ components::physics::Collider                                                       |
|   |     box: { x: 5, y: 192, w: 33, h: 47 }                                                 |
|   |-- ▼ components::graphics::Sprite                                                        |
|   |     texture: 0x000001A84F2B0040   clip: { x: 1338, y: 2, w: 44, h: 47 }                |
|   `-- ▼ components::graphics::Animation                                                     |
|         current_frame: 1 / 2          elapsed: 48 ms / 120 ms                              |
|---------------------------------------------------------------------------------------------|
| ▶ Entity #1 (v1) [Floor] — 3 Components attached                                            |
|---------------------------------------------------------------------------------------------|
| ▼ Entity #2 (v2) [Enemy] — 5 Components attached                                            |
|   |-- ▶ components::identifiers::Enemy               [Tag Component]                        |
|   |-- ▼ components::physics::Transform                                                      |
|   |     position.x: 1180       position.y: 200                                              |
|   |     position.w: 17         position.h: 35                                               |
|   |-- ▼ components::physics::Collider                                                       |
|   |     box: { x: 1180, y: 200, w: 17, h: 35 }                                              |
|   |-- ▼ components::graphics::Transform                                                     |
|   |     position.x: 1180       position.y: 200                                              |
|   `-- ▼ components::graphics::Sprite                                                        |
|         texture: 0x000001A84F2B0040   clip: { x: 228, y: 2, w: 17, h: 35 }                 |
|---------------------------------------------------------------------------------------------|
| ▶ Entity #3 (v1) [Cloud] — 3 Components attached                                            |
| ▶ Entity #4 (v1) [Cloud] — 3 Components attached                                            |
| ▶ Entity #5 (v1) [Star]  — 3 Components attached                                            |
| ▶ Entity #6 (v1) [Moon]  — 3 Components attached                                            |
+---------------------------------------------------------------------------------------------+
```

### UI Interaction Rules
1. **Read-Only Guarantee**: All values are displayed with `ImGui::Text`, `ImGui::TextColored`, or `ImGui::Value`. No interactive edit fields (`InputText`, `DragInt`, `SliderFloat`) are used.
2. **Hierarchy**: Entity nodes (`ImGui::TreeNodeEx`) act as top-level headers. Inside an entity node, each component is displayed with its fully qualified name and an expandable tree node.
3. **Filtering**: Typing into the search bar dynamically filters entities by numeric ID, tag name (e.g. `Dino`), or attached component name (e.g. `components::physics::Transform`).
4. **Visual Styling**:
   - Entity IDs and tags use distinct color coding (e.g. Green for player `Dino`, Red for `Enemy`, Cyan for `Graphics`, Orange for `Physics`).
   - Component tags are cleanly distinguished from data-bearing components with a `[Tag Component]` badge.

---

## 5. Atomic & Incremental Implementation Plan (Commit-by-Commit)

Each commit represents an isolated, logically coherent change that compiles cleanly and passes all build verifications.

```mermaid
graph TD
    C1["Commit 1: Component Inspector & Formatters"] --> C2["Commit 2: Entity Introspection Engine"]
    C2 --> C3["Commit 3: ImGui Entity Visualizer Window"]
    C3 --> C4["Commit 4: Scene & Render Loop Integration"]
```

---

### Commit 1: Implement Component Value Inspector & Read-Only Formatters
* **Commit Message**: `feat(core): implement ComponentInspector for read-only ImGui component formatting`
* **Objective**: Create a modular registry/visitor that knows how to format the data members of every project component struct into Dear ImGui read-only text widgets using fully qualified names.
* **Files Affected**:
  - `src/core/component_inspector.h` (New)
  - `src/core/component_inspector.cc` (New)
* **Changes**:
  1. Define `omg::ComponentInspector` class.
  2. Implement formatters for:
     - `components::physics::Transform` (position `x, y, w, h`)
     - `components::physics::RigidBody` (velocity `x, y`, acceleration `x, y`)
     - `components::physics::Collider` (box `x, y, w, h`)
     - `components::physics::Gravity` (force `x, y`)
     - `components::graphics::Transform` (position `x, y, w, h`)
     - `components::graphics::Sprite` (clip rect, texture pointer address)
     - `components::graphics::Animation` (frame index, total frames, elapsed time, duration)
     - `components::graphics::Bounds` (position rect)
     - `components::game::Score`, `Highscore`, `Speed`, `State`, `Dark`
     - Tag components (`Dino`, `Enemy`, `Floor`, `Cloud`, `Moon`, `Star`)
  3. Provide fallback formatting for unknown component types (`[Opaque Component]`).
* **Verification**:
  - Run `cmake --build build --config Debug` to verify compilation.

---

### Commit 2: Implement Core Entity Introspection Engine
* **Commit Message**: `feat(core): implement EntityIntrospector for querying living entities and attached storage pools`
* **Objective**: Build the data aggregation layer that queries `entt::registry`, retrieves active entities, derives entity display names/tags, and gathers attached components from `registry.storage()`.
* **Files Affected**:
  - `src/core/entity_introspector.h` (New)
  - `src/core/entity_introspector.cc` (New)
* **Key Structures & Functions**:
  ```cpp
  struct AttachedComponentInfo {
    entt::id_type type_id;
    std::string_view type_name;  // Fully qualified (e.g. "components::physics::Transform")
    bool is_tag{false};
  };

  struct EntityInfo {
    entt::entity handle{entt::null};
    uint32_t id{0};
    uint32_t version{0};
    std::string tag_name;
    std::vector<AttachedComponentInfo> attached_components;
  };

  class EntityIntrospector {
   public:
    static std::vector<EntityInfo> InspectEntities(const entt::registry& registry);
    static std::string GetEntityTag(const entt::registry& registry, entt::entity entity);
    static size_t GetAliveEntityCount(const entt::registry& registry);
    static size_t GetStoragePoolCount(const entt::registry& registry);
  };
  ```
* **Verification**:
  - Run `cmake --build build --config Debug` to verify clean compilation.

---

### Commit 3: Implement `EntityVisualizer` Dear ImGui Window
* **Commit Message**: `feat(ui): implement EntityVisualizer window with expandable entity and component trees`
* **Objective**: Create the Dear ImGui visualization window that renders the entity tree, handles search/filtering, and uses `ComponentInspector` to render read-only properties.
* **Files Affected**:
  - `src/core/entity_visualizer.h` (New)
  - `src/core/entity_visualizer.cc` (New)
* **Key Features**:
  1. Window declaration: `void Render(const entt::registry& registry, bool* is_open = nullptr);`.
  2. Metric summary header (Alive entities, storage pools, match count).
  3. Search & filter bar with text input, clear button, and component type selector dropdown.
  4. Entity list rendering using `ImGui::TreeNodeEx`:
     - Entity label: `Entity #<ID> (v<ver>) [<Tag>] — <N> Components`.
     - Expand/collapse state controls ("Expand All" / "Collapse All").
  5. Component node rendering within each entity node:
     - Component header displaying the fully qualified component name.
     - Invocation of `ComponentInspector::RenderComponent(registry, entity, type_id)` for read-only property tables.
* **Verification**:
  - Run `cmake --build build --config Debug` to ensure all UI code compiles without errors or warnings.

---

### Commit 4: Integrate `EntityVisualizer` into `Dinosaur` Scene & Main Loop
* **Commit Message**: `feat(scenes): display Entity Inspector ImGui window in Dinosaur scene`
* **Objective**: Connect `EntityVisualizer` to the active `Dinosaur` scene with default visibility `true`, allowing users to view the entity hierarchy alongside existing visualizers.
* **Files Affected**:
  - `src/scenes/dinosaur.h` (Modify)
  - `src/scenes/dinosaur.cc` (Modify)
* **Changes**:
  1. Add `omg::EntityVisualizer entity_visualizer_;` and `bool show_entity_inspector_window_{true};` to `scenes::Dinosaur`.
  2. In `scenes::Dinosaur::Render()`, call `entity_visualizer_.Render(*entity_manager_.registry(), &show_entity_inspector_window_);`.
  3. Maintain clean separation between the 3 independent windows (`"Dear ImGui Demo"`, `"System Execution Order"`, `"Entity Inspector"`).
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `bin/Debug/entt_dino.exe`.
  - Verify that both the Dino entity, floor tiles, obstacles, clouds, and stars appear dynamically in the Entity Inspector as they spawn and despawn.
  - Verify expanding components displays accurate, live read-only values.

---

## 6. Verification & Quality Assurance Checklist

- [ ] **EnTT Direct Compliance**: Uses native `entt::registry::storage()` and `entt::type_info` directly without `entt::meta` or external reflection dependencies.
- [ ] **Strict Read-Only Guarantee**: No interactive controls modify any entity or component state.
- [ ] **Window Independence**: `"Entity Inspector"` is rendered in its own `ImGui::Begin()` / `ImGui::End()` block with an independent close toggle and opens by default.
- [ ] **Live Dynamic Updates**: Entities spawning (e.g. Cacti, Pterodactyls, Clouds) and despawning at runtime immediately reflect in the entity list.
- [ ] **Property Accuracy**: Position, velocity, bounds, animation timers, and tags accurately match game values in real time.
- [ ] **Naming Standard**: Displays fully qualified component names (`components::physics::Transform`).
- [ ] **Zero Compilation Errors**: Solution compiles cleanly with MSBuild / CMake at each individual commit.

---

## 7. Design Decisions & Clarifications Summary

The following design decisions have been finalized and incorporated inline into the architecture:

1. **Introspection Approach (`entt::meta` vs native storage)**:
   - **Decision**: Native EnTT storage pool introspection (`registry.storage()`, `storage.contains()`, `entt::type_info`) with a type-safe static visitor pattern. No `entt::meta` reflection is used.
2. **Default Window Visibility**:
   - **Decision**: Open by default (`show_entity_inspector_window_ = true`) when launching the game.
3. **Context Variables (`registry.ctx()`) Scope**:
   - **Decision**: Deferred. The Entity Inspector strictly focuses on alive entities and attached components.
4. **Component Name Formatting**:
   - **Decision**: Fully qualified names (e.g., `components::physics::Transform`, `components::graphics::Sprite`).

---

## 8. Approval & Sign-Off

> [!IMPORTANT]
> This plan must be approved prior to starting code implementation. Please review the commit breakdown, UI mockup, and data sources, and let us know if any adjustments are needed.
