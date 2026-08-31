# Implementation Plan: System Execution Graph Telemetry & Socket Transmission

## 1. Overview & Objectives

This document specifies the technical architecture, data structures, network protocol, and commit-by-commit atomic implementation plan for streaming real-time **EnTT System Execution Order & Dependency Graph** data over the socket connection from **`entt_dino`** (the instrumented game simulation) to **`entt_visualizer`** (the standalone inspection profiler).

### Problem Statement & Context
- `entt_dino` constructs a topological execution DAG using EnTT's native `entt::flow` and `entt::adjacency_matrix` to determine system execution order and component read/write contracts.
- In Phase 1 (`docs/network_connection_plan.md`), socket infrastructure (UDP auto-discovery beaconing, TCP single-client connection, lock-free ring buffers, and ping-pong latency measurement) was established and validated using **dummy telemetry data**.
- Currently, `entt_visualizer` relies on locally instantiated mock game systems (`sys/score.h`, `sys/spawn.h`, etc.) in `entt_visualizer_main.cc` rather than receiving live data from `entt_dino`.
- **Phase 2 Goal (This Plan)**:
  1. Replace mock systems in `entt_visualizer` with live system execution graph telemetry transmitted over the active TCP connection from `entt_dino`.
  2. Automatically open the **"System Execution Order"** window in `entt_visualizer` upon establishing a connection to `entt_dino`.
  3. Support event-driven snapshot transmission (immediate on handshake accept and on system graph rebuild).
  4. Retain the last known snapshot upon disconnection with a `[Disconnected - Showing Cached State]` indicator.
  5. Completely deprecate and remove the dummy telemetry stream (`DummyTelemetryPayload`, dummy message table in UI, and dummy generation code).
  6. Ensure both `entt_dino` and `entt_visualizer` compile cleanly and remain 100% functional at every atomic commit step.

---

## 2. Technical Architecture & Concurrency Model

```mermaid
flowchart TD
    subgraph DinoApp["entt_dino (Game Application)"]
        EntityManager["EntityManager\n(Registers Systems & Rebuilds SystemGraph)"]
        DinoSysGraph["SystemGraph\n(Flow DAG, Topological Order, RO/RW Access)"]
        DinoGameServer["GameServer\n(Cached System Snapshot & Outbox)"]
        DinoWorker["Dedicated Network Worker Thread"]
    end

    subgraph SocketLayer["TCP Socket Stream (:28889)"]
        HandshakeFlow["Handshake Negotiation\n(Request / Accept)"]
        SnapshotPacket["Packet: MessageType::SystemGraphSnapshot\n(Framed Header + JSON DTO Payload)"]
    end

    subgraph VisApp["entt_visualizer (Inspection Profiler)"]
        VisWorker["Dedicated Network Worker Thread"]
        VisClient["VisualizerClient\n(Latest SystemGraph Snapshot Receiver)"]
        VisMain["entt_visualizer Main Loop\n(Connection Edge Detector)"]
        VisSysGraph["SystemGraph\n(Deserialized from Snapshot)"]
        SysVisUI["SystemVisualizer Window\n(Auto-Opens on Connect, Renders Live/Cached DAG)"]
        ConnUI["ConnectionVisualizer Window\n(Manages Connection & Status)"]
    end

    EntityManager -->|Rebuild / Scene Init| DinoSysGraph
    DinoSysGraph -->|ToSnapshot| DinoGameServer
    DinoGameServer -->|Lock-Free / Thread-Safe Push| DinoWorker
    DinoWorker ==>|Send Snapshot on Connect / Change| SnapshotPacket
    SnapshotPacket ==>|Recv & Decode| VisWorker
    VisWorker -->|Store Snapshot| VisClient
    VisClient -->|Poll / Consume Snapshot| VisMain
    VisMain -->|Populate| VisSysGraph
    VisMain -.->|On Connected: show_system_order_window = true| SysVisUI
    VisSysGraph -->|Render DAG, Dependencies, RO/RW| SysVisUI
```

### 2.1 Concurrency & Zero-Overhead Guarantee
1. **Game Loop (`entt_dino`)**:
   - `EntityManager` builds `SystemGraph` whenever systems are added or rebuilt (e.g. during scene initialization or dynamic system reconfiguration).
   - The graph snapshot (`SystemGraphSnapshotPayload`) is converted and published to `GameServer` without blocking the game update loop.
   - `GameServer` caches the latest snapshot in thread-safe storage.
2. **Network Worker (`entt_dino`)**:
   - **Event-Driven Delivery**: When a visualizer client completes the handshake, `GameServer` immediately transmits the cached `SystemGraphSnapshot` packet.
   - When a new snapshot is published while a client is connected (e.g., scene transition), the worker thread transmits the updated packet over the active TCP stream.
3. **Network Worker (`entt_visualizer`)**:
   - Reads incoming framed TCP packets.
   - Deserializes `MessageType::SystemGraphSnapshot` and stores it into `VisualizerClient`'s thread-safe snapshot receiver.
4. **Visualizer Main / UI Thread (`entt_visualizer`)**:
   - Polls `VisualizerClient` for new snapshots once per frame.
   - Reconstructs `SystemGraph` and passes connection status (`is_connected`) to `SystemVisualizer`.
   - **Connection Edge Detection**: Detects `Disconnected -> Connected` transition and immediately enables `show_system_order_window = true`.
   - **Cached State Retention on Disconnect**: Retains the last known system graph when disconnected, displaying a yellow `[Disconnected - Showing Cached State]` banner.

---

## 3. Communication Sequence & Protocol Specification

```mermaid
sequenceDiagram
    autonumber
    participant Dino as entt_dino (Game & Server)
    participant VisNet as entt_visualizer (Client Net Thread)
    participant VisUI as entt_visualizer (UI Main Thread)

    Note over Dino,VisUI: 1. Connection & Handshake
    VisNet->>Dino: TCP Connect (:28889)
    VisNet->>Dino: Packet [HandshakeRequest] { client: "entt_visualizer", version: 1 }
    Dino-->>VisNet: Packet [HandshakeResponse] { status: "ACCEPTED", server: "entt_dino" }
    
    Note over Dino,VisNet: 2. Immediate System Graph Telemetry Transmission
    Dino->>VisNet: Packet [SystemGraphSnapshot] { scene: "Dinosaur", valid_dag: true, execution_order: [...], nodes: [...] }
    
    Note over VisNet,VisUI: 3. Visualizer State Update & Auto-Open
    VisNet->>VisUI: Signal: Connection Established & Snapshot Available
    VisUI->>VisUI: Detect Connection Edge -> set show_system_order_window = true
    VisUI->>VisUI: Ingest SystemGraph Snapshot into SystemVisualizer
    VisUI->>VisUI: Render Live System Execution Table & Inspector [Live Connected]

    Note over Dino,VisUI: 4. Scene Change / System Rebuild (Event-Driven Update)
    Dino->>Dino: Scene transition or systems reconfigured (RebuildSystemGraph)
    Dino->>VisNet: Packet [SystemGraphSnapshot] (Updated DAG)
    VisNet->>VisUI: Ingest updated snapshot -> Refresh UI seamlessly

    Note over VisNet,VisUI: 5. Disconnection Handling
    VisNet->>VisUI: Socket Disconnected
    VisUI->>VisUI: Retain last known snapshot -> Display [Disconnected - Showing Cached State]
```

### 3.1 Packet Header & Message Types (`src/net/protocol.h`)
```cpp
enum class MessageType : uint16_t {
  Unknown = 0,
  DiscoveryBeacon = 1,
  HandshakeRequest = 16,
  HandshakeResponse = 17,
  SystemGraphSnapshot = 32,  // Replaces DummyTelemetry (was 32)
  Ping = 48,
  Pong = 49,
  DisconnectNotice = 254,
  ErrorNotice = 255,
};
```

### 3.2 Data Transfer Objects (DTOs) (`src/net/packet.h`)
```cpp
struct SystemDependencyDto {
  size_t system_index{0};
  std::string system_name;
  std::vector<std::string> causative_components;

  nlohmann::json ToJson() const;
  static SystemDependencyDto FromJson(const nlohmann::json& j);
};

struct SystemNodeDto {
  size_t original_index{0};
  std::string name;
  bool is_sync_point{false};
  std::vector<std::string> reads;
  std::vector<std::string> writes;
  std::vector<SystemDependencyDto> prerequisites;
  std::vector<SystemDependencyDto> dependents;

  nlohmann::json ToJson() const;
  static SystemNodeDto FromJson(const nlohmann::json& j);
};

struct SystemGraphSnapshotPayload {
  uint64_t sequence_id{0};
  double timestamp{0.0};
  std::string scene_name{"Dinosaur"};
  bool is_valid_dag{true};
  std::vector<size_t> execution_order;
  std::vector<SystemNodeDto> nodes;

  nlohmann::json ToJson() const;
  static SystemGraphSnapshotPayload FromJson(const nlohmann::json& j);
};
```

---

## 4. Decoupling & Serialization Strategy

### 4.1 String-Based Standalone `SystemGraph` Representation
Currently, `SystemNodeInfo` and `SystemDependencyInfo` in `SystemGraph` hold non-owning `std::string_view` for system names and `entt::type_info` for component access.
To enable complete decoupling across process boundaries without requiring `entt_visualizer` to link every game component type:
1. `SystemNodeInfo` and `SystemDependencyInfo` will store owned `std::string` objects.
2. `SystemGraph` provides two conversion methods:
   - `SystemGraphSnapshotPayload ToSnapshot(const std::string& scene_name = "") const;`
   - `void FromSnapshot(const SystemGraphSnapshotPayload& snapshot);`
3. In `entt_dino`:
   - `SystemGraph::BuildGraph(systems)` computes dependencies with `entt::flow`, Kahn's algorithm, and EnTT RTTI, then populates string component names using `entt::type_info::name()`.
4. In `entt_visualizer`:
   - `SystemGraph::FromSnapshot(...)` populates internal nodes, dependency edges, and execution order directly from the deserialized network payload.
   - `entt_visualizer_main.cc` drops all `#include "sys/*.h"` headers and mock system instantiations.

---

## 5. Incremental, Atomic Commit Plan

Every step below is self-contained, keeps both `entt_dino` and `entt_visualizer` compiling cleanly, and represents an atomic Git commit.

```mermaid
graph TD
    Step1["Step 1: SystemGraph Serialization & DTOs<br/>(feat(net): define SystemGraphSnapshot DTOs and serialization)"]
    Step2["Step 2: Server-Side Snapshot Publishing<br/>(feat(core,net): publish SystemGraph snapshots from GameServer)"]
    Step3["Step 3: Client-Side Reception & Auto-Open Window<br/>(feat(vis): receive SystemGraph over socket and auto-open window)"]
    Step4["Step 4: Clean Removal of Dummy Telemetry Stream<br/>(refactor(net): deprecate and remove dummy telemetry stream)"]

    Step1 --> Step2
    Step2 --> Step3
    Step3 --> Step4
```

---

### Step 1: Define `SystemGraphSnapshot` DTOs, MessageType, and `SystemGraph` Serialization
* **Commit Message**: `feat(net): define SystemGraphSnapshot DTOs and serialization`
* **Objective**: Introduce network packet data structures and bidirectional conversion between `omg::SystemGraph` and JSON network payloads.
* **Files Affected**:
  - `src/net/protocol.h` (Modify: Add `MessageType::SystemGraphSnapshot = 32`)
  - `src/net/packet.h` (Modify: Declare `SystemDependencyDto`, `SystemNodeDto`, `SystemGraphSnapshotPayload`)
  - `src/net/packet.cc` (Modify: Implement JSON serialization/deserialization)
  - `src/core/system_graph.h` (Modify: Add `ToSnapshot()` and `FromSnapshot()` methods, adapt node structures to support owned string names)
  - `src/core/system_graph.cc` (Modify: Implement `ToSnapshot()` and `FromSnapshot()`)
  - `src/core/system_visualizer.cc` (Modify: Ensure rendering handles owned string names smoothly)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both `entt_dino.exe` and `entt_visualizer.exe` build with 0 errors and 0 warnings.
* **Git Action**: Stage modified files and commit.

---

### Step 2: Implement Server-Side System Graph Publishing in `GameServer` and `EntityManager`
* **Commit Message**: `feat(core,net): publish SystemGraph snapshots from GameServer and EntityManager`
* **Objective**: Allow `entt_dino` to cache the active system graph and stream it to connected visualizer clients on connect (handshake accept) and on graph rebuild.
* **Files Affected**:
  - `src/net/game_server.h` (Modify: Add `PublishSystemGraph(const SystemGraphSnapshotPayload& snapshot)`, cached snapshot storage, and pending snapshot flags)
  - `src/net/game_server.cc` (Modify: Transmit `SystemGraphSnapshot` packet immediately after `HandshakeResponse` and when new graph snapshots are published)
  - `src/core/entity_manager.h` (Modify: Add hook to publish graph snapshot to `GameServer` during `RebuildSystemGraph()`)
  - `src/core/entity_manager.cc` (Modify: Call `game_->game_server().PublishSystemGraph(system_graph_.ToSnapshot())` upon rebuilding)
  - `src/scenes/dinosaur.cc` (Modify: Trigger initial graph publication on scene setup)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `entt_dino` to verify server starts and publishes graph without exceptions.
* **Git Action**: Stage modified files and commit.

---

### Step 3: Implement Client-Side Reception, Decouple Visualizer, and Auto-Open Systems Window
* **Commit Message**: `feat(vis): receive SystemGraph over socket and auto-open window on connect`
* **Objective**: Enable `entt_visualizer` to receive the live system graph from `entt_dino`, eliminate mock game system instances in visualizer main, automatically open the systems window upon connection, and retain cached graph state on disconnect.
* **Files Affected**:
  - `src/net/visualizer_client.h` (Modify: Add `has_new_system_graph_`, mutex/atomic snapshot storage, and `PollSystemGraph(SystemGraph& out_graph)`)
  - `src/net/visualizer_client.cc` (Modify: Handle `MessageType::SystemGraphSnapshot` in `ProcessIncomingStreamData`)
  - `src/entt_visualizer_main.cc` (Modify: Remove `#include "sys/*.h"` and dummy system instantiations; poll client for system graph; detect `Connected` edge and set `show_system_order_window = true`)
  - `src/core/system_visualizer.h` & `src/core/system_visualizer.cc` (Modify: Accept connection status parameter `bool is_connected = true`; display `[Live Connected - Valid DAG]` when connected, `[Disconnected - Showing Cached State]` when disconnected with cached data, and `[No System Graph - Disconnected]` when empty)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `entt_dino` and `entt_visualizer`.
  - Connect `entt_visualizer` to `entt_dino`:
    1. Confirm the "System Execution Order" window opens automatically.
    2. Confirm all 8 systems (Score, Spawn, Despawn, Move, Collide, State, Sync, Render), their execution order (#1..#8), component read/write badges, and dependencies match `entt_dino`.
    3. Disconnect and confirm that the last known graph remains visible with the `[Disconnected - Showing Cached State]` banner.
* **Git Action**: Stage modified files and commit.

---

### Step 4: Deprecate & Remove Dummy Telemetry Stream
* **Commit Message**: `refactor(net): deprecate and remove dummy telemetry stream`
* **Objective**: Cleanly remove all legacy dummy telemetry structs, ring buffers, tables, and publishing calls.
* **Files Affected**:
  - `src/net/protocol.h` (Modify: Remove `DummyTelemetry` enum value)
  - `src/net/packet.h` & `src/net/packet.cc` (Modify: Remove `struct DummyTelemetryPayload`)
  - `src/net/game_server.h` & `src/net/game_server.cc` (Modify: Remove `PublishTelemetry()` dummy method and `telemetry_outbox_`)
  - `src/net/visualizer_client.h` & `src/net/visualizer_client.cc` (Modify: Remove `telemetry_inbox_` and `ConsumeReceivedTelemetry()`)
  - `src/net/connection_visualizer.h` & `src/net/connection_visualizer.cc` (Modify: Remove `RenderTelemetryStream()`, `telemetry_history_`, and "Live Dummy Telemetry Stream" header)
  - `src/core/game.cc` & `src/scenes/dinosaur.cc` (Modify: Remove calls to `PublishTelemetry()`)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Ensure zero compiler errors and zero references to `DummyTelemetry`.
  - Run both executables to verify clean connection UI and functional systems window.
* **Git Action**: Stage modified files and commit.

---

## 6. Verification & Test Matrix

| Test Case | Precondition | Action | Expected Result |
| :--- | :--- | :--- | :--- |
| **Clean Standalone Visualizer** | Visualizer launched without server | Launch `entt_visualizer` | Application starts cleanly with empty system graph and connection window open. No crashes. Shows `[No System Graph - Disconnected]`. |
| **Auto-Discovery & Auto-Open** | `entt_dino` running | Click "Connect" in visualizer table | Visualizer connects via TCP, "System Execution Order" window opens automatically, status shows `[Live Connected - Valid DAG]`. |
| **Graph Accuracy Verification** | Visualizer connected to `entt_dino` | Inspect systems table | Shows 8 systems, topological order #1..#8 matching Kahn's algorithm, RO/RW components, prerequisites/dependents. |
| **Filter & Detailed Inspector** | Connected | Filter by `"Transform"` or click `#5 systems::Sync` | Detailed inspector displays RO/RW components and causative dependency links. |
| **Disconnect & Cached Retention** | Visualizer connected | Click "Disconnect" or close `entt_dino` | Systems window retains graph data and displays `[Disconnected - Showing Cached State]`. |
| **Graceful Reconnect Lifecycle** | Visualizer disconnected | Reconnect to running `entt_dino` | Reconnects cleanly, status updates to `[Live Connected]`, latest snapshot refreshes. |
| **No Dummy Telemetry Remnants** | Codebase search | Grep for `DummyTelemetry` or `dummy_message` | 0 results found in all source and header files. |

---

## 7. Finalized Design Decisions

1. **Snapshot Delivery Cadence**:
   - **Decision**: **Event-Driven Delivery**. Snapshots are sent immediately upon handshake acceptance (sending the cached snapshot) and whenever `EntityManager::RebuildSystemGraph()` is triggered (e.g. during scene initialization or dynamic system registration). No periodic heartbeat overhead is incurred.
2. **Visualizer State on Disconnection**:
   - **Decision**: **Retain Cached Snapshot**. When disconnected from `entt_dino`, `entt_visualizer` preserves the last received system execution graph while rendering a yellow `[Disconnected - Showing Cached State]` banner, preventing jarring UI resets while clearly communicating connection state.
