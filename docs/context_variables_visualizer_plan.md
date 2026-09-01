# Implementation Plan: ImGui Visualization of EnTT Context Variables & Network Telemetry

## 1. Overview & Objectives

This document specifies the technical architecture, network protocol, client-side replicated data model, UI/UX design, data source citations, and atomic step-by-step implementation plan for inspecting and visualizing **EnTT Context Variables (`registry.ctx()`) and their live values** in a dedicated **Dear ImGui** window within the standalone visualizer application (`entt_visualizer`), streamed in real time over TCP from `entt_dino`.

```
====================================================================================================
               entt_dino (Game Server)                     entt_visualizer (Profiler Client)
               -----------------------                     ---------------------------------
             +--------------------------+                      +--------------------------+
             |   entt::registry::ctx()  |                      |   omg::ContextModel      |
             | (Score, Speed, Dark...)  |                      | (Replicated Local Model) |
             +------------+-------------+                      +------------+-------------+
                          |                                                 |
                          v                                                 v
             +--------------------------+                      +--------------------------+
             |   ContextDeltaTracker    |                      |   ContextVisualizer      |
             | (Diffs Frame State)      |                      | (Dear ImGui UI Window)   |
             +------------+-------------+                      +------------^-------------+
                          |                                                 |
                          v                                                 |
             +--------------------------+     TCP Socket (:28889)     +-----+--------------------+
             |   omg::net::GameServer   | ==========================> | omg::net::VisualizerClient|
             | (Snapshots & Deltas)     |  ContextSnapshot / Delta    | (Packet Ingestion)       |
             +--------------------------+                             +--------------------------+
====================================================================================================
```

### Problem Statement & Context
- In EnTT, `registry.ctx()` provides an associative key-value container (`entt::registry_context`) for global/singleton variables bound to a registry instance.
- In `entt_dino`, context variables govern global game simulation state:
  - Game scoring (`components::game::Score`, `components::game::Highscore`)
  - Simulation dynamics (`components::game::Speed`)
  - Game lifecycle and state machine (`components::game::State`)
  - Environmental / day-night lighting state (`components::game::Dark`)
  - Screen coordinate boundaries (`components::graphics::Bounds`)
- Currently, `entt_visualizer` features visualizers for **Systems** (`omg::SystemVisualizer`), **Sparse Sets** (`omg::SparseSetVisualizer`), and local **Entities** (`omg::EntityVisualizer`), but lacks a dedicated visualizer for **EnTT Context Variables**.
- Because `entt_dino` runs as a headless/windowed simulation server and `entt_visualizer` runs as a decoupled profiler client, context state must be introspected on the server, serialized into telemetry packets, streamed over the network, and rendered reactively.

### Key Objectives
1. **Direct EnTT Context Introspection (Zero Simulation Overhead)**:
   - Query registered global context singletons directly from `registry.ctx()` using type-safe accessors (`registry.ctx().contains<T>()`, `registry.ctx().get<T>()`, `registry.ctx().find<T>()`, and `entt::type_id<T>()`).
2. **Dedicated Dear ImGui Window**:
   - Implement a standalone Dear ImGui window titled `"Context Variables"` in `entt_visualizer`.
   - Add a toggle menu item under `"Windows" -> "Context Variables"` in the main menu bar.
   - Automatically open the `"Context Variables"` window upon network connection (`Disconnected -> Connected` edge).
3. **Real-Time Network Telemetry & Delta Streaming**:
   - Send a full baseline **`ContextSnapshot`** immediately upon client connection handshake and scene reset.
   - Stream lightweight **`ContextDelta`** updates containing only mutated or inserted/erased context variables.
4. **Decoupled Replicated Model (`omg::ContextModel`)**:
   - Maintain a thread-safe local replica of all context variables in `entt_visualizer`, avoiding hard dependencies on simulation code.
5. **State Retention on Disconnect**:
   - Retain the last known context variable values when the connection is severed, displaying a clear `[Disconnected - Showing Cached State]` banner.
6. **Categorized & Interactive UI**:
   - Group variables by logical domain (e.g. `Game State`, `Graphics / Display`, `Engine / Custom`).
   - Provide real-time search/filtering by variable name, type name, or category.
   - Include an interactive Detail Inspector panel showing type hash, memory size, formatted representation, JSON payload, and mutation history.
7. **Strict Atomic & Incremental Execution**:
   - Divide work into self-contained, individually compilable git commits.
   - Ensure both `entt_dino` and `entt_visualizer` compile with zero errors and zero warnings at every step.
   - Commit to the repository at each step.
   - Require explicit approval before enacting the plan.

---

## 2. Technical Architecture & Network Telemetry Flow

```mermaid
flowchart TD
    subgraph DinoApp["entt_dino (Game Application Server)"]
        RegistryCtx["entt::registry::ctx()\n(dense_map<id_type, basic_any<0u>>)"]
        CtxIntrospect["omg::ContextIntrospector\n(Probes Registered Types & Formats Payloads)"]
        CtxTracker["omg::ContextDeltaTracker\n(Diffs Frame State vs Shadow Copy)"]
        GameServer["omg::net::GameServer\n(TCP Stream Manager :28889)"]
        DinoWorker["Dedicated Network Worker Thread"]
    end

    subgraph SocketStream["TCP Stream (:28889)"]
        SnapPacket["Packet: MessageType::ContextSnapshot\n(Full Base State on Handshake)"]
        DeltaPacket["Packet: MessageType::ContextDelta\n(60 Hz Incremental Deltas: ~50-100 bytes)"]
        ResyncPacket["Packet: MessageType::ContextResyncRequest\n(Client Requests Full Baseline)"]
    end

    subgraph VisApp["entt_visualizer (Profiler Client)"]
        VisWorker["Dedicated Network Worker Thread"]
        VisClient["omg::net::VisualizerClient\n(Packet Receiver & Queue)"]
        CtxModel["omg::ContextModel\n(Thread-Safe Replicated State)"]
        VisMain["Main Loop / Edge Detector\n(Auto-Opens Window on Connect)"]
        CtxUI["omg::ContextVisualizer Window\n(Dear ImGui UI)"]
    end

    RegistryCtx --> CtxIntrospect
    CtxIntrospect --> CtxTracker
    CtxTracker -->|Initial Baseline Snapshot| GameServer
    CtxTracker -->|Per-Frame Deltas| GameServer
    GameServer --> DinoWorker
    DinoWorker ==>|On Handshake Accept| SnapPacket
    DinoWorker ==>|Continuous Stream| DeltaPacket
    SnapPacket ==> VisWorker
    DeltaPacket ==> VisWorker
    VisWorker --> VisClient
    VisClient -->|PollContextUpdates| CtxModel
    VisMain -.->|On Connect: show_context_window = true| CtxUI
    CtxModel -->|Render Categories & Detail Inspector| CtxUI
    VisClient -.->|On Sequence Mismatch| ResyncPacket
    ResyncPacket ==> DinoWorker
```

### 2.1 Concurrency & Zero-Overhead Guarantees
1. **Game Simulation Thread (`entt_dino`)**:
   - Context variables in `entt_dino` are modified during gameplay ticks (e.g. `Score` incrementing, `Speed` adjusting, `State` transitioning).
   - At the end of each game update in `scenes::Dinosaur::Update()`, `ContextDeltaTracker` queries the registered context types.
   - For unchanged variables, diffing is a fast $O(1)$ memory comparison.
   - If changes occurred, a lightweight `ContextDeltaPayload` is generated and pushed to `GameServer` via mutex-protected queue without stalling simulation progression.
2. **Server Network Worker (`entt_dino`)**:
   - Upon completing the client handshake (`MessageType::HandshakeResponse`), `GameServer` immediately transmits the cached `ContextSnapshotPayload`.
   - On subsequent ticks, any queued `ContextDeltaPayload` packets are flushed over the active TCP stream.
3. **Client Network Worker (`entt_visualizer`)**:
   - Deserializes incoming packets in the background and enqueues snapshots/deltas for UI consumption.
4. **Visualizer UI Thread (`entt_visualizer`)**:
   - Polls `VisualizerClient::PollContextUpdates(context_model)` once per frame before rendering.
   - Renders from `ContextModel` with zero lock contention.

---

## 3. Comprehensive Data Sources Mapping & Citations

Every UI field, metric, and variable rendered in the visualizer is cited directly from its source in the codebase:

| Context Variable | Source File & Lines | Data Type | Field / Extraction Method | Semantic Role in Simulation |
| :--- | :--- | :--- | :--- | :--- |
| **Score** | [`src/comp/game/score.h:18-20`](file:///C:/Users/james/entt_dino/src/comp/game/score.h#L18-L20)<br>[`src/ctx/game_states.h:28-30`](file:///C:/Users/james/entt_dino/src/ctx/game_states.h#L28-L30) | `uint32_t` | `registry->ctx().get<components::game::Score>().value` | Current running game score; increments with distance traveled; resets on death. |
| **Highscore** | [`src/comp/game/highscore.h:18-20`](file:///C:/Users/james/entt_dino/src/comp/game/highscore.h#L18-L20)<br>[`src/ctx/game_states.h:32-34`](file:///C:/Users/james/entt_dino/src/ctx/game_states.h#L32-L34) | `uint32_t` | `registry->ctx().get<components::game::Highscore>().value` | Persistent session highscore; updated in `src/sys/score.cc:75` when current score exceeds highscore. |
| **Speed** | [`src/comp/game/speed.h:18-20`](file:///C:/Users/james/entt_dino/src/comp/game/speed.h#L18-L20)<br>[`src/ctx/game_states.h:36-37`](file:///C:/Users/james/entt_dino/src/ctx/game_states.h#L36-L37) | `double` | `registry->ctx().get<components::game::Speed>().value` | Base movement velocity factor for obstacle and floor scrolling; accelerates dynamically as score increases. |
| **Dark (Day/Night)** | [`src/comp/game/dark.h:16-17`](file:///C:/Users/james/entt_dino/src/comp/game/dark.h#L16-L17)<br>[`src/ctx/game_states.h:39-41`](file:///C:/Users/james/entt_dino/src/ctx/game_states.h#L39-L41) | `bool` (Tag presence) | `registry->ctx().contains<components::game::Dark>()` | Environmental day/night theme toggle; toggled in `src/scenes/dinosaur.cc:77` every 700 score points. |
| **State** | [`src/comp/game/state.h:18-20`](file:///C:/Users/james/entt_dino/src/comp/game/state.h#L18-L20)<br>[`src/ctx/game_states.h:43-46`](file:///C:/Users/james/entt_dino/src/ctx/game_states.h#L43-L46) | `std::string` | `registry->ctx().get<components::game::State>().value` | Active player state (`"intro"`, `"running"`, `"jumping"`, `"ducking"`, `"dead"`); drives animations and HUD. |
| **Bounds** | [`src/comp/graphics/bounds.h:18-20`](file:///C:/Users/james/entt_dino/src/comp/graphics/bounds.h#L18-L20)<br>[`src/ctx/graphics.h:25-26`](file:///C:/Users/james/entt_dino/src/ctx/graphics.h#L25-L26)<br>[`src/ctx/graphics.cc:18-24`](file:///C:/Users/james/entt_dino/src/ctx/graphics.cc#L18-L24) | `SDL_Rect` | `registry->ctx().get<components::graphics::Bounds>().position` | Viewport dimensions (`x=0, y=0, w=1280, h=720`); used for boundary clipping, despawn limits, and positioning. |

### Additional EnTT Context Container Metadata Citations
- **Type Hash**: `entt::type_id<T>().hash()` ([`ext/entt/src/entt/core/type_info.hpp`](file:///C:/Users/james/entt_dino/ext/entt/src/entt/core/type_info.hpp))
- **Type Name**: `entt::type_id<T>().name()` ([`ext/entt/src/entt/core/type_info.hpp`](file:///C:/Users/james/entt_dino/ext/entt/src/entt/core/type_info.hpp))
- **EnTT Context Container Implementation**: `entt::internal::registry_context` ([`ext/entt/src/entt/entity/registry.hpp:158-227`](file:///C:/Users/james/entt_dino/ext/entt/src/entt/entity/registry.hpp#L158-L227))
- **Registry Context Accessors**: `registry.ctx()` ([`ext/entt/src/entt/entity/registry.hpp:1205-1212`](file:///C:/Users/james/entt_dino/ext/entt/src/entt/entity/registry.hpp#L1205-L1212))

---

## 4. UI / UX Design Specification & ASCII Mockups

### 4.1 Master Window Layout (Live Connected State)

```
+-----------------------------------------------------------------------------------------------------------------------+
| Context Variables                                                                                            [-] [x]  |
+-----------------------------------------------------------------------------------------------------------------------+
| Status: [ Live Connected - Streaming 60 Hz (Seq #1842) ] (Green)                                                      |
| Registered Variables: 6  |  Active in Ctx: 5  |  Erased / Inactive: 1  |  Categories: 2  |  Last Update: Frame #1240     |
|-----------------------------------------------------------------------------------------------------------------------|
| [ Filter variables by name, type, or category: ___________________________ ]  [ Category: All (2) |v]  [ Clear ]       |
| [X] Show active only    [ ] Auto-select on mutation    [ Resync Snapshot ]                                            |
|=======================================================================================================================|
| ▼ GAME STATE CONTEXTS (5 Variables)                                                                                   |
| Status | Variable Name   | C++ Type Name                  | Value Type    | Current Value            | Last Mod Frame|
|--------|-----------------|--------------------------------|---------------|--------------------------|---------------|
| [ ON ] | Score           | components::game::Score        | uint32_t      | 1420 (0x0000058C)        | #1240 [Inspect|
| [ ON ] | Highscore       | components::game::Highscore    | uint32_t      | 2850 (0x00000B22)        | #0    [Inspect|
| [ ON ] | Speed           | components::game::Speed        | double        | 0.235                    | #1200 [Inspect|
| [ ON ] | State           | components::game::State        | std::string   | "running"                | #1150 [Inspect|
| [OFF ] | Dark            | components::game::Dark         | bool (tag)    | false (not in ctx)       | #700  [Inspect|
|-----------------------------------------------------------------------------------------------------------------------|
| ▼ GRAPHICS / DISPLAY CONTEXTS (1 Variable)                                                                            |
| Status | Variable Name   | C++ Type Name                  | Value Type    | Current Value            | Last Mod Frame|
|--------|-----------------|--------------------------------|---------------|--------------------------|---------------|
| [ ON ] | Bounds          | components::graphics::Bounds   | SDL_Rect      | { x: 0, y: 0, w: 1280, h: 720 } | #1  [Inspect|
|=======================================================================================================================|
| DETAIL INSPECTOR: components::game::Score (Selected)                                                                 |
|-----------------------------------------------------------------------------------------------------------------------|
| Type Name:      components::game::Score                      | Type Hash (ID):   0xA4C891B2                       |
| Category:       Game                                         | Memory Size:      4 bytes (sizeof(uint32_t))        |
| Presence:       Active in registry.ctx()                     | Update Frequency: ~60 Hz (continuous)               |
|-----------------------------------------------------------------------------------------------------------------------|
| Value Breakdown / Structured Properties:                                                                              |
|   `-- value: 1420 (uint32_t)  [ Decimal: 1420 | Hex: 0x0000058C | Binary: 00000000 00000000 00000101 10001100 ]      |
|-----------------------------------------------------------------------------------------------------------------------|
| Recent Mutation History (Last 5 Updates):                                                                             |
|   [Frame #1240 | 20.66s] -> value: 1420 (+10)                                                                         |
|   [Frame #1230 | 20.50s] -> value: 1410 (+10)                                                                         |
|   [Frame #1220 | 20.33s] -> value: 1400 (+10)                                                                         |
|   [Frame #1210 | 20.16s] -> value: 1390 (+10)                                                                         |
|   [Frame #1200 | 20.00s] -> value: 1380 (+10)                                                                         |
+-----------------------------------------------------------------------------------------------------------------------+
```

### 4.2 Disconnected State Layout (Cached Retention)

```
+-----------------------------------------------------------------------------------------------------------------------+
| Context Variables                                                                                            [-] [x]  |
+-----------------------------------------------------------------------------------------------------------------------+
| Status: [ Disconnected - Showing Cached State from Seq #1842 ] (Yellow)                                               |
| Registered Variables: 6  |  Active in Ctx: 5  |  Erased / Inactive: 1  |  Categories: 2  |  Cached at: 20.66s (Frame #1240)|
|-----------------------------------------------------------------------------------------------------------------------|
| [ Filter variables by name, type, or category: ___________________________ ]  [ Category: All (2) |v]  [ Clear ]       |
|=======================================================================================================================|
| ▼ GAME STATE CONTEXTS (5 Variables - CACHED)                                                                          |
| Status | Variable Name   | C++ Type Name                  | Value Type    | Cached Value             | Last Mod Frame|
|--------|-----------------|--------------------------------|---------------|--------------------------|---------------|
| [ ON ] | Score           | components::game::Score        | uint32_t      | 1420                     | #1240         |
| [ ON ] | Highscore       | components::game::Highscore    | uint32_t      | 2850                     | #0            |
| [ ON ] | Speed           | components::game::Speed        | double        | 0.235                    | #1200         |
| [ ON ] | State           | components::game::State        | std::string   | "running"                | #1150         |
| [OFF ] | Dark            | components::game::Dark         | bool (tag)    | false                    | #700          |
|-----------------------------------------------------------------------------------------------------------------------|
| ▼ GRAPHICS / DISPLAY CONTEXTS (1 Variable - CACHED)                                                                   |
| Status | Variable Name   | C++ Type Name                  | Value Type    | Cached Value             | Last Mod Frame|
|--------|-----------------|--------------------------------|---------------|--------------------------|---------------|
| [ ON ] | Bounds          | components::graphics::Bounds   | SDL_Rect      | { x: 0, y: 0, w: 1280, h: 720 } | #1   |
+-----------------------------------------------------------------------------------------------------------------------+
```

---

## 5. Network Protocol & Serialization Specification

### 5.1 Protocol Message Types (`src/net/protocol.h`)
```cpp
enum class MessageType : uint16_t {
  Unknown = 0,
  DiscoveryBeacon = 1,
  HandshakeRequest = 16,
  HandshakeResponse = 17,
  SystemGraphSnapshot = 32,
  SparseSetSnapshot = 33,
  SparseSetDelta = 34,
  SparseSetResyncRequest = 35,
  ContextSnapshot = 36,        // Full baseline context snapshot
  ContextDelta = 37,           // Incremental context delta frame update
  ContextResyncRequest = 38,   // Client requests full context snapshot
  Ping = 48,
  Pong = 49,
  DisconnectNotice = 254,
  ErrorNotice = 255,
};
```

### 5.2 Data Transfer Objects (DTOs) (`src/net/packet.h`)

```cpp
namespace omg::net {

struct ContextVariableDto {
  uint32_t type_id{0};               // Hash from entt::type_id<T>().hash()
  std::string type_name;             // e.g. "components::game::Score"
  std::string variable_name;         // e.g. "Score"
  std::string category;              // e.g. "Game", "Graphics"
  std::string value_type;            // e.g. "uint32_t", "double", "bool", "string", "SDL_Rect"
  std::string value_string;          // e.g. "1420", "0.235", "true", "\"running\"", "{ x: 0, y: 0, w: 1280, h: 720 }"
  nlohmann::json value_json;         // Structured payload for detailed inspection
  size_t memory_size_bytes{0};       // sizeof(T)
  bool is_present{false};            // True if currently registered in registry.ctx()
  uint64_t last_modified_frame{0};

  nlohmann::json ToJson() const;
  static ContextVariableDto FromJson(const nlohmann::json& j);
};

struct ContextSnapshotPayload {
  uint64_t sequence_id{1};
  double timestamp{0.0};
  uint64_t frame_number{0};
  std::string scene_name{"Dinosaur"};
  std::vector<ContextVariableDto> variables;

  nlohmann::json ToJson() const;
  static ContextSnapshotPayload FromJson(const nlohmann::json& j);
};

struct ContextDeltaPayload {
  uint64_t sequence_id{0};
  uint64_t base_sequence_id{0};
  double timestamp{0.0};
  uint64_t frame_number{0};
  std::vector<ContextVariableDto> updated_variables;
  std::vector<uint32_t> erased_type_ids;

  nlohmann::json ToJson() const;
  static ContextDeltaPayload FromJson(const nlohmann::json& j);
};

}  // namespace omg::net
```

---

## 6. Client-Side Replicated Model (`omg::ContextModel`)

The `ContextModel` class resides in `src/core/context_model.h` and `src/core/context_model.cc` to maintain an in-memory replica of all EnTT context variables:

```cpp
namespace omg {

class ContextModel {
 public:
  ContextModel() = default;
  ~ContextModel() = default;

  ContextModel(const ContextModel&) = delete;
  ContextModel& operator=(const ContextModel&) = delete;

  // Apply a full baseline snapshot:
  void ApplySnapshot(const net::ContextSnapshotPayload& snapshot);

  // Apply an incremental delta update:
  bool ApplyDelta(const net::ContextDeltaPayload& delta);

  // Clear all data:
  void Clear();

  // Queries for UI rendering:
  std::vector<std::string> GetCategories() const;
  std::vector<net::ContextVariableDto> GetVariablesByCategory(const std::string& category) const;
  std::vector<net::ContextVariableDto> GetAllVariables() const;
  bool GetVariable(uint32_t type_id, net::ContextVariableDto& out_var) const;
  std::vector<std::pair<uint64_t, std::string>> GetHistory(uint32_t type_id) const;

  size_t total_variables() const;
  size_t active_variables_count() const;
  uint64_t last_sequence_id() const;
  double last_timestamp() const;
  uint64_t last_frame_number() const;
  bool has_data() const;

 private:
  mutable std::mutex mutex_;
  std::unordered_map<uint32_t, net::ContextVariableDto> variables_;
  std::vector<uint32_t> variable_order_;
  std::unordered_map<uint32_t, std::vector<std::pair<uint64_t, std::string>>> history_;
  uint64_t last_sequence_id_{0};
  double last_timestamp_{0.0};
  uint64_t last_frame_number_{0};
  bool has_data_{false};
};

}  // namespace omg
```

---

## 7. Atomic & Incremental Implementation Plan (Commit-by-Commit)

Each step represents a self-contained, individually compilable unit of work. Both `entt_dino` and `entt_visualizer` targets **must** compile cleanly with zero errors and zero warnings at every single step, and each step **must** be committed to the repository with structured commit messages.

```mermaid
graph TD
    S1["Step 1: Network Protocol & DTOs<br/>(feat(net): define context snapshot and delta DTOs)"] --> S2["Step 2: Client Replicated ContextModel<br/>(feat(core): implement ContextModel for replicated state)"]
    S2 --> S3["Step 3: Server ContextIntrospector & DeltaTracker in entt_dino<br/>(feat(core,net): implement context introspection and delta streaming)"]
    S3 --> S4["Step 4: ImGui ContextVisualizer & Client Ingestion<br/>(feat(vis): implement ContextVisualizer and client packet ingestion)"]
    S4 --> S5["Step 5: Visualizer Main Loop Integration & Auto-Open<br/>(feat(app): wire context visualizer into main loop and menu)"]
```

---

### Step 1: Define Network Protocol, DTOs & JSON Serialization
* **Commit Message**: `feat(net): define context snapshot and delta DTOs and serialization`
* **Objective**: Declare new `MessageType` enums and packet DTO structures (`ContextVariableDto`, `ContextSnapshotPayload`, `ContextDeltaPayload`) with full JSON serialization and deserialization methods.
* **Files Affected**:
  - `src/net/protocol.h` (Modify: Add `MessageType::ContextSnapshot = 36`, `ContextDelta = 37`, `ContextResyncRequest = 38`)
  - `src/net/protocol.cc` (Modify: Add string conversion for new message types in `MessageTypeToString`)
  - `src/net/packet.h` (Modify: Declare `ContextVariableDto`, `ContextSnapshotPayload`, `ContextDeltaPayload`)
  - `src/net/packet.cc` (Modify: Implement `ToJson()` and `FromJson()` methods for all new DTOs)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both `entt_dino.exe` and `entt_visualizer.exe` compile with 0 errors and 0 warnings.
* **Git Action**: Stage modified files and commit:
  ```bash
  git add src/net/protocol.h src/net/protocol.cc src/net/packet.h src/net/packet.cc
  git commit -m "feat(net): define context snapshot and delta DTOs and serialization"
  ```

---

### Step 2: Implement Replicated Client-Side `ContextModel`
* **Commit Message**: `feat(core): implement ContextModel for replicated state`
* **Objective**: Create `omg::ContextModel` in `src/core/context_model.h` and `src/core/context_model.cc` to maintain an in-memory thread-safe replica of all context variables, categories, values, and mutation histories reconstructed from network snapshots and deltas.
* **Files Affected**:
  - `src/core/context_model.h` (New)
  - `src/core/context_model.cc` (New)
* **Key Features**:
  - `ApplySnapshot(const ContextSnapshotPayload&)`: Replaces local model with fresh baseline snapshot.
  - `ApplyDelta(const ContextDeltaPayload&)`: Updates only changed variables, marks erased variables as inactive, and appends to mutation history.
  - Thread-safe query APIs: `GetCategories()`, `GetVariablesByCategory()`, `GetAllVariables()`, `GetVariable()`, `GetHistory()`.
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both targets compile cleanly with zero errors.
* **Git Action**: Stage new files and commit:
  ```bash
  git add src/core/context_model.h src/core/context_model.cc
  git commit -m "feat(core): implement ContextModel for replicated state"
  ```

---

### Step 3: Implement Server-Side `ContextIntrospector` & `ContextDeltaTracker` in `entt_dino`
* **Commit Message**: `feat(core,net): implement context introspection and delta streaming`
* **Objective**: Create `omg::ContextIntrospector` and `omg::ContextDeltaTracker` to inspect registered context types from `entt::registry::ctx()`, generate baseline snapshots, track per-frame mutations against a shadow state, and stream updates through `GameServer`.
* **Files Affected**:
  - `src/core/context_introspector.h` (New: Declares type descriptors and introspection delegates for `Score`, `Highscore`, `Speed`, `Dark`, `State`, `Bounds`)
  - `src/core/context_introspector.cc` (New: Formats values into human-readable strings and JSON payloads)
  - `src/core/context_delta_tracker.h` (New: Declares snapshot capture and per-frame delta diffing)
  - `src/core/context_delta_tracker.cc` (New: Implements diffing logic against shadow state)
  - `src/net/game_server.h` & `src/net/game_server.cc` (Modify: Add `PublishContextSnapshot()`, `PublishContextDelta()`, cached snapshot storage, and handshake / resync transmission)
  - `src/scenes/dinosaur.h` & `src/scenes/dinosaur.cc` (Modify: Instantiate `ContextDeltaTracker`, capture baseline snapshot on scene start/reset, and publish deltas on tick)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Run `bin/Debug/entt_dino.exe` to verify 60 FPS gameplay runs cleanly without performance drops or crashes.
* **Git Action**: Stage new and modified files and commit:
  ```bash
  git add src/core/context_introspector.h src/core/context_introspector.cc src/core/context_delta_tracker.h src/core/context_delta_tracker.cc src/net/game_server.h src/net/game_server.cc src/scenes/dinosaur.h src/scenes/dinosaur.cc
  git commit -m "feat(core,net): implement context introspection and delta streaming"
  ```

---

### Step 4: Implement Dear ImGui `ContextVisualizer` & Client Ingestion in `VisualizerClient`
* **Commit Message**: `feat(vis): implement ContextVisualizer and client packet ingestion`
* **Objective**: Create `omg::ContextVisualizer` for rendering the categorized tables, search filter, status badges, and Detail Inspector panel in Dear ImGui, and wire packet receiving in `omg::net::VisualizerClient`.
* **Files Affected**:
  - `src/net/visualizer_client.h` (Modify: Add `PollContextUpdates(ContextModel& model)`, `RequestContextResync()`, and snapshot/delta queues)
  - `src/net/visualizer_client.cc` (Modify: Handle `MessageType::ContextSnapshot` and `MessageType::ContextDelta` in `ProcessIncomingStreamData`)
  - `src/core/context_visualizer.h` (New: Declares `ContextVisualizer` class with `Render(const ContextModel& model, bool is_connected, bool* is_open)`)
  - `src/core/context_visualizer.cc` (New: Implements ImGui tables, syntax coloring, search filter, category folding, and selected variable inspector)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both targets build with zero errors.
* **Git Action**: Stage new and modified files and commit:
  ```bash
  git add src/net/visualizer_client.h src/net/visualizer_client.cc src/core/context_visualizer.h src/core/context_visualizer.cc
  git commit -m "feat(vis): implement ContextVisualizer and client packet ingestion"
  ```

---

### Step 5: Visualizer Main Loop Integration, Menu Item & Auto-Open on Connect
* **Commit Message**: `feat(app): wire context visualizer into main loop and menu`
* **Objective**: Integrate `ContextModel` and `ContextVisualizer` into `src/entt_visualizer_main.cc`, add menu item to the `"Windows"` menu, poll updates on every frame, and automatically set `show_context_variables_window = true` upon establishing a network connection to `entt_dino`.
* **Files Affected**:
  - `src/entt_visualizer_main.cc` (Modify: Instantiate `ContextModel context_model` and `ContextVisualizer context_visualizer`; poll updates via `visualizer_client.PollContextUpdates(context_model)`; add `"Context Variables"` MenuItem under `"Windows"`; auto-open on `is_connected && !was_connected`; render window when open)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `bin/Debug/entt_dino.exe` and `bin/Debug/entt_visualizer.exe`.
  - In `entt_visualizer`, click `"Connect"`:
    1. Confirm `"Context Variables"` window opens automatically upon connection.
    2. Verify all 6 context variables (`Score`, `Highscore`, `Speed`, `State`, `Dark`, `Bounds`) appear in their respective categories.
    3. Observe the `Score` and `Speed` values updating live at 60 Hz as the dinosaur runs.
    4. Jump/duck and verify `State` updates (`"jumping"`, `"ducking"`, `"running"`).
    5. Trigger day/night transition and verify `Dark` status updates (`[ON]` / `[OFF]`).
    6. Select `Score` in the table and verify the Detail Inspector displays memory size, hex representation, and recent mutation log.
    7. Disconnect and verify the window displays `[Disconnected - Showing Cached State]` with data retained.
* **Git Action**: Stage modified files and commit:
  ```bash
  git add src/entt_visualizer_main.cc
  git commit -m "feat(app): wire context visualizer into main loop and menu"
  ```

---

## 8. Verification & Quality Assurance Checklist

| Test Case | Precondition | Action | Expected Result |
| :--- | :--- | :--- | :--- |
| **Offline Launch** | No server running | Launch `entt_visualizer.exe` | Visualizer starts cleanly; manual opening of `"Context Variables"` shows `[Disconnected - Waiting for entt_dino connection]`. |
| **Auto-Discovery & Auto-Open** | `entt_dino` running | Click "Connect" in connection table | Connection succeeds; `"Context Variables"` window opens automatically along with other visualizers; displays green `[Live Connected]` status. |
| **Baseline Snapshot Accuracy** | Connected to `entt_dino` | Inspect Context Variables table | All 6 registered context variables appear with correct categories, types, and initial values matching `entt_dino` state. |
| **Live Delta Streaming at 60 Hz** | Gameplay running | Observe `Score` and `Speed` | Values update smoothly every tick; frame counter increments; no UI lag or dropped frames. |
| **State Transitions** | Player jumps / ducks / dies | Perform actions in game | `components::game::State` value changes immediately (`"jumping"`, `"ducking"`, `"dead"`) and records in history. |
| **Day / Night Tag Toggling** | Score crosses 700 pts | Reach threshold in game | `components::game::Dark` toggles between `[ ON ]` (present in `ctx()`) and `[ OFF ]` (erased from `ctx()`). |
| **Search & Filtering** | Connected | Type `"score"` or `"bounds"` | Table filters matching rows instantly in real time; Clear button restores full list. |
| **Detail Inspector Breakdown** | Connected | Click `[Inspect]` on `Bounds` | Detail panel displays `SDL_Rect` coordinates (`x, y, w, h`), type hash `0x...`, and byte footprint. |
| **Disconnect & Cached Retention** | Connected | Close `entt_dino` or disconnect | Status changes to yellow `[Disconnected - Showing Cached State]`; all values remain populated for inspection. |
| **Continuous Clean Compilation** | At every step | `cmake --build build --config Debug` | Both `entt_dino` and `entt_visualizer` compile with 0 errors and 0 warnings. |

---

## 9. Approval & Sign-Off

> [!IMPORTANT]
> This implementation plan must be reviewed and approved prior to enacting the changes. Please verify the architecture, UI mockups, network protocol, data sources citations, and 5-stage atomic commit plan.
