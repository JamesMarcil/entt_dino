# Implementation Plan: ImGui Visualization of EnTT System Execution Order

## 1. Overview & Objectives

This document specifies the architecture and step-by-step implementation plan for creating an interactive **Dear ImGui visualization of EnTT system execution order and dependencies** within `entt_dino`.

### Key Objectives
1. **Leverage EnTT Built-in Capabilities**: Utilize EnTT's native `entt::flow` (`<entt/graph/flow.hpp>`), `entt::adjacency_matrix` (`<entt/graph/adjacency_matrix.hpp>`), and `entt::type_info` / `entt::type_id` (`<entt/core/type_info.hpp>`) to construct the execution DAG, determine topological order, and inspect component access without external graph libraries or redundant reflection metadata.
2. **Dedicated ImGui Window**: Render a separate, standalone ImGui window (`"System Execution Order"`) distinct from the existing `"Dear ImGui Demo"` window.
3. **Execution Order & Dependency Visualization**:
   - Display all active systems sequentially in their topological execution order.
   - Display the components read (RO) and written (RW) by each system.
   - Highlight incoming prerequisites ("Depends on") and outgoing dependents ("Blocks") between systems with explicit component conflict reasons.
4. **Atomic & Incremental Execution**: Break down implementation into self-contained, individually compilable, and testable commits.

---

## 2. Technical Architecture & EnTT Built-in Integration

### 2.1 EnTT Graph & Flow Engine
EnTT 3.16 includes a built-in graph module designed specifically for task scheduling:
* **`entt::flow`** (`entt::basic_flow`):
  - Binds tasks identified by `entt::id_type`.
  - Accepts read-only (`.ro(resource_id)`) and read-write (`.rw(resource_id)`) resource constraints.
  - Automatically computes transitive closure and transitive reduction upon calling `.graph()`.
* **`entt::adjacency_matrix<entt::directed_tag>`**:
  - Encodes the directed acyclic graph (DAG) of system dependencies.
  - Provides in-edge traversal (`.in_edges(vertex)`) for incoming prerequisites and out-edge traversal (`.out_edges(vertex)`) for dependent tasks.
* **`entt::type_id<Component>()` & `entt::type_info`**:
  - Provides `hash()` (`entt::id_type`) as unique resource identifiers for `entt::flow`.
  - Provides `name()` (`std::string_view`) for zero-overhead human-readable component labels in the UI.

### 2.2 System Component Contract Model
Each system derived from `omg::BaseSystem` declares its component and context access rules:
```cpp
struct SystemResourceAccess {
  std::vector<entt::type_info> reads;
  std::vector<entt::type_info> writes;
  bool is_sync_point{false};
};
```
Systems specify their access during initialization or via virtual methods:
- `virtual std::string_view name() const = 0;`
- `virtual SystemResourceAccess GetResourceAccess() const;`

### 2.3 Topological Execution Graph Resolution
The `SystemGraph` manager registers all systems into `entt::flow`:
1. For each system $S_i$, `flow.bind(system_id)`.
2. For each component $C_{read} \in S_i.\text{reads}$, `flow.ro(entt::type_id<C>().hash())`.
3. For each component $C_{write} \in S_i.\text{writes}$, `flow.rw(entt::type_id<C>().hash())`.
4. Obtain DAG: `entt::adjacency_matrix<entt::directed_tag> graph = flow.graph();`.
5. Perform topological sort (Kahn's algorithm using in-degree from `graph.in_edges()`) to generate the ordered sequence for execution and display.

---

## 3. Comprehensive Data Sources Mapping

The table below defines every data field rendered in the visualization window and its exact origin:

| UI Field | Display Format | Underlying C++ Type | Data Source / Extraction Method |
| :--- | :--- | :--- | :--- |
| **Window Title** | Text Header | `const char*` | `"System Execution Order"` in standalone `ImGui::Begin()` |
| **System Name** | Monospace / Bold | `std::string_view` | `omg::BaseSystem::name()` or `entt::type_id<SystemType>().name()` |
| **Execution Index** | `#1`, `#2`, ... | `size_t` | Index within topological sort array derived from `entt::flow::graph()` |
| **Read Components (RO)** | Blue badges `[RO]` | `std::vector<entt::type_info>` | Declared in `BaseSystem::GetResourceAccess().reads`, identifier from `entt::type_id<T>()` |
| **Write Components (RW)** | Orange badges `[RW]` | `std::vector<entt::type_info>` | Declared in `BaseSystem::GetResourceAccess().writes`, identifier from `entt::type_id<T>()` |
| **Prerequisite Dependencies** | List / Collapsing section | `std::vector<size_t>` (Vertices) | `graph.in_edges(v)` from `entt::adjacency_matrix` produced by `entt::flow::graph()` |
| **Dependent Systems (Blocks)**| List / Collapsing section | `std::vector<size_t>` (Vertices) | `graph.out_edges(v)` from `entt::adjacency_matrix` produced by `entt::flow::graph()` |
| **Dependency Reason** | Subtext tag | `entt::type_info` | Intersection of `SystemA.writes` with `SystemB.reads` or `SystemB.writes` |
| **Graph Status / Validity** | Success / Warning banner| `enum { ValidDAG, CycleDetected }` | Kahn's algorithm cycle check result during topological sort |
| **Total System Count** | Metric badge | `size_t` | `entt::flow::size()` / `systems_.size()` |
| **Sync Point Indicator** | Tag `[SYNC]` | `bool` | `SystemResourceAccess::is_sync_point` registered via `entt::flow::sync()` |

---

## 4. UI / UX Design Specification

The ImGui window will be designed with clarity and diagnostic utility:

```
+-------------------------------------------------------------------------+
| System Execution Order                                         [-] [x]  |
+-------------------------------------------------------------------------+
| Status: [✓ Valid DAG]   Systems: 7   Resources Tracked: 8              |
| [ ] Auto-recompute graph on change    [ Recompute Graph ]               |
|-------------------------------------------------------------------------|
| [Filter by system or component name: _______________]                   |
|-------------------------------------------------------------------------|
| # | System Name          | Reads (RO)            | Writes (RW)          |
|---|----------------------|-----------------------|----------------------|
| 1 | systems::Score       |                       | Score, Speed, High...|
| 2 | systems::Spawn       | Dark, Score, Bounds   |                      |
| 3 | systems::Move        | Speed, RigidBody      | Transform (Phys)     |
| 4 | systems::Collide     | Floor, Enemy, Collider| Transform (Phys)     |
| 5 | systems::Sync        | Transform (Phys)      | Transform (Gfx)      |
| 6 | systems::State       |                       | State                |
| 7 | systems::Render      | Transform (Gfx), Dark | Sprite, Animation    |
|-------------------------------------------------------------------------|
| > Detailed System Inspector (Selected: systems::Sync)                   |
|   - Type: systems::Sync                                                 |
|   - Execution Order: #5 of 7                                            |
|   - Depends On (Prerequisites):                                         |
|       * #3 systems::Move (via components::physics::Transform [RW -> RO])|
|       * #4 systems::Collide (via components::physics::Transform [RW -> RO])|
|   - Blocks (Dependents):                                                |
|       * #7 systems::Render (via components::graphics::Transform [RW -> RO])|
+-------------------------------------------------------------------------+
```

---

## 5. Atomic & Incremental Implementation Plan (Commit-by-Commit)

Each step represents a single, focused Git commit that leaves the project building and functional.

```mermaid
graph TD
    C1["Commit 1: System Introspection API"] --> C2["Commit 2: Instrument All Game Systems"]
    C2 --> C3["Commit 3: Flow & Graph Engine (SystemGraph)"]
    C3 --> C4["Commit 4: Integrate Flow Ordering into EntityManager"]
    C4 --> C5["Commit 5: Implement ImGui System Visualizer Window"]
    C5 --> C6["Commit 6: Hook Visualizer into Dinosaur Scene & Loop"]
```

---

### Commit 1: Add System Introspection & Resource Declaration Contract in `BaseSystem`
* **Commit Message**: `feat(core): add component access declaration to BaseSystem`
* **Objective**: Establish the foundation for systems to declare their name and component read/write requirements using `entt::type_info`.
* **Files Affected**:
  - `src/core/base_system.h` (Modify)
  - `src/core/base_system.cc` (Modify)
* **Changes**:
  1. Define struct `omg::SystemResourceAccess` containing `std::vector<entt::type_info> reads`, `std::vector<entt::type_info> writes`, and `bool is_sync_point`.
  2. Add pure virtual `virtual std::string_view name() const = 0;` to `omg::BaseSystem`.
  3. Add virtual `virtual omg::SystemResourceAccess GetResourceAccess() const` with a default empty implementation.
  4. Provide helper registration methods in `BaseSystem` for convenient declaration:
     ```cpp
     template <typename... Components>
     void DeclareReads(omg::SystemResourceAccess& access);
     template <typename... Components>
     void DeclareWrites(omg::SystemResourceAccess& access);
     ```
* **Verification**: Build solution with CMake. Existing code compiles cleanly.

---

### Commit 2: Instrument All Game Systems with Explicit Component Contracts
* **Commit Message**: `feat(sys): declare read and write component contracts across game systems`
* **Objective**: Populate accurate component read/write contracts for every existing system in `src/sys/`.
* **Files Affected**:
  - `src/sys/score.h`, `src/sys/score.cc`
  - `src/sys/spawn.h`, `src/sys/spawn.cc`
  - `src/sys/despawn.h`, `src/sys/despawn.cc`
  - `src/sys/move.h`, `src/sys/move.cc`
  - `src/sys/collide.h`, `src/sys/collide.cc`
  - `src/sys/state.h`, `src/sys/state.cc`
  - `src/sys/sync.h`, `src/sys/sync.cc`
  - `src/sys/render.h`, `src/sys/render.cc`
* **System Contracts**:
  - **`systems::Score`**: `name() = "systems::Score"`. Writes: `components::game::Score`, `components::game::Speed`, `components::game::Highscore`.
  - **`systems::Spawn`**: `name() = "systems::Spawn"`. Reads: `components::physics::Transform`, `components::identifiers::Enemy`, `components::identifiers::Cloud`, `components::identifiers::Floor`, `components::identifiers::Moon`, `components::identifiers::Star`, `components::graphics::Bounds`, `components::game::Score`, `components::game::Dark`.
  - **`systems::Despawn`**: `name() = "systems::Despawn"`. Reads: `components::identifiers::Dino`, `components::identifiers::Enemy`.
  - **`systems::Move`**: `name() = "systems::Move"`. Reads: `components::physics::RigidBody`, `components::game::Speed`. Writes: `components::physics::Transform`.
  - **`systems::Collide`**: `name() = "systems::Collide"`. Reads: `components::identifiers::Floor`, `components::identifiers::Dino`, `components::identifiers::Enemy`, `components::physics::Collider`. Writes: `components::physics::Transform`.
  - **`systems::State`**: `name() = "systems::State"`. Writes: `components::game::State`.
  - **`systems::Sync`**: `name() = "systems::Sync"`. Reads: `components::physics::Transform`. Writes: `components::graphics::Transform`.
  - **`systems::Render`**: `name() = "systems::Render"`. Reads: `components::graphics::Sprite`, `components::graphics::Animation`, `components::graphics::Transform`, `components::game::Dark`, `components::graphics::Bounds`. Writes: `components::graphics::Sprite`, `components::graphics::Animation`.
* **Verification**: Build and run game. Systems compile with contracts without changing game runtime behavior.

---

### Commit 3: Implement `SystemGraph` Dependency Scheduler via `entt::flow`
* **Commit Message**: `feat(core): implement SystemGraph dependency resolver using entt::flow`
* **Objective**: Create a dedicated engine class `omg::SystemGraph` that ingests systems, populates `entt::flow`, builds `entt::adjacency_matrix`, and generates topological ordering with dependency analysis.
* **Files Affected**:
  - `src/core/system_graph.h` (New)
  - `src/core/system_graph.cc` (New)
* **Key Features**:
  1. `void BuildGraph(const std::vector<std::unique_ptr<BaseSystem>>& systems)`:
     - Uses `entt::flow flow;`
     - Binds each system and attaches `flow.ro(...)` and `flow.rw(...)` using component `type_info.hash()`.
     - Calls `flow.graph()` to get the reduced `entt::adjacency_matrix<entt::directed_tag>`.
  2. `TopologicalSort()`:
     - Computes in-degrees from `matrix.in_edges(v)`.
     - Uses standard queue-based Kahn's algorithm to resolve linear execution order.
     - Detects circular dependencies if cycle count prevents complete topological resolution.
  3. Introspection Queries:
     - `GetExecutionOrder()`: Returns sorted system indices.
     - `GetDependencies(size_t system_idx)`: Returns list of prerequisite system indices and causative component names.
     - `GetDependents(size_t system_idx)`: Returns list of dependent system indices and causative component names.
* **Verification**: Unit verification / debug log output verifying DAG resolution and topological ordering.

---

### Commit 4: Integrate Flow-Based Ordering into `EntityManager`
* **Commit Message**: `feat(core): integrate flow-based system scheduler in EntityManager`
* **Objective**: Connect `EntityManager` to `SystemGraph` so that update systems are scheduled and executed in valid topological dependency order.
* **Files Affected**:
  - `src/core/entity_manager.h` (Modify)
  - `src/core/entity_manager.cc` (Modify)
* **Changes**:
  1. Add `omg::SystemGraph system_graph_;` member to `omg::EntityManager`.
  2. Add `void RebuildSystemGraph();` method in `EntityManager`, called after systems are registered in `Init()` / `AddUpdateSystem()`.
  3. Expose `const omg::SystemGraph& system_graph() const` for visualization consumers.
  4. Order execution in `OnUpdate()` based on `system_graph_.GetExecutionOrder()`.
* **Verification**: Game runs smoothly with zero regression; update order is verified to follow `entt::flow` topological sort.

---

### Commit 5: Create ImGui Visualization Component `SystemVisualizer`
* **Commit Message**: `feat(ui): implement dedicated ImGui window for system execution order`
* **Objective**: Build the ImGui rendering logic in a dedicated visualization class that renders a separate, clean, informative window.
* **Files Affected**:
  - `src/core/system_visualizer.h` (New)
  - `src/core/system_visualizer.cc` (New)
* **Key Features**:
  1. `void Render(const omg::SystemGraph& graph, bool* is_open)`:
     - Calls `ImGui::Begin("System Execution Order", is_open)`.
     - Displays summary metrics bar (Total systems, DAG validity badge, resource count).
     - Renders an `ImGuiTable` listing execution order, system names, read components (styled badges), and written components (styled badges).
     - Interactive System Detail / Inspector sub-panel:
       - Displays selected system's incoming dependencies (with causative component name).
       - Displays selected system's outgoing dependencies (with causative component name).
     - Search / filter bar for quick component and system lookups.
     - Clean styling, collapsible trees, and tooltips on hover.
* **Verification**: Build and compile visualizer module.

---

### Commit 6: Integrate Visualizer Window into `Dinosaur` Scene & Main Render Loop
* **Commit Message**: `feat(scenes): display system execution order ImGui window in Dinosaur scene`
* **Objective**: Hook the visualizer into the active `Dinosaur` scene, maintaining separation between the existing `"Dear ImGui Demo"` window and the new `"System Execution Order"` window.
* **Files Affected**:
  - `src/scenes/dinosaur.h` (Modify)
  - `src/scenes/dinosaur.cc` (Modify)
* **Changes**:
  1. Add `omg::SystemVisualizer system_visualizer_;` and `bool show_system_order_window_{true};` to `scenes::Dinosaur`.
  2. In `scenes::Dinosaur::Render()`, invoke `system_visualizer_.Render(entity_manager_.system_graph(), &show_system_order_window_);`.
  3. Add a checkbox / toggle in the demo window or menu to show/hide the System Execution Order window independently.
* **Verification**: Launch `entt_dino.exe`. Observe two distinct ImGui windows:
  1. The original "Dear ImGui Demo" window.
  2. The new "System Execution Order" window displaying all systems in order, components read/written, and dependency relationships.

---

## 6. Verification & Quality Assurance Checklist

- [ ] **EnTT Built-in Compliance**: `entt::flow`, `entt::adjacency_matrix`, and `entt::type_info` are used directly without duplicate reflection frameworks.
- [ ] **Window Independence**: The System Execution Order window is completely separate from `"Dear ImGui Demo"` and can be moved/closed independently.
- [ ] **Execution Order Correctness**: The displayed execution order matches the topological sort from `entt::flow`.
- [ ] **Component Accuracy**: All read and write components for each system match their actual runtime usages in `src/sys/`.
- [ ] **Dependency Visualization**: In-edges and out-edges are clearly visualized with their causative components.
- [ ] **Commit Granularity**: Every step compiles independently with zero build warnings and clean commit history.

---

## 7. Approval & Sign-Off

> [!IMPORTANT]
> This plan must be approved prior to starting code implementation. Please review the commit breakdown, EnTT integration strategy, and UI data sources.
