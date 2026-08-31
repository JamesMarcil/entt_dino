# Implementation Plan: EnTT Sparse Set Telemetry & Delta-Encoded Socket Transmission

## 1. Overview & Objectives

This document specifies the technical architecture, delta encoding network protocol, client-side data model, and commit-by-commit atomic implementation plan for streaming real-time **EnTT Sparse Set & Packed Storage Pool** data over the socket connection from **`entt_dino`** (the instrumented game simulation) to **`entt_visualizer`** (the standalone inspection profiler).

### Problem Statement & Context
- In previous phases, the network foundation (`docs/network_connection_plan.md`) and system execution DAG streaming (`docs/system_telemetry_network_plan.md`) were established.
- `entt_dino` runs as a pure headless/windowed game simulation server, while `entt_visualizer` is the standalone Dear ImGui profiler.
- In `entt_visualizer`, the **"Sparse Set Visualizer"** window currently references an empty local `entt::registry`, unable to display the live internal sparse arrays, packed buffers, and $O(1)$ indirection paths of the running game.
- Unlike the static system DAG which updates only on scene transitions, sparse sets are highly dynamic—entities continuously spawn, move, collide, animate, and despawn (`swap_and_pop`) at 60 Hz.
- Transmitting full snapshots of all 19 storage pools and thousands of sparse indices on every frame would cause unnecessary CPU serialization overhead and excessive network traffic (~2–3 MB/s).

### Key Objectives
1. **Focus Exclusively on the Sparse Set Visualizer**:
   - Stream all EnTT storage pool summaries (Entity pool + 18 component pools), dense packed arrays with live component payload previews, sparse paged slots, and alive entity metadata required for the $O(1)$ indirection tracer.
2. **Delta Encoding Protocol (<95% Bandwidth Reduction)**:
   - Transmit a complete baseline **`SparseSetSnapshot`** upon initial connection handshake and scene reset.
   - Stream lightweight **`SparseSetDelta`** packets at 60 Hz containing only modified pool metadata, newly spawned/destroyed entities, swapped dense slots (`swap_and_pop`), and mutated component payload previews.
3. **Automatic Window Opening on Connection**:
   - In `entt_visualizer`, detect the `Disconnected -> Connected` edge transition and automatically set `show_sparse_set_window = true`.
4. **Decoupled Client-Side Replicated Model (`omg::SparseSetModel`)**:
   - Decouple `SparseSetVisualizer` from `entt::registry` so it renders entirely from a replicated, thread-safe `SparseSetModel` reconstructed from incoming deltas.
5. **Seamless Disconnect & State Retention**:
   - Retain the last known sparse set state upon disconnection with a `[Disconnected - Showing Cached State]` visual indicator, preventing UI resets.
6. **Zero Game Loop Hitching (0 ms wait)**:
   - Non-blocking delta extraction and lock-free/thread-safe handoff to `GameServer` ensure 0 ms frame drops in `entt_dino`.
7. **Strict Atomic & Incremental Execution**:
   - Every single commit must build cleanly for both `entt_dino` and `entt_visualizer` targets without warnings or errors.
   - Every change must be committed to the repository with structured commit messages.
   - The plan must be reviewed and approved before enactment.

---

## 2. Technical Architecture & Concurrency Model

```mermaid
flowchart TD
    subgraph DinoApp["entt_dino (Game Application Server)"]
        GameLoop["Game Main Loop (60 Hz)"]
        Registry["entt::registry\n(Entity Storage + 18 Component Pools)"]
        DeltaTracker["SparseSetDeltaTracker\n(Diffs Frame State vs Shadow Copy)"]
        DinoServer["GameServer\n(TCP Stream Manager :28889)"]
        DinoWorker["Dedicated Network Worker Thread"]
    end

    subgraph SocketLayer["TCP Socket Stream (:28889)"]
        BaselinePacket["Packet: MessageType::SparseSetSnapshot\n(Full Base State on Handshake)"]
        DeltaPacket["Packet: MessageType::SparseSetDelta\n(60 Hz Frame Deltas: ~100-300 bytes)"]
    end

    subgraph VisApp["entt_visualizer (Inspection Profiler)"]
        VisWorker["Dedicated Network Worker Thread"]
        VisClient["VisualizerClient\n(Packet Receiver & Deserializer)"]
        SparseModel["omg::SparseSetModel\n(Replicated In-Memory State)"]
        VisMain["Main Loop / Edge Detector\n(Auto-Opens Window on Connect)"]
        SparseUI["SparseSetVisualizer Window\n(Dual-Array & Indirection Tracer)"]
    end

    GameLoop -->|Mutates State| Registry
    GameLoop -->|Tick Delta Tracker| DeltaTracker
    Registry --> DeltaTracker
    DeltaTracker -->|Initial Snapshot / Delta| DinoServer
    DinoServer -->|Thread-Safe Handoff| DinoWorker
    DinoWorker ==>|Handshake Accept| BaselinePacket
    DinoWorker ==>|Continuous 60 Hz Stream| DeltaPacket
    BaselinePacket ==>|Recv & Decode| VisWorker
    DeltaPacket ==>|Recv & Decode| VisWorker
    VisWorker -->|Push to Queue| VisClient
    VisClient -->|ApplySnapshot / ApplyDelta| SparseModel
    VisMain -.->|On Connect: show_sparse_set_window = true| SparseUI
    SparseModel -->|Render Tables & Tracer| SparseUI
```

### 2.1 Concurrency & Zero-Overhead Guarantees
1. **Game Loop (`entt_dino`)**:
   - At the end of each game tick, `SparseSetDeltaTracker` inspects modified pools and active entities.
   - For unchanged pools, diffing is an $O(1)$ size/capacity/extent check.
   - For active entities with changing data (e.g. Dino position, obstacle scrolling), only the updated payload preview strings are generated and packed into a `SparseSetDeltaPayload`.
   - The payload is published to `GameServer` via thread-safe atomic pointer/mutex swap without blocking simulation progress.
2. **Network Worker Thread (`entt_dino`)**:
   - When a client connects and completes the handshake, `GameServer` sends the complete `SparseSetSnapshotPayload` baseline.
   - On subsequent ticks, the worker encodes and sends `SparseSetDeltaPayload` over the active TCP stream.
3. **Network Worker Thread (`entt_visualizer`)**:
   - Reads incoming framed TCP stream buffers, parses packet headers, and dispatches JSON payloads.
   - Pushes snapshots and deltas into `VisualizerClient`'s thread-safe queue.
4. **Visualizer UI Thread (`entt_visualizer`)**:
   - Polls `VisualizerClient::PollSparseSetUpdates(sparse_set_model)`.
   - `SparseSetModel` applies deltas incrementally ($O(\text{deltas})$), maintaining 60 FPS rendering smoothly.

---

## 3. Delta Encoding Protocol & Packet Specification

```mermaid
sequenceDiagram
    autonumber
    participant DinoGame as entt_dino (Game Loop)
    participant DinoNet as entt_dino (Network Worker)
    participant VisNet as entt_visualizer (Network Worker)
    participant VisModel as entt_visualizer (SparseSetModel)
    participant VisUI as entt_visualizer (UI Thread)

    Note over DinoNet,VisNet: 1. Handshake Phase
    VisNet->>DinoNet: Packet [HandshakeRequest]
    DinoNet-->>VisNet: Packet [HandshakeResponse]

    Note over DinoGame,VisModel: 2. Baseline Snapshot Transmission
    DinoGame->>DinoNet: Capture Full Snapshot (Seq #1)
    DinoNet->>VisNet: Packet [SparseSetSnapshot] (Seq #1, 19 Pools, All Entities & Slots)
    VisNet->>VisModel: ApplySnapshot(Snapshot #1)
    VisNet->>VisUI: Signal: Connection Established
    VisUI->>VisUI: Connection Edge -> show_sparse_set_window = true

    Note over DinoGame,VisUI: 3. Continuous Delta Streaming (60 Hz)
    loop Every Game Tick
        DinoGame->>DinoNet: Compute Delta (Seq #2, Base #1)
        DinoNet->>VisNet: Packet [SparseSetDelta] (Seq #2, 3 Payloads Changed, 0 Reorders)
        VisNet->>VisModel: ApplyDelta(Delta #2)
        VisModel->>VisUI: Render Live Dense Arrays & Indirection Path [Live Connected]
    end

    Note over DinoGame,VisUI: 4. Obstacle Despawn & swap_and_pop Event
    DinoGame->>DinoGame: Cactus Despawns -> swap_and_pop in Transform & Collider Pools
    DinoGame->>DinoNet: Compute Delta (Seq #3: Size -1, Slot 2 replaced with Slot 11)
    DinoNet->>VisNet: Packet [SparseSetDelta] (Seq #3, Tail Swap Mutation)
    VisNet->>VisModel: ApplyDelta(Delta #3) -> Immediate Visual swap_and_pop Reflection

    Note over VisNet,VisUI: 5. Disconnect Lifecycle
    VisNet->>VisUI: Connection Terminated
    VisUI->>VisUI: Retain SparseSetModel -> Render [Disconnected - Showing Cached State]
```

### 3.1 Network Protocol Message Types (`src/net/protocol.h`)
```cpp
enum class MessageType : uint16_t {
  Unknown = 0,
  DiscoveryBeacon = 1,
  HandshakeRequest = 16,
  HandshakeResponse = 17,
  SystemGraphSnapshot = 32,
  SparseSetSnapshot = 33,      // Full baseline sparse set snapshot
  SparseSetDelta = 34,         // Incremental delta frame update
  SparseSetResyncRequest = 35, // Client requests full baseline snapshot
  Ping = 48,
  Pong = 49,
  DisconnectNotice = 254,
  ErrorNotice = 255,
};
```

---

### 3.2 Data Transfer Objects (DTOs) & JSON Payloads (`src/net/packet.h`)

#### 1. Storage Pool Metadata DTO (`StoragePoolDto`)
```cpp
struct StoragePoolDto {
  uint32_t type_id{0};
  std::string type_name;
  uint8_t category{0};  // 0 = EntityStorage, 1 = DataComponent, 2 = TagComponent
  size_t size{0};
  size_t capacity{0};
  size_t extent{0};
  size_t page_size{4096};
  size_t allocated_pages{0};
  uint8_t policy{0};    // 0 = swap_and_pop, 1 = in_place, 2 = swap_only
  bool is_contiguous{true};
  size_t estimated_memory_bytes{0};

  nlohmann::json ToJson() const;
  static StoragePoolDto FromJson(const nlohmann::json& j);
};
```

#### 2. Dense Slot & Sparse Slot DTOs
```cpp
struct DenseSlotDto {
  size_t dense_index{0};
  uint32_t entity_id{0};
  uint32_t version{0};
  std::string tag_name;
  std::string payload_preview;
  bool is_linked{true};

  nlohmann::json ToJson() const;
  static DenseSlotDto FromJson(const nlohmann::json& j);
};

struct SparseSlotDto {
  uint32_t entity_id{0};
  bool is_alive_in_registry{false};
  bool is_assigned{false};
  size_t mapped_dense_index{0};
  uint32_t stored_version{0};
  bool version_matches{false};

  nlohmann::json ToJson() const;
  static SparseSlotDto FromJson(const nlohmann::json& j);
};

struct EntitySummaryDto {
  uint32_t id{0};
  uint32_t version{0};
  std::string tag_name;

  nlohmann::json ToJson() const;
  static EntitySummaryDto FromJson(const nlohmann::json& j);
};
```

#### 3. Full Baseline Snapshot Payload (`SparseSetSnapshotPayload`)
Sent on initial handshake acceptance:
```cpp
struct PoolSnapshotDto {
  StoragePoolDto summary;
  std::vector<DenseSlotDto> dense_slots;
  std::vector<SparseSlotDto> sparse_slots; // Populated for active extent chunks
};

struct SparseSetSnapshotPayload {
  uint64_t sequence_id{1};
  double timestamp{0.0};
  size_t total_alive_entities{0};
  size_t total_allocated_pages{0};
  std::vector<EntitySummaryDto> alive_entities;
  std::vector<PoolSnapshotDto> pools;

  nlohmann::json ToJson() const;
  static SparseSetSnapshotPayload FromJson(const nlohmann::json& j);
};
```

#### 4. Delta Frame Update Payload (`SparseSetDeltaPayload`)
Sent at 60 Hz (typically 100–300 bytes per frame):
```cpp
struct PoolDeltaDto {
  uint32_t type_id{0};
  bool metadata_changed{false};
  size_t new_size{0};
  size_t new_capacity{0};
  size_t new_extent{0};
  size_t new_allocated_pages{0};
  size_t new_estimated_memory_bytes{0};

  // Dense array slot mutations (updates, additions, swap_and_pop replacements)
  std::vector<DenseSlotDto> updated_dense_slots;

  // Sparse array slot mutations (only slots that gained/lost component or changed version)
  std::vector<SparseSlotDto> updated_sparse_slots;

  nlohmann::json ToJson() const;
  static PoolDeltaDto FromJson(const nlohmann::json& j);
};

struct SparseSetDeltaPayload {
  uint64_t sequence_id{0};
  uint64_t base_sequence_id{0};
  double timestamp{0.0};
  uint64_t frame_number{0};

  // Entity lifecycle changes:
  std::vector<EntitySummaryDto> spawned_entities;
  std::vector<uint32_t> destroyed_entity_ids;

  // Storage pool deltas (only pools with mutations in this frame):
  std::vector<PoolDeltaDto> pool_deltas;

  nlohmann::json ToJson() const;
  static SparseSetDeltaPayload FromJson(const nlohmann::json& j);
};
```

---

## 4. Client-Side Replicated Model (`omg::SparseSetModel`)

The `SparseSetModel` class resides in `src/core/sparse_set_model.h` and provides a completely decoupled in-memory replica of all storage pools. It eliminates any requirement for `entt_visualizer` to link game component headers or maintain a local `entt::registry`.

```cpp
namespace omg {

class SparseSetModel {
 public:
  SparseSetModel() = default;

  // Reset and rebuild from a full baseline snapshot:
  void ApplySnapshot(const net::SparseSetSnapshotPayload& snapshot);

  // Apply an incremental delta update:
  bool ApplyDelta(const net::SparseSetDeltaPayload& delta);

  // Query interface for SparseSetVisualizer:
  std::vector<StoragePoolSummary> GetPoolSummaries() const;
  bool GetPoolSummary(uint32_t type_id, StoragePoolSummary& out_summary) const;
  std::vector<DenseSlotInfo> GetDenseSlots(uint32_t type_id) const;
  std::vector<SparseSlotInfo> GetSparseChunk(uint32_t type_id, size_t chunk_index, size_t chunk_size = 64) const;
  IndirectionTrace TraceLookup(uint32_t type_id, uint32_t entity_id) const;
  std::vector<EntitySummaryDto> GetAliveEntities() const;
  size_t GetTotalAliveCount() const;
  size_t GetTotalAllocatedPages() const;
  uint64_t last_sequence_id() const { return last_sequence_id_; }
  double last_timestamp() const { return last_timestamp_; }
  bool has_data() const { return has_data_; }

 private:
  struct ReplicatedPool {
    StoragePoolSummary summary;
    std::vector<DenseSlotInfo> dense_slots;
    std::unordered_map<uint32_t, SparseSlotInfo> sparse_slots; // Fast lookup by Entity ID
  };

  mutable std::mutex model_mutex_;
  std::unordered_map<uint32_t, ReplicatedPool> pools_;
  std::vector<uint32_t> pool_order_; // Maintains consistent UI table ordering
  std::unordered_map<uint32_t, EntitySummaryDto> alive_entities_;
  uint64_t last_sequence_id_{0};
  double last_timestamp_{0.0};
  bool has_data_{false};
};

}  // namespace omg
```

---

## 5. UI / UX Specification & Dear ImGui Layout

### 5.1 Standalone `"Sparse Set Visualizer"` Window in `entt_visualizer`

```
+-----------------------------------------------------------------------------------------------------------------------+
| Sparse Set Visualizer                                                                                        [-] [x]  |
+-----------------------------------------------------------------------------------------------------------------------+
| Status: [ Live Connected ] (Green)  |  Storage Pools: 19  |  Alive Entities: 14  |  Allocated Pages: 21 (336 KB)       |
| Bandwidth: 0.28 KB/s (Delta 60 Hz)  |  Full Equivalent: 42.6 KB/s  |  Wire Reduction: 99.3%                           |
| [ Filter pools by name: __________________________________________________ ]  [ Tag Comps: Show (6) |v]  [ Clear ]    |
|=======================================================================================================================|
| STORAGE POOL OVERVIEW                                                                                                 |
| Type / Component Name             | Category | Size | Capacity | Extent | Pages | Policy       | Est. Memory | Action   |
|-----------------------------------|----------|------|----------|--------|-------|--------------|-------------|----------|
| [Entity Pool] (entt::entity)      | Entity   |   14 |       16 |   4096 | 1/1   | swap_and_pop |    16.12 KB | [Inspect]|
| > components::physics::Transform  | Data     |   12 |       16 |   4096 | 1/1   | swap_and_pop |    16.31 KB | [ACTIVE] |
| components::physics::RigidBody    | Data     |    1 |        4 |   4096 | 1/1   | swap_and_pop |    16.08 KB | [Inspect]|
| components::physics::Collider     | Data     |    8 |       16 |   4096 | 1/1   | swap_and_pop |    16.25 KB | [Inspect]|
| components::graphics::Sprite      | Data     |   14 |       16 |   4096 | 1/1   | swap_and_pop |    16.44 KB | [Inspect]|
| components::identifiers::Dino     | Tag      |    1 |        1 |   4096 | 1/1   | swap_and_pop |    16.00 KB | [Inspect]|
| components::identifiers::Enemy    | Tag      |    2 |        4 |   4096 | 1/1   | swap_and_pop |    16.01 KB | [Inspect]|
|=======================================================================================================================|
| SELECTED POOL: components::physics::Transform (Hash: 0x8C4F12A0) — 12 active elements                                  |
| Mode: swap_and_pop   |   Contiguous: Yes [100% packed]   |   Dense Cap: 16   |   Sparse Extent: 4096 (1 Page)          |
|-----------------------------------------------------------------------------------------------------------------------|
| DENSE PACKED ARRAY (`packed[i]`)                      | SPARSE PAGED ARRAY (`sparse[page][offset]`)                   |
| (Contiguous memory, iterated sequentially)            | (Paged lookup table: Entity ID -> Dense Index)                |
| View: [All Dense Elements (12)                    |v] | Page: [Page 0 (IDs 0..63 of 4096)                         |v] |
|-------------------------------------------------------|---------------------------------------------------------------|
| Index | Entity         | Payload Data Preview | Link  | Ent ID | Registry | Sparse Slot Value     | Version | Link    |
|-------|----------------|----------------------|-------|--------|----------|-----------------------|---------|---------|
| [ 0]  | #0 (v1) [Dino] | x:64 y:192 w:44 h:47 | -> #0 | #0     | Alive    | -> Packed[0]  (v1)    | v1 (OK) | <-- [0] |
| [ 1]  | #1 (v1) [Floor]| x:0  y:200 w:600 h:16| -> #1 | #1     | Alive    | -> Packed[1]  (v1)    | v1 (OK) | <-- [1] |
| [ 2]  | #2 (v1) [Enemy]| x:1180 y:200 w:17 h35| -> #2 | #2     | Alive    | -> Packed[2]  (v1)    | v1 (OK) | <-- [2] |
| [ 3]  | #3 (v1) [Enemy]| x:1420 y:200 w:34 h35| -> #3 | #3     | Alive    | -> Packed[3]  (v1)    | v1 (OK) | <-- [3] |
| [ 4]  | #4 (v1) [Cloud]| x:450 y:80  w:46 h:13| -> #4 | #4     | Alive    | -> Packed[4]  (v1)    | v1 (OK) | <-- [4] |
| [ 5]  | #5 (v1) [Cloud]| x:720 y:60  w:46 h:13| -> #5 | #5     | Alive    | -> Packed[5]  (v1)    | v1 (OK) | <-- [5] |
| [ 6]  | #6 (v1) [Star] | x:200 y:40  w:9  h:9 | -> #6 | #6     | Alive    | -> Packed[6]  (v1)    | v1 (OK) | <-- [6] |
| [ 7]  | #7 (v1) [Star] | x:550 y:30  w:9  h:9 | -> #7 | #7     | Alive    | -> Packed[7]  (v1)    | v1 (OK) | <-- [7] |
| [ 8]  | #8 (v1) [Moon] | x:800 y:30  w:20 h:40| -> #8 | #8     | Alive    | -> Packed[8]  (v1)    | v1 (OK) | <-- [8] |
| [ 9]  | #9 (v1) [Floor]| x:600 y:200 w:600 h16| -> #9 | #9     | Alive    | -> Packed[9]  (v1)    | v1 (OK) | <-- [9] |
| [10]  | #12(v1) [Enemy]| x:1800 y:200 w:17 h35| -> #12| #10    | Alive    | [ null / Unassigned ] | -       |         |
| [11]  | #13(v1) [Cloud]| x:950 y:70  w:46 h:13| -> #13| #11    | Alive    | [ null / Unassigned ] | -       |         |
|       |                |                      |       | #12    | Alive    | -> Packed[10] (v1)    | v1 (OK) | <-- [10]|
|       |                |                      |       | #13    | Alive    | -> Packed[11] (v1)    | v1 (OK) | <-- [11]|
|=======================================================================================================================|
| LIVE $O(1)$ INDIRECTION LOOKUP TRACER                                                                                 |
| Select Entity to Trace: [ Entity #2 (v1) [Enemy]                                                                   |v]|
|-----------------------------------------------------------------------------------------------------------------------|
| 1. Input Entity Handle:      Entity #2 (Index: 2, Version: 1)                                                          |
| 2. Paging Coordinates:       Page Index = 2 / 4096 = 0    |    Offset in Page = 2 % 4096 = 2                          |
| 3. Sparse Table Probe:       sparse[0][2] = Stored Value: 0x00010002 -> Target Dense Index = 2, Expected Version = 1  |
| 4. Version Check:            Registry Version (1) == Sparse Version (1) -> [✓ VALID MATCH]                            |
| 5. Dense Packed Array Jump:  packed[2] = Entity #2 (v1)                                                               |
| 6. Component Payload Read:   payload[2] -> position: { x: 1180, y: 200, w: 17, h: 35 }                                |
| 7. Indirection Invariant:    storage.contains(Entity #2) == true  &&  storage.index(Entity #2) == 2                   |
+-----------------------------------------------------------------------------------------------------------------------+
```

### 5.2 Window State & Connection Lifecycle
- **Disconnected (No prior data)**:
  Shows yellow banner: `[Disconnected - Waiting for entt_dino connection]`. Pool overview and dual array show placeholders.
- **Live Connected**:
  Shows green badge: `[Live Connected - Delta Streaming 60 Hz]`. Real-time updates populate tables smoothly.
- **Disconnected (Cached State Retained)**:
  Shows yellow banner: `[Disconnected - Showing Cached State from seq #1420]`. Tables remain populated for offline inspection.

---

## 6. Atomic & Incremental Implementation Plan (Commit-by-Commit)

Each step represents a self-contained, individually compilable unit of work that keeps both `entt_dino` and `entt_visualizer` building with zero compiler warnings or errors.

```mermaid
graph TD
    S1["Step 1: SparseSet DTOs, Protocols & JSON Serialization<br/>(feat(net): define SparseSet snapshot and delta DTOs)"] --> S2["Step 2: Client-Side Replicated SparseSetModel<br/>(feat(core): implement SparseSetModel for delta reconstruction)"]
    S2 --> S3["Step 3: Server-Side Snapshot & Delta Tracking in entt_dino<br/>(feat(core,net): implement sparse set delta tracking in GameServer)"]
    S3 --> S4["Step 4: Decouple SparseSetVisualizer & Ingest Deltas in Client<br/>(feat(vis): decouple SparseSetVisualizer and receive live deltas)"]
    S4 --> S5["Step 5: Main Loop Integration & Auto-Open Window<br/>(feat(app): integrate live sparse set streaming and auto-open window)"]
```

---

### Step 1: Define `SparseSetSnapshot` and `SparseSetDelta` DTOs, Protocols & JSON Serialization
* **Commit Message**: `feat(net): define SparseSet snapshot and delta DTOs and serialization`
* **Objective**: Introduce the network packet data structures, `MessageType` enums, and JSON serialization/deserialization for full sparse set snapshots and incremental delta frames.
* **Files Affected**:
  - `src/net/protocol.h` (Modify: Add `MessageType::SparseSetSnapshot = 33`, `SparseSetDelta = 34`, `SparseSetResyncRequest = 35`)
  - `src/net/packet.h` (Modify: Declare `StoragePoolDto`, `DenseSlotDto`, `SparseSlotDto`, `EntitySummaryDto`, `PoolSnapshotDto`, `SparseSetSnapshotPayload`, `PoolDeltaDto`, `SparseSetDeltaPayload`)
  - `src/net/packet.cc` (Modify: Implement `ToJson()` and `FromJson()` methods for all new DTOs)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both `entt_dino.exe` and `entt_visualizer.exe` build with 0 errors and 0 warnings.
* **Git Action**: Stage modified files and commit.

---

### Step 2: Implement Replicated Client-Side `SparseSetModel`
* **Commit Message**: `feat(core): implement SparseSetModel for client-side state reconstruction from deltas`
* **Objective**: Create `omg::SparseSetModel` to maintain an in-memory replica of all storage pools, dense arrays, sparse chunks, and active entities reconstructed from network snapshots and deltas.
* **Files Affected**:
  - `src/core/sparse_set_model.h` (New)
  - `src/core/sparse_set_model.cc` (New)
* **Key Features**:
  - `ApplySnapshot(const SparseSetSnapshotPayload&)`: Replaces entire local model with fresh baseline.
  - `ApplyDelta(const SparseSetDeltaPayload&)`: Updates only modified pools, applies `swap_and_pop` mutations, adds/removes entities, and updates changed payload previews.
  - Exposes thread-safe query APIs: `GetPoolSummaries()`, `GetDenseSlots()`, `GetSparseChunk()`, `TraceLookup()`, `GetAliveEntities()`.
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both targets compile cleanly.
* **Git Action**: Stage new files and commit.

---

### Step 3: Implement Server-Side Snapshot Extraction & Delta Tracking in `entt_dino`
* **Commit Message**: `feat(core,net): implement server-side sparse set snapshot generation and delta tracking`
* **Objective**: Implement `SparseSetDeltaTracker` in `entt_dino` to capture baseline snapshots and compute lightweight per-frame delta updates by comparing active entity states and pool sizes against a shadow copy.
* **Files Affected**:
  - `src/core/sparse_set_delta_tracker.h` (New)
  - `src/core/sparse_set_delta_tracker.cc` (New)
  - `src/net/game_server.h` (Modify: Add `PublishSparseSetSnapshot()`, `PublishSparseSetDelta()`, cached baseline storage, and client resync handling)
  - `src/net/game_server.cc` (Modify: Transmit `SparseSetSnapshot` immediately after `HandshakeResponse`, and stream `SparseSetDelta` packets during active connection)
  - `src/core/game.h` & `src/core/game.cc` (Modify: Instantiate `SparseSetDeltaTracker` and publish deltas on each game tick)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `entt_dino.exe` and ensure it runs smoothly at 60 FPS without memory leaks or stutter.
* **Git Action**: Stage modified and new files and commit.

---

### Step 4: Decouple `SparseSetVisualizer` & Ingest Deltas in `VisualizerClient`
* **Commit Message**: `feat(vis): decouple SparseSetVisualizer and receive live sparse set deltas over socket`
* **Objective**: Enable `VisualizerClient` to receive `SparseSetSnapshot` and `SparseSetDelta` packets, update `SparseSetModel`, and refactor `SparseSetVisualizer` to render from `SparseSetModel` instead of taking `const entt::registry&`.
* **Files Affected**:
  - `src/net/visualizer_client.h` (Modify: Add thread-safe snapshot/delta receiver queues and `PollSparseSetUpdates(SparseSetModel& model)`)
  - `src/net/visualizer_client.cc` (Modify: Handle `MessageType::SparseSetSnapshot` and `MessageType::SparseSetDelta` in `ProcessIncomingStreamData`)
  - `src/core/sparse_set_visualizer.h` (Modify: Update `Render` signature to `void Render(const SparseSetModel& model, bool is_connected, bool* is_open = nullptr)`)
  - `src/core/sparse_set_visualizer.cc` (Modify: Render tables, dual array views, and indirection tracer from `SparseSetModel` with connection state banners and bandwidth reduction metrics)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Both targets compile cleanly with zero errors.
* **Git Action**: Stage modified files and commit.

---

### Step 5: Visualizer Main Loop Integration & Auto-Open Sparse Set Window
* **Commit Message**: `feat(app): integrate live sparse set streaming and auto-open window in entt_visualizer`
* **Objective**: Hook `SparseSetModel` into `src/entt_visualizer_main.cc`, poll incoming updates each frame, detect connection edge to automatically open the Sparse Set Visualizer window on connect, and remove unused mock registry dependencies.
* **Files Affected**:
  - `src/entt_visualizer_main.cc` (Modify: Instantiate `omg::SparseSetModel sparse_set_model;`, poll updates via `visualizer_client.PollSparseSetUpdates(sparse_set_model);`, auto-open `show_sparse_set_window = true;` on `is_connected && !was_connected`, and pass model to `sparse_set_visualizer.Render`)
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `bin/Debug/entt_dino.exe` and `bin/Debug/entt_visualizer.exe`.
  - In `entt_visualizer`, click `"Connect"` to `entt_dino`:
    1. Confirm the `"Sparse Set Visualizer"` window opens automatically upon establishing connection.
    2. Confirm all 19 storage pools appear in the Overview table with live active element counts.
    3. Select `components::physics::Transform` and observe the Dino entity (#0), floor tiles, and moving obstacles.
    4. Confirm that as obstacles spawn and move, only modified dense payloads update dynamically.
    5. Test the $O(1)$ Indirection Tracer on active entities.
    6. Disconnect `entt_dino` and confirm the window preserves cached state with the yellow `[Disconnected - Showing Cached State]` banner.
* **Git Action**: Stage modified files and commit.

---

## 7. Verification & Quality Assurance Checklist

| Test Case | Precondition | Action | Expected Result |
| :--- | :--- | :--- | :--- |
| **Standalone Launch (Offline)** | No server running | Launch `entt_visualizer.exe` | Visualizer starts cleanly. Sparse Set window (if opened manually) shows `[Disconnected - Waiting for entt_dino connection]`. No crashes. |
| **Auto-Discovery & Auto-Open** | `entt_dino` running | Click "Connect" in visualizer table | TCP connection established. `"Sparse Set Visualizer"` window opens automatically. Status displays `[Live Connected - Delta Streaming 60 Hz]`. |
| **Baseline Snapshot Accuracy** | Connected to `entt_dino` | Inspect Storage Pools table | 19 pools displayed (Entity pool + 18 component pools) matching `entt_dino` sizes, capacities, and extents. |
| **Delta Bandwidth Efficiency** | Connected in steady state | Inspect bandwidth metric | Packet size is < 300 bytes per frame (< 20 KB/s total at 60 Hz). Wire reduction > 95%. |
| **Dynamic `swap_and_pop` Reflection** | Gameplay running | Obstacle despawns | Obstacle entry is removed from dense array, tail entity relocates to dense index, sparse pointers update immediately. |
| **Indirection Tracer Verification** | Connected | Select Entity #0 [Dino] in Tracer | Tracer displays accurate Page (0), Offset (0), Dense Index (0), Version check (v1 == v1), and component payload preview (`x:64 y:192...`). |
| **Disconnect & Cached Retention** | Connected | Disconnect socket or kill `entt_dino` | Visualizer transitions to `[Disconnected - Showing Cached State from seq #N]`. Data remains intact for inspection. |
| **Reconnection & Resync** | Disconnected | Reconnect to running `entt_dino` | Fresh baseline snapshot is received, sequence ID increments, and delta streaming resumes seamlessly. |
| **Continuous Clean Compilation** | At every single step | `cmake --build build --config Debug` | Both `entt_dino` and `entt_visualizer` compile with 0 errors and 0 warnings. |

---

## 8. Finalized Design Decisions & Clarifications

The following architectural decisions have been confirmed and incorporated into the design:

1. **Automatic Window Opening on Connection**:
   - **Confirmed**: When `entt_visualizer` connects to `entt_dino` (`is_connected && !was_connected`), **both** the `"Sparse Set Visualizer"` and `"System Execution Order"` windows will automatically open (`show_sparse_set_window = true; show_system_order_window = true;`).
2. **Delta Streaming Cadence**:
   - **Confirmed**: Stream delta packets on every game tick at **60 Hz**.
   - If no entities moved or mutated in a tick, delta is transmitted as a minimal heartbeat frame (~40 bytes).
3. **Resync Trigger & Recovery**:
   - **Confirmed**: If `VisualizerClient` detects a sequence discrepancy (`delta.base_sequence_id != last_sequence_id_`) or upon game scene reset/restart, it immediately sends a `MessageType::SparseSetResyncRequest` packet to `GameServer` to receive a fresh full baseline snapshot.
4. **Decoupled Model Architecture (`omg::SparseSetModel`)**:
   - **Confirmed**: `SparseSetVisualizer` no longer requires an `entt::registry` reference on the visualizer application. All UI queries and tracer computations are served directly by `omg::SparseSetModel`.
5. **State Retention on Disconnection**:
   - **Confirmed**: When disconnected from `entt_dino`, `SparseSetModel` preserves the last known snapshot and delta state, displaying a yellow `[Disconnected - Showing Cached State from seq #N]` banner for offline debugging and inspection.

---

## 9. Approval & Sign-Off

> [!NOTE]
> **Status: APPROVED**
> The architectural design, delta encoding protocol, `SparseSetModel` replication layer, 60 Hz streaming cadence, automatic dual window opening, and 5-stage atomic commit plan have been approved and are ready for implementation.
