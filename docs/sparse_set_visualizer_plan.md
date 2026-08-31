# Implementation Plan: ImGui Visualization of EnTT Sparse Sets & Packed Storage Pools

## 1. Overview & Objectives

This document specifies the technical architecture, data sourcing, UI/UX specification, and atomic implementation plan for creating an interactive **Dear ImGui visualization of EnTT sparse set data structures and packed storage pools** within `entt_dino`.

### Problem Statement & Context
The `entt_dino` simulation relies heavily on EnTT's core data structure: the **Sparse Set** (`entt::basic_sparse_set` and `entt::basic_storage`).
- The **Entity Inspector** window visualizes the high-level entity-to-component hierarchy.
- The **System Execution Order** window visualizes the topological DAG of system scheduling and data-access constraints.
- However, there is currently no visualization into the **internal dual-array storage mechanics** that empower EnTT's cache efficiency, $O(1)$ membership testing, $O(1)$ random access, and contiguous iteration.

This visualizer provides complete transparency into the sparse and packed arrays backing all component pools and the registry entity pool.

### Key Objectives
1. **Direct EnTT Storage Introspection (No Overhead)**: Extract internal state directly from `entt::registry` and `entt::basic_sparse_set` (`registry.storage()`, `storage.data()`, `storage.index()`, `storage.contains()`, `storage.extent()`, `storage.capacity()`, `storage.policy()`) without requiring any runtime modifications to game simulation code.
2. **Dedicated Read-Only Window**: Implement an independent Dear ImGui window titled `"Sparse Set Visualizer"` rendered alongside `"System Execution Order"` and `"Entity Inspector"`, with its own toggle and close button.
3. **Dual-Array Interactive Inspection**:
   - **Packed (Dense) Array View**: Display the contiguous vector of active entities (`packed[0..size-1]`) and their associated component payload data.
   - **Sparse Paged Array View**: Display the paged lookup table indexed by Entity ID (`sparse[page][offset]`), indicating whether each slot maps to a dense index or is unassigned (`null`).
   - **Bidirectional Cross-Highlighting**: Selecting or hovering over a dense slot highlights the corresponding sparse entity ID cell, and clicking a sparse entity ID cell highlights the dense slot.
4. **Step-by-Step Indirection & Lookup Tracer**:
   - Provide an interactive query widget where any Entity ID can be entered or selected to visually trace the exact $O(1)$ lookup pathway:
     $$\text{Entity ID } E \xrightarrow{\text{Paging}} \text{Page } P, \text{Offset } O \xrightarrow{\text{Sparse Table}} \text{Dense Index } I \ (\& \text{ Version Match}) \xrightarrow{\text{Dense Buffer}} \text{Component Payload } C$$
5. **Storage Pool Overview & Memory Diagnostics**:
   - Present a master table of all storage pools (Entity pool + 18 component pools) detailing active count, capacity, extent, allocated pages, deletion policy (`swap_and_pop`), and memory utilization.
6. **Strict Read-Only Guarantee**: Ensure zero mutation to game simulation state.
7. **Atomic, Incremental Implementation**: Structure the work into clean, compilable, self-contained git commits where the application builds and runs cleanly at every stage.

---

## 2. Technical Architecture & EnTT Built-in Integration

```mermaid
flowchart TD
    subgraph Registry["entt::registry"]
        EP["Entity Storage Pool: basic_sparse_set&lt;entity&gt;"]
        CP["Component Storage Pools: basic_storage&lt;Entity, Type&gt;"]
    end

    subgraph EnTTSparseSet["EnTT Sparse Set Anatomy (per pool)"]
        SparseArray["Sparse Array (Paged)\nstd::vector&lt;Entity*&gt;\nIndex = Entity ID\nValue = Dense Index + Version"]
        PackedArray["Packed Entity Array (Dense)\nstd::vector&lt;Entity&gt;\nContiguous active entities"]
        PayloadArray["Payload Data Array (Dense)\nstd::vector&lt;Type&gt; / Paged\nAligned 1:1 with Packed Array"]
    end

    subgraph Introspection["omg::SparseSetIntrospector"]
        ScanPools["Scan All Pools (registry.storage())"]
        ExtractDense["Extract Dense Elements (storage.data(), storage[i])"]
        QuerySparse["Probe Sparse Slots (storage.contains(e), storage.index(e))"]
        TraceInd["Trace Lookup Indirection (ID -> Page -> Dense -> Payload)"]
    end

    subgraph Formatting["omg::ComponentInspector"]
        FmtComp["Format Component Payloads (Read-Only Preview)"]
    end

    subgraph UI["omg::SparseSetVisualizer (Dear ImGui)"]
        PoolTable["Storage Pool Selector & Memory Overview"]
        DualPane["Dual-Array Visualizer (Packed vs Sparse Paged)"]
        TracePanel["Interactive Indirection Tracer"]
        MemMetrics["Memory & Density Diagnostics"]
    end

    Registry --> EnTTSparseSet
    EnTTSparseSet --> Introspection
    Introspection --> UI
    Formatting --> UI
```

### 2.1 EnTT Sparse Set Anatomy & Paging Mechanics

EnTT uses a customized, paged sparse set architecture (`entt::basic_sparse_set` in `<entt/entity/sparse_set.hpp>`):

1. **Entity Identifier Representation**:
   - `entt::entity` is an integral type (32-bit unsigned integer).
   - Index part: `entt::to_entity(entity)` (lower bits, identifying the slot).
   - Version part: `entt::to_version(entity)` (upper bits, tracking generation for recycled slots).
   - Sentinel values: `entt::null` (unassigned slot) and `entt::tombstone` (deleted slot in `in_place` deletion policy).

2. **The Sparse Paged Array (`sparse`)**:
   - Rather than allocating a single monolithic array sized to the maximum possible entity ID, EnTT pages the sparse array.
   - **Page Size**: `traits_type::page_size` (default `ENTT_SPARSE_PAGE_SIZE = 4096` elements for standard 32-bit entities).
   - **Indexing Math**:
     $$\text{pos} = \text{to\_entity}(E)$$
     $$\text{page} = \lfloor \text{pos} / \text{page\_size} \rfloor$$
     $$\text{offset} = \text{pos} \pmod{\text{page\_size}}$$
   - **Page Allocation**: `sparse` is a `std::vector<Entity*>`. If no entity within a page range has ever received a component, `sparse[page]` is `nullptr` (zero memory consumed for that page range).
   - **Stored Value**: When active, `sparse[page][offset]` stores `traits_type::combine(dense_idx, to_integral(E))`.

3. **The Packed (Dense) Entity Array (`packed`)**:
   - Contiguous `std::vector<Entity>` holding all active entities possessing the component.
   - Size: `storage.size()`.
   - Capacity: `storage.capacity()`.
   - Element access: `storage[i]` or `storage.data()[i]` for $i \in [0, \text{size})$.

4. **The Component Payload Array (`payload`)**:
   - In `entt::basic_storage<Entity, Type>`, the component instances are packed sequentially, matching `packed[i]` at dense index $i$.
   - For **Tag Components** (empty structs like `components::identifiers::Dino`), no payload array is allocated; only the sparse set entity membership is tracked.

5. **Indirection & Verification Invariant**:
   - For any entity $E$ with component:
     $$\text{sparse}[\text{to\_entity}(E)] \implies \text{dense\_index } i$$
     $$\text{packed}[i] \equiv E$$
     $$\text{payload}[i] \equiv \text{Component Data for } E$$

---

## 3. Comprehensive Data Sources Mapping

Every visual element rendered in the `"Sparse Set Visualizer"` is mapped to its exact C++ data source:

| UI Section / Element | Display Format | C++ Data Type | Exact Source / Extraction Method |
| :--- | :--- | :--- | :--- |
| **Window Header** | Text Header | `const char*` | `"Sparse Set Visualizer"` in `ImGui::Begin()` |
| **Total Storage Pools** | Metric badge | `size_t` | `std::distance(registry.storage().cbegin(), registry.storage().cend()) + 1` (includes entity pool) |
| **Total Alive Entities** | Metric badge | `size_t` | `registry.storage<entt::entity>()->size()` |
| **Total Allocated Sparse Pages** | Metric badge | `size_t` | Sum of non-null sparse pages across all pools ($\sum \lceil \text{extent} / \text{page\_size} \rceil$) |
| **Pool Component Name** | Monospace text | `std::string_view` | `storage.info().name()` (e.g. `components::physics::Transform`) or `"[Entity Pool]"` |
| **Pool Type ID / Hash** | Hex badge | `entt::id_type` | `storage.info().hash()` |
| **Pool Category** | Tag badge | `const char*` | `"Entity Storage"`, `"Tag Component"` (`is_tag`), or `"Data Component"` |
| **Dense Size (Active Elements)**| Integer | `size_t` | `storage.size()` |
| **Dense Capacity** | Integer | `size_t` | `storage.capacity()` |
| **Sparse Extent** | Integer | `size_t` | `storage.extent()` |
| **Allocated Pages Count** | Fraction string | `std::string` | `(storage.extent() / page_size)` pages allocated |
| **Deletion Policy** | Enum string | `deletion_policy` | `storage.policy()` $\rightarrow$ `"swap_and_pop"`, `"in_place"`, `"swap_only"` |
| **Contiguous Status** | Boolean icon | `bool` | `storage.contiguous()` ? `"Packed (Dense)"` : `"Fragmented"` |
| **Memory Footprint Estimate** | Byte size string | `size_t` | Calculated: $\text{Dense Bytes} + \text{Sparse Page Bytes} + \text{Payload Bytes}$ |
| **Packed Array Slot Index** | `[0]`, `[1]`, ... | `size_t` | Dense array index $i \in [0, \text{size})$ |
| **Packed Array Entity ID** | `Entity #ID (v<ver>)` | `entt::entity` | `storage[i]` / `entt::to_entity(storage[i])`, `entt::to_version(storage[i])` |
| **Packed Array Entity Tag** | Colored badge | `std::string` | `EntityIntrospector::GetEntityTag(registry, storage[i])` |
| **Packed Array Payload Preview** | Monospace summary | `std::string` | Extracted via `ComponentInspector` delegate (e.g. `pos: {64, 192, 44, 47}`) |
| **Packed $\rightarrow$ Sparse Validation** | Status indicator | `bool` | `storage.contains(storage[i]) && storage.index(storage[i]) == i` |
| **Sparse Slot Entity ID** | `#0`, `#1`, ... | `uint32_t` | Entity ID index $E \in [0, \text{max\_probe\_id})$ |
| **Sparse Slot Active State** | Boolean / Color | `bool` | `storage.contains(entity)` |
| **Sparse Slot Mapped Index** | Integer / `null` | `size_t` / sentinel | `storage.contains(entity) ? std::to_string(storage.index(entity)) : "null"` |
| **Sparse Slot Version** | Integer / `-` | `uint32_t` | `entt::to_version(storage.current(entity))` |
| **Live Indirection Target ID** | Combo / Input | `uint32_t` | Selected entity ID |
| **Tracer Page & Offset** | Numeric display | `uint32_t` | `Page = ID / 4096`, `Offset = ID % 4096` |
| **Tracer Sparse Lookup Result** | Hex / Int | `size_t` | `storage.index(target_entity)` |
| **Tracer Version Check** | Match status | `bool` | `registry.current(target_entity) == storage.current(target_entity)` |
| **Tracer Dense Lookup Result** | Entity handle | `entt::entity` | `storage[dense_index]` |
| **Tracer Payload Result** | Key-value table | `void*` / POD | `ComponentInspector::RenderComponent(registry, target_entity, type_id)` |

---

## 4. UI / UX Design Specification & ASCII Mockups

### 4.1 Master Window Layout Mockup

```
+-----------------------------------------------------------------------------------------------------------------------+
| Sparse Set Visualizer                                                                                        [-] [x]  |
+-----------------------------------------------------------------------------------------------------------------------+
| Storage Pools: 19   |   Alive Entities: 14   |   Page Size: 4096 entities (16 KB/page)   |   Total Allocated Pages: 21 |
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
|       |                |                      |       | #14..63| Free/Dead| [ null / Unassigned ] | -       |         |
|=======================================================================================================================|
| LIVE $O(1)$ INDIRECTION LOOKUP TRACER                                                                                 |
| Select Entity to Trace: [ Entity #2 (v1) [Enemy]                                                                   |v]|
|-----------------------------------------------------------------------------------------------------------------------|
| 1. Input Entity Handle:      Entity #2 (Index: 2, Version: 1)                                                          |
| 2. Paging Coordinates:       Page Index = 2 / 4096 = 0    |    Offset in Page = 2 % 4096 = 2                          |
| 3. Sparse Table Probe:       sparse[0][2] = Stored Value: 0x00010002 -> Target Dense Index = 2, Expected Version = 1  |
| 4. Version Check:            Registry Version (1) == Sparse Version (1) -> [✓ VALID MATCH]                            |
| 5. Dense Packed Array Jump:  packed[2] = Entity #2 (v1)                                                               |
| 6. Component Payload Read:   payload[2] -> position: { x: 1180, y: 200, w: 17, h: 35 } (SDL_Rect)                    |
| 7. Indirection Invariant:    storage.contains(Entity #2) == true  &&  storage.index(Entity #2) == 2                   |
+-----------------------------------------------------------------------------------------------------------------------+
```

### 4.2 Interactive Cross-Highlighting Rules
1. **Dense $\rightarrow$ Sparse Highlighting**:
   - Hovering or clicking row `[i]` in the Dense Packed Array highlights `Entity #ID` in the Sparse Paged Array with a distinct gold/yellow border and auto-scrolls the sparse view to that entity's page.
2. **Sparse $\rightarrow$ Dense Highlighting**:
   - Hovering or clicking an assigned slot in the Sparse Paged Array highlights dense row `[i]` in the Dense Packed Array.
3. **Color-Coded Semantics**:
   - **Green**: Player `Dino` entity.
   - **Red**: `Enemy` obstacle entities.
   - **Sky Blue**: `Cloud` background entities.
   - **Orange / Yellow**: `Floor` terrain entities.
   - **Gold**: `Moon` / `Star` night elements.
   - **Cyan**: Dense array indices and pointers (`[0]`, `[1]`, `packed[i]`).
   - **Magenta / Purple**: Sparse slots and page coordinates (`sparse[0][offset]`).
   - **Grayed-out / Disabled**: Unassigned sparse slots (`null`) or inactive entity slots.

---

## 5. Atomic & Incremental Implementation Plan (Commit-by-Commit)

Each commit is structured as an isolated, logically coherent, buildable unit that guarantees the application compiles without errors and passes all verifications at every step.

```mermaid
graph TD
    C1["Commit 1: Core SparseSetIntrospector API"] --> C2["Commit 2: SparseSetVisualizer ImGui Window"]
    C2 --> C3["Commit 3: Dinosaur Scene & Render Loop Integration"]
```

---

### Commit 1: Implement `SparseSetIntrospector` Data Aggregator
* **Commit Message**: `feat(core): implement SparseSetIntrospector for querying EnTT storage pool internals`
* **Objective**: Build the non-visual data introspection layer that queries `entt::registry`, inspects `basic_sparse_set` instances, extracts dense/sparse slot mappings, computes page statistics, and resolves live indirection traces.
* **Files Affected**:
  - `src/core/sparse_set_introspector.h` (New)
  - `src/core/sparse_set_introspector.cc` (New)
* **Key Structures & Methods**:
  ```cpp
  namespace omg {

  enum class StorageCategory {
    EntityStorage,
    DataComponent,
    TagComponent
  };

  struct StoragePoolSummary {
    entt::id_type type_id{0};
    std::string_view type_name;
    StorageCategory category{StorageCategory::DataComponent};
    size_t size{0};
    size_t capacity{0};
    size_t extent{0};
    size_t page_size{0};
    size_t allocated_pages{0};
    entt::deletion_policy policy{entt::deletion_policy::swap_and_pop};
    bool is_contiguous{true};
    size_t estimated_memory_bytes{0};
  };

  struct DenseSlotInfo {
    size_t dense_index{0};
    entt::entity entity{entt::null};
    uint32_t entity_id{0};
    uint32_t version{0};
    std::string tag_name;
    std::string payload_preview;
  };

  struct SparseSlotInfo {
    uint32_t entity_id{0};
    bool is_alive_in_registry{false};
    bool is_assigned{false};
    size_t mapped_dense_index{0};
    uint32_t stored_version{0};
    bool version_matches{false};
  };

  struct IndirectionTrace {
    entt::entity target_entity{entt::null};
    uint32_t entity_id{0};
    uint32_t entity_version{0};
    size_t page_index{0};
    size_t offset_in_page{0};
    bool has_page{false};
    bool is_contained{false};
    size_t dense_index{0};
    uint32_t sparse_version{0};
    bool version_valid{false};
    entt::entity dense_entity{entt::null};
    std::string payload_preview;
  };

  class SparseSetIntrospector {
   public:
    static std::vector<StoragePoolSummary> InspectPools(const entt::registry& registry);
    static std::vector<DenseSlotInfo> InspectDenseArray(
        const entt::registry& registry, entt::id_type type_id);
    static std::vector<SparseSlotInfo> InspectSparsePage(
        const entt::registry& registry, entt::id_type type_id, size_t page_index, size_t page_range_count = 64);
    static IndirectionTrace TraceLookup(
        const entt::registry& registry, entt::id_type type_id, entt::entity entity);
    static size_t GetTotalAllocatedPages(const entt::registry& registry);
  };

  }  // namespace omg
  ```
* **Verification**:
  - Run `cmake --build build --config Debug` to verify that `SparseSetIntrospector` compiles cleanly with zero errors or warnings.

---

### Commit 2: Implement `SparseSetVisualizer` Dear ImGui Window
* **Commit Message**: `feat(ui): implement SparseSetVisualizer window with dual-array and indirection tracing`
* **Objective**: Create the Dear ImGui rendering component that draws the storage pool overview table, the side-by-side dense packed and sparse paged arrays with cross-highlighting, and the live indirection tracer.
* **Files Affected**:
  - `src/core/sparse_set_visualizer.h` (New)
  - `src/core/sparse_set_visualizer.cc` (New)
* **Key Features**:
  1. Window declaration: `void Render(const entt::registry& registry, bool* is_open = nullptr);`.
  2. Top summary bar with total pools, alive entities, page size (4096), and total allocated pages.
  3. Filterable and sortable Storage Pool Overview table:
     - Component name, category, size, capacity, extent, pages, deletion policy, estimated memory, and an `[Inspect]` selection button.
  4. Side-by-side Dual-Array Inspector for the selected pool:
     - **Left Pane**: Dense Packed Array table displaying `[Index]`, `Entity #ID (v<ver>)`, `Tag`, `Payload Preview`, and `Sparse Link`.
     - **Right Pane**: Sparse Paged Array table with a page selector (displaying chunks of entity IDs, e.g. IDs 0..63), showing `Entity ID`, `Registry State`, `Sparse Slot Value`, `Version Match`, and `Dense Link`.
     - Cross-hover and cross-click selection synchronization.
  5. Live Indirection Lookup Tracer:
     - Dropdown / picker for active entities.
     - Step-by-step resolution box showing math formulas, sparse table probing, version verification, and final component payload extraction.
  6. Memory & packing efficiency metrics.
* **Verification**:
  - Run `cmake --build build --config Debug` to ensure all ImGui rendering logic compiles cleanly.

---

### Commit 3: Integrate `SparseSetVisualizer` into `Dinosaur` Scene & Main Loop
* **Commit Message**: `feat(scenes): display Sparse Set Visualizer ImGui window in Dinosaur scene`
* **Objective**: Hook `SparseSetVisualizer` into `scenes::Dinosaur` alongside the existing `"System Execution Order"` and `"Entity Inspector"` windows.
* **Files Affected**:
  - `src/scenes/dinosaur.h` (Modify)
  - `src/scenes/dinosaur.cc` (Modify)
* **Changes**:
  1. Add `#include "core/sparse_set_visualizer.h"` in `src/scenes/dinosaur.h`.
  2. Add member `omg::SparseSetVisualizer sparse_set_visualizer_;` and `bool show_sparse_set_window_{true};` to `scenes::Dinosaur`.
  3. In `scenes::Dinosaur::Render()`, call:
     ```cpp
     sparse_set_visualizer_.Render(*entity_manager_.registry(), &show_sparse_set_window_);
     ```
  4. Verify that all 3 custom debug windows (`"System Execution Order"`, `"Entity Inspector"`, `"Sparse Set Visualizer"`) render independently with their own window positions and close toggles.
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `bin/Debug/entt_dino.exe`.
  - Validate live behavior:
    * As obstacles (Cacti, Pterodactyls) and clouds spawn, watch their entries push onto the dense packed array.
    * As obstacles despawn, observe `swap_and_pop` in real-time (last element moved to fill deleted slot, sparse pointers updated).
    * Switch between different component pools (`Transform`, `Collider`, `Sprite`, `Score`, `Dino`) and verify data accuracy.
    * Test the Indirection Tracer on the Dino player entity and spawned enemies.

---

## 6. Verification & Quality Assurance Checklist

- [ ] **EnTT Direct Compliance**: Uses native `entt::registry::storage()`, `entt::basic_sparse_set`, and `entt::type_info` directly with zero custom reflection or third-party graph dependencies.
- [ ] **Strict Read-Only Guarantee**: Introspection methods take `const entt::registry&` and execute zero mutating operations on pools or entities.
- [ ] **Window Independence**: `"Sparse Set Visualizer"` is rendered in its own `ImGui::Begin()` / `ImGui::End()` block with an independent close toggle and opens by default alongside existing visualizers.
- [ ] **Live Dynamic Updates**: Spawning and despawning of entities in gameplay dynamically update dense array sizes and sparse slot states in real time.
- [ ] **`swap_and_pop` Demonstration**: Removing an entity visibly relocates the tail entity to the freed dense index and updates sparse indirection immediately.
- [ ] **Indirection Tracer Accuracy**: The step-by-step lookup math ($\text{ID} \rightarrow \text{Page} \rightarrow \text{Dense Index} \rightarrow \text{Payload}$) precisely mirrors EnTT's internal `storage.index()` and `storage.value()` code paths.
- [ ] **Component Payload Formatting**: Component values are formatted accurately using `ComponentInspector`.
- [ ] **Zero Compilation Warnings / Errors**: Solution builds cleanly with MSBuild / CMake at each individual commit.

---

## 7. Design Decisions & Clarifications Summary

The following design decisions have been finalized and confirmed:

1. **Storage Pool Coverage**:
   - **Decision**: Includes all component storage pools as well as the underlying entity storage pool (`registry.storage<entt::entity>()`), allowing users to inspect entity allocation itself alongside component pools.
2. **Sparse Array Paging & Chunking in UI**:
   - **Decision**: Because the sparse array virtual extent is 4096 elements per page, the UI renders sparse slots in fixed 64-entity chunks (e.g. `IDs 0..63`, `IDs 64..127`) with an interactive page/range chunk dropdown selector. This keeps Dear ImGui rendering extremely fast and responsive ($O(\text{chunk\_size})$ per frame) without generating thousands of offscreen table rows.
3. **Payload Preview Integration**:
   - **Decision**: Reuses the read-only formatting logic from `ComponentInspector` to render structured previews for known component types (`Transform`, `RigidBody`, `Collider`, `Sprite`, `Animation`, `Score`, `Speed`, `State`, etc.) while displaying `[Tag Component]` for empty tag types.
4. **Default Window State**:
   - **Decision**: Enabled and open by default (`show_sparse_set_window_ = true`) upon launching the game, positioned alongside `"System Execution Order"` and `"Entity Inspector"`.

---

## 8. Approval & Sign-Off

> [!NOTE]
> **Status: APPROVED** — The architectural design, dual-array layout, indirection tracer, 64-item chunking strategy, and 3-stage atomic commit plan have been approved.

