# Implementation Plan: Socket Connection & Discovery System (`entt_dino` & `entt_visualizer`)

## 1. Overview & Objectives

This document specifies the technical architecture, network protocol, discovery mechanism, Dear ImGui connection management interface, and atomic commit-by-commit implementation plan for establishing a robust, cross-platform socket connection between **`entt_dino`** (the instrumented game client) and **`entt_visualizer`** (the standalone inspection profiler).

### Problem Statement & Context
- `entt_dino` currently runs as a standalone simulation with internal ImGui visualizers (`EntityVisualizer`, `SparseSetVisualizer`, `SystemVisualizer`).
- `entt_visualizer` exists as a standalone executable target that currently renders a local mock registry and system graph.
- To decouple game simulation performance from debugging overhead, `entt_visualizer` must connect to a running `entt_dino` instance over local network sockets.
- The connection model is inspired by **Tracy Profiler**: the game client broadcasts discovery beacons over UDP, and the profiler discovers active clients on LAN/localhost while also supporting manual IP/port connection.
- **Phase 1 Goal (This Plan)**: Establish the socket communication infrastructure, UDP discovery beaconing, client connection UI, and validate bi-directional communication via structured **dummy telemetry data** (heartbeats, sequence numbers, timestamps, dummy payload messages) with zero game loop stutter. Subsequent phases will build upon this connection to stream EnTT storage pools, registry snapshots, and system DAG telemetry.

### Key Objectives
1. **Tracy-Style Automatic LAN / Localhost Discovery**:
   - `entt_dino` periodically broadcasts UDP discovery beacon packets on port `28888` containing process metadata (application name, PID, TCP listening port `28889`, host, active scene name, uptime).
   - `entt_visualizer` continuously listens for discovery beacons on UDP port `28888` and presents a real-time list of discovered running game instances in a Dear ImGui window.
2. **Dual Connection Modes in `entt_visualizer`**:
   - **One-Click Auto-Connect**: Connect directly to any discovered client from the auto-discovery table.
   - **Manual Connect**: Connect to any custom `Host:Port` (e.g. `127.0.0.1:28889` or remote IP).
3. **Dedicated Network Threads & Lock-Free Atomic Buffers**:
   - Both `entt_dino` and `entt_visualizer` utilize dedicated background worker threads communicating with the main game/render loops via **lock-free atomic ring buffers (SPSC)**.
   - Zero mutex contention and zero allocations in the `entt_dino` game loop guarantee **strict 0 ms frame drops / stutter**.
4. **Framed Protocol with JSON Payloads**:
   - Framed binary TCP protocol with a fixed 12-byte header (`"ENTT"` magic, protocol version 1, message type enum, 32-bit payload size) and `nlohmann_json` payloads for discovery, handshakes, dummy telemetry, and ping-pong latency probes.
5. **Dummy Telemetry Validation**:
   - Transmit continuous dummy telemetry (sequence ID, frame number, elapsed timestamp, frame rate, dummy message payload) from `entt_dino` to `entt_visualizer` at 60 Hz.
   - Measure and display round-trip ping latency and packet throughput in `entt_visualizer`.
6. **Clean Disconnect & Reconnect Lifecycle (Single-Client)**:
   - Enforce 1 active visualizer connection per `entt_dino` instance (matching Tracy's 1-to-1 profiler model).
   - Seamless handling of client/server restarts, graceful disconnection, unexpected socket termination, and automatic stale host eviction.
7. **Strict Incremental & Atomic Execution**:
   - Every single step must compile both `entt_dino` and `entt_visualizer` cleanly without warnings or errors.
   - Every step must be committed to the repository with structured commit messages.

---

## 2. Technical Architecture & Concurrency Model

```mermaid
flowchart TD
    subgraph DinoApp["entt_dino (Game Application)"]
        GameLoop["Game Main Loop (60 Hz)"]
        LockFreeOutbox["Lock-Free SPSC Telemetry Outbox\n(std::atomic head/tail ring buffer)"]
        DinoWorker["Dedicated Network Worker Thread"]
        UDPBroadcaster["UDP Discovery Broadcaster\n(Every 500ms -> 255.255.255.255:28888)"]
        TCPAcceptor["TCP Server / Single-Client Stream\n(Listening on 0.0.0.0:28889)"]
    end

    subgraph NetworkLayer["Local Socket Network (WinSock2 / BSD Sockets)"]
        UDPChannel["UDP Broadcast Channel (:28888)"]
        TCPChannel["TCP Streaming Channel (:28889)"]
    end

    subgraph VisualizerApp["entt_visualizer (Inspection Profiler)"]
        VisLoop["Dear ImGui Render Loop"]
        LockFreeInbox["Lock-Free SPSC Telemetry Inbox\n(std::atomic ring buffer)"]
        VisWorker["Dedicated Network Worker Thread"]
        DiscListener["UDP Discovery Listener\n(Bound to UDP :28888)"]
        VisClient["TCP Client Stream Manager"]
        ConnUI["omg::net::ConnectionVisualizer\n(ImGui Connection Manager Window)"]
        DiscoveredMap["Discovered Clients Table\n(Auto-aged & pruned)"]
    end

    GameLoop -->|Lock-Free Push (0ms wait)| LockFreeOutbox
    LockFreeOutbox -->|Pop Telemetry| DinoWorker
    DinoWorker --> UDPBroadcaster
    DinoWorker --> TCPAcceptor
    UDPBroadcaster -.->|UDP Discovery Beacon| UDPChannel
    UDPChannel -.->|Receive Beacon| DiscListener
    DiscListener --> DiscoveredMap
    DiscoveredMap --> ConnUI
    ConnUI -->|User Clicks Connect / Manual IP| VisClient
    VisClient ==>|TCP Connect & Handshake| TCPChannel
    TCPChannel <==> TCPAcceptor
    DinoWorker -->|Stream Framed Packets| TCPChannel
    TCPChannel -->|Read Framed Packets| VisWorker
    VisWorker -->|Lock-Free Push| LockFreeInbox
    LockFreeInbox -->|Pop Telemetry| ConnUI
    ConnUI --> VisLoop
```

### 2.1 Threading & Lock-Free Ring Buffer Architecture

To guarantee zero performance degradation in `entt_dino`:
1. **Game Loop Thread**:
   - Generates telemetry snapshot on every tick.
   - Pushes into an `omg::net::LockFreeRingBuffer<DummyTelemetryPayload, 128>` using atomic acquire-release semantics.
   - Never calls blocking socket I/O, never waits on mutex locks, and performs zero dynamic heap allocations in steady state.
2. **`entt_dino` Network Worker Thread**:
   - Runs independently of the game loop.
   - Manages non-blocking TCP server accept and client connection I/O.
   - Broadcasts UDP discovery beacons every 500 ms while active.
   - Consumes available telemetry items from the lock-free outbox, encodes framed binary packets, and transmits across the active TCP stream.
3. **`entt_visualizer` Network Worker Thread**:
   - Listens on UDP port `28888` for discovery beacons and stores active hosts.
   - Manages the outbound TCP connection stream to `entt_dino`.
   - Reads incoming framed TCP stream data, deserializes JSON packets, and pushes received telemetry into a lock-free inbox ring buffer.
   - Periodically sends `Ping` packets and records round-trip latency upon receiving `Pong`.
4. **Visualizer UI Thread (Dear ImGui)**:
   - Polls the lock-free inbox ring buffer and renders the live telemetry stream, latency graphs, and connection management panels smoothly.

---

### 2.2 Discovery & Connection Sequence

```mermaid
sequenceDiagram
    autonumber
    participant DinoLoop as entt_dino (Game Loop)
    participant DinoNet as entt_dino (Network Thread)
    participant Broadcaster as UDP Broadcaster (:28888)
    participant Listener as DiscoveryListener (:28888)
    participant ProfilerUI as entt_visualizer (UI)
    participant VisNet as entt_visualizer (Network Thread)

    Note over DinoLoop,DinoNet: 1. Server Start
    DinoLoop->>DinoNet: Start GameServer (Port 28889)
    loop Every 500ms
        DinoNet->>Broadcaster: UDP Beacon (AppName="entt_dino", PID=14028, TCPPort=28889, Scene="Dinosaur")
        Broadcaster->>Listener: Broadcast to 255.255.255.255:28888
        Listener->>ProfilerUI: Update Discovered Clients List
    end

    Note over ProfilerUI,VisNet: 2. Connection Initiation (Single-Client)
    alt Auto-Discovery Connect
        ProfilerUI->>VisNet: Connect to discovered host (127.0.0.1:28889)
    else Manual Connect
        ProfilerUI->>VisNet: Connect to manual host:port
    end

    VisNet->>DinoNet: TCP Connect (127.0.0.1:28889)
    DinoNet-->>VisNet: TCP Accept

    Note over DinoNet,VisNet: 3. Handshake Negotiation
    VisNet->>DinoNet: Packet [HandshakeRequest] { client: "entt_visualizer", version: 1 }
    DinoNet-->>VisNet: Packet [HandshakeResponse] { status: "ACCEPTED", server: "entt_dino", version: 1 }

    Note over DinoLoop,ProfilerUI: 4. Telemetry Streaming (Lock-Free)
    loop Every Game Tick (60 Hz)
        DinoLoop->>DinoNet: Push DummyTelemetry (Lock-Free Outbox)
        DinoNet->>VisNet: Packet [DummyTelemetry] { frame: 1042, time: 17.36s, fps: 60, msg: "EnTT Heartbeat" }
        VisNet->>ProfilerUI: Push DummyTelemetry (Lock-Free Inbox) -> Render Live UI
    end

    Note over ProfilerUI,DinoNet: 5. Latency Ping-Pong Probe
    ProfilerUI->>VisNet: Send Ping { timestamp_ms }
    VisNet->>DinoNet: Packet [Ping]
    DinoNet-->>VisNet: Packet [Pong]
    VisNet->>ProfilerUI: Compute RTT (e.g. 0.38 ms)

    Note over ProfilerUI,DinoNet: 6. Graceful Disconnect
    ProfilerUI->>VisNet: Click "Disconnect"
    VisNet->>DinoNet: Packet [DisconnectNotice]
    VisNet->>VisNet: Close TCP Stream
    DinoNet->>DinoNet: Reset single-client state & resume UDP broadcast
```

---

## 3. Protocol & Packet Specification

### 3.1 Network Framing Format

Every TCP packet transmitted across the socket uses a fixed-size 12-byte header followed by a variable-length payload. This guarantees zero framing ambiguity across TCP packet segmentation and stream coalescing.

```
+------------------+------------------+------------------+-----------------------+-------------------------+
| Magic (4 Bytes)  | Version (2 Bytes)| MsgType (2 Bytes)| PayloadLength (4 B)   | Payload Data (N Bytes)  |
| 0x454E5454       | 0x0001           | uint16_t         | uint32_t              | JSON / Binary Data      |
| ("ENTT")         | (v1)             | (Enum)           | (Length in bytes)     |                         |
+------------------+------------------+------------------+-----------------------+-------------------------+
```

### 3.2 Packet Types (`MessageType` Enum)

| `MessageType` ID | Name | Direction | Transport | Description |
| :--- | :--- | :--- | :--- | :--- |
| `0x0001` | `DiscoveryBeacon` | Dino $\rightarrow$ Visualizer | UDP Broadcast (:28888) | Broadcasted advertisement of active game instance. |
| `0x0010` | `HandshakeRequest` | Visualizer $\rightarrow$ Dino | TCP Stream (:28889) | Client initiates connection with protocol version check. |
| `0x0011` | `HandshakeResponse` | Dino $\rightarrow$ Visualizer | TCP Stream (:28889) | Server accepts connection and returns capabilities. |
| `0x0020` | `DummyTelemetry` | Dino $\rightarrow$ Visualizer | TCP Stream (:28889) | Streamed validation dummy packet (frame, time, fps, test payload). |
| `0x0030` | `Ping` | Visualizer $\rightarrow$ Dino | TCP Stream (:28889) | Latency probe containing client timestamp. |
| `0x0031` | `Pong` | Dino $\rightarrow$ Visualizer | TCP Stream (:28889) | Latency response echoing client timestamp. |
| `0x00FE` | `DisconnectNotice` | Bidirectional | TCP Stream (:28889) | Clean session termination signal. |
| `0x00FF` | `ErrorNotice` | Bidirectional | TCP Stream (:28889) | Error alert (e.g. server busy / version mismatch). |

### 3.3 Payload Data Structures (JSON Formatted via `nlohmann_json`)

#### 1. `DiscoveryBeacon` (UDP)
```json
{
  "magic": "ENTT_BEACON",
  "version": 1,
  "app_name": "entt_dino",
  "pid": 15420,
  "tcp_port": 28889,
  "uptime_seconds": 45.2,
  "current_scene": "Dinosaur",
  "active_entities": 14,
  "timestamp_ms": 1725123456789
}
```

#### 2. `HandshakeRequest` & `HandshakeResponse` (TCP)
```json
// HandshakeRequest (Client -> Server)
{
  "client_name": "entt_visualizer",
  "protocol_version": 1,
  "requested_rate_hz": 60
}

// HandshakeResponse (Server -> Client)
{
  "status": "ACCEPTED",
  "server_name": "entt_dino",
  "protocol_version": 1,
  "session_id": "dino_sess_001"
}
```

#### 3. `DummyTelemetry` (TCP)
```json
{
  "sequence_id": 1420,
  "frame_number": 8520,
  "elapsed_seconds": 142.0,
  "fps": 60,
  "entity_count": 14,
  "component_pools": 19,
  "dummy_payload": "EnTT Dino Live Telemetry Heartbeat",
  "sim_data": {
    "dino_pos_y": 192.0,
    "speed": 6.0,
    "score": 420
  }
}
```

---

## 4. UI / UX Design Specification & Dear ImGui Mockups

### 4.1 `"Network Connection"` Window Mockup in `entt_visualizer`

```
+-----------------------------------------------------------------------------------------------------------------------+
| Network Connection Manager                                                                                   [-] [x]  |
+-----------------------------------------------------------------------------------------------------------------------+
| Connection Status: [ CONNECTED ] (Green)  |  Endpoint: 127.0.0.1:28889  |  Ping: 0.38 ms  |  Packets: 1,420 (60 pkt/s)|
|=======================================================================================================================|
| AUTO-DISCOVERED CLIENTS (UDP Discovery Listener on Port 28888)                                                        |
| App Name    | PID    | Host Address    | Port  | Scene     | Entities | Last Seen   | Action                          |
|-------------|--------|-----------------|-------|-----------|----------|-------------|---------------------------------|
| entt_dino   | 15420  | 127.0.0.1       | 28889 | Dinosaur  | 14       | 0.2s ago    | [ CONNECTED ] (Active)          |
| entt_dino   | 18904  | 192.168.1.45    | 28889 | Dinosaur  | 18       | 0.4s ago    | [ Connect ]                     |
|-----------------------------------------------------------------------------------------------------------------------|
| [x] Auto-discover local clients (Broadcast listener active)              [ Clear Inactive Hosts ] [ Refresh List ]     |
|=======================================================================================================================|
| MANUAL CONNECTION                                                                                                     |
| Target Host: [ 127.0.0.1            ]   Port: [ 28889 ]   [x] Auto-reconnect on drop    [ Disconnect ]                |
|=======================================================================================================================|
| LIVE DUMMY TELEMETRY STREAM                                                                                           |
| Status: Receiving 60 packets/sec | Total Bytes: 148.5 KB | Round-Trip Latency: 0.38 ms | [ Send Ping ] [ Clear Log ]  |
|-----------------------------------------------------------------------------------------------------------------------|
| Seq   | Time (s) | Frame  | FPS | Entities | Dummy Payload Message Preview                                            |
|-------|----------|--------|-----|----------|--------------------------------------------------------------------------|
| #1420 | 142.00   | #8520  |  60 |       14 | Dino pos: (64, 192) | Score: 420 | Speed: 6.0 | "EnTT Heartbeat OK"      |
| #1419 | 141.98   | #8519  |  60 |       14 | Dino pos: (64, 192) | Score: 419 | Speed: 6.0 | "EnTT Heartbeat OK"      |
| #1418 | 141.96   | #8518  |  60 |       14 | Dino pos: (64, 192) | Score: 419 | Speed: 6.0 | "EnTT Heartbeat OK"      |
| #1417 | 141.95   | #8517  |  60 |       14 | Dino pos: (64, 192) | Score: 418 | Speed: 6.0 | "EnTT Heartbeat OK"      |
| #1416 | 141.93   | #8516  |  60 |       14 | Dino pos: (64, 192) | Score: 418 | Speed: 6.0 | "EnTT Heartbeat OK"      |
|-----------------------------------------------------------------------------------------------------------------------|
| [x] Auto-scroll telemetry log                                 Showing latest 100 packets | [ Export Log to JSON ]     |
+-----------------------------------------------------------------------------------------------------------------------+
```

### 4.2 Status Bar Indicator in `entt_dino`
In `entt_dino`'s Dinosaur scene or HUD, a subtle ImGui status banner / collapsed overlay shows:
`Server: Active (Port 28889) | Broadcast: Active (:28888) | Clients Connected: 1 (127.0.0.1)`

---

## 5. Atomic & Incremental Implementation Plan (Commit-by-Commit)

Each commit represents an isolated, compilable, self-contained unit of work. Both `entt_dino` and `entt_visualizer` are guaranteed to compile cleanly at every single commit.

```mermaid
graph TD
    C1["Commit 1: Core Socket Abstraction & Lock-Free Ring Buffer"] --> C2["Commit 2: Framed Protocol & JSON Packet Serialization"]
    C2 --> C3["Commit 3: UDP Discovery Broadcaster & Listener"]
    C3 --> C4["Commit 4: Dedicated Thread GameServer & VisualizerClient"]
    C4 --> C5["Commit 5: Dear ImGui ConnectionVisualizer UI Integration"]
```

---

### Commit 1: Core Socket Abstraction & Lock-Free Ring Buffer
* **Commit Message**: `feat(net): implement core socket networking abstraction and lock-free ring buffer`
* **Objective**: Provide clean RAII wrappers for platform socket initialization (`WSAStartup`/`WSACleanup` on Windows), IPv4 socket addresses, non-blocking UDP/TCP sockets, and a thread-safe lock-free SPSC ring buffer for inter-thread telemetry exchange.
* **Files Affected**:
  - `src/net/net_common.h` (New)
  - `src/net/net_common.cc` (New)
  - `src/net/socket_address.h` (New)
  - `src/net/socket_address.cc` (New)
  - `src/net/socket.h` (New)
  - `src/net/socket.cc` (New)
  - `src/net/ring_buffer.h` (New)
* **Key Structures & Signatures**:
  ```cpp
  namespace omg::net {

  class NetInit {
   public:
    static bool Initialize();
    static void Shutdown();
  };

  class SocketAddress {
   public:
    SocketAddress();
    SocketAddress(const std::string& ip, uint16_t port);
    static SocketAddress Any(uint16_t port);
    static SocketAddress Broadcast(uint16_t port);
    static SocketAddress Loopback(uint16_t port);

    std::string ip() const;
    uint16_t port() const;
    std::string ToString() const;
    const sockaddr* sockaddr_ptr() const;
    size_t sockaddr_len() const;
  };

  template <typename T, size_t Capacity = 128>
  class LockFreeRingBuffer {
   public:
    bool Push(const T& item);
    bool Pop(T& out_item);
    bool Empty() const;
    size_t Size() const;
   private:
    std::array<T, Capacity> buffer_;
    std::atomic<size_t> head_{0};
    std::atomic<size_t> tail_{0};
  };

  class UdpSocket {
   public:
    UdpSocket();
    ~UdpSocket();
    bool Open();
    bool Bind(uint16_t port);
    bool SetBroadcast(bool enable);
    bool SetNonBlocking(bool enable);
    int SendTo(const void* data, size_t len, const SocketAddress& dest);
    int RecvFrom(void* buffer, size_t max_len, SocketAddress& out_sender);
    void Close();
    bool IsValid() const;
  };

  class TcpStream;

  class TcpListener {
   public:
    TcpListener();
    ~TcpListener();
    bool Listen(uint16_t port, int backlog = 4);
    bool Accept(TcpStream& out_stream, SocketAddress& out_client_addr);
    bool SetNonBlocking(bool enable);
    void Close();
    bool IsValid() const;
  };

  class TcpStream {
   public:
    TcpStream();
    ~TcpStream();
    bool Connect(const SocketAddress& address, int timeout_ms = 3000);
    int Send(const void* data, size_t len);
    int Recv(void* buffer, size_t max_len);
    bool SetNonBlocking(bool enable);
    bool SetNoDelay(bool enable);
    void Close();
    bool IsValid() const;
    SocketAddress peer_address() const;
  };

  }  // namespace omg::net
  ```
* **Verification**:
  - Run `cmake --build build --config Debug` to verify that both `entt_dino` and `entt_visualizer` compile cleanly.

---

### Commit 2: Framed Protocol & JSON Packet Serialization
* **Commit Message**: `feat(net): implement packet framing, message types, and JSON serialization`
* **Objective**: Define the binary 12-byte header, `MessageType` enumerations, packet encoding/decoding utilities, and type-safe JSON serialization for discovery beacons, handshakes, dummy telemetry, ping-pong probes, and disconnect notices.
* **Files Affected**:
  - `src/net/protocol.h` (New)
  - `src/net/protocol.cc` (New)
  - `src/net/packet.h` (New)
  - `src/net/packet.cc` (New)
* **Key Structures & Signatures**:
  ```cpp
  namespace omg::net {

  constexpr uint32_t kProtocolMagic = 0x454E5454;  // "ENTT"
  constexpr uint16_t kProtocolVersion = 1;
  constexpr uint16_t kDefaultDiscoveryPort = 28888;
  constexpr uint16_t kDefaultServerPort = 28889;

  enum class MessageType : uint16_t {
    Unknown = 0,
    DiscoveryBeacon = 1,
    HandshakeRequest = 16,
    HandshakeResponse = 17,
    DummyTelemetry = 32,
    Ping = 48,
    Pong = 49,
    DisconnectNotice = 254,
    ErrorNotice = 255,
  };

  #pragma pack(push, 1)
  struct PacketHeader {
    uint32_t magic{kProtocolMagic};
    uint16_t version{kProtocolVersion};
    uint16_t type{0};
    uint32_t payload_size{0};
  };
  #pragma pack(pop)

  struct DiscoveryBeaconPayload {
    std::string app_name;
    uint32_t pid{0};
    uint16_t tcp_port{0};
    double uptime_seconds{0.0};
    std::string current_scene;
    uint32_t active_entities{0};
    uint64_t timestamp_ms{0};

    nlohmann::json ToJson() const;
    static DiscoveryBeaconPayload FromJson(const nlohmann::json& j);
  };

  struct DummyTelemetryPayload {
    uint64_t sequence_id{0};
    uint64_t frame_number{0};
    double elapsed_seconds{0.0};
    uint32_t fps{0};
    uint32_t entity_count{0};
    uint32_t component_pools{0};
    std::string dummy_message;
    nlohmann::json extra_debug_data;

    nlohmann::json ToJson() const;
    static DummyTelemetryPayload FromJson(const nlohmann::json& j);
  };

  class PacketCodec {
   public:
    static std::vector<uint8_t> EncodePacket(MessageType type, const nlohmann::json& payload);
    static bool DecodeHeader(const uint8_t* buffer, size_t len, PacketHeader& out_header);
  };

  }  // namespace omg::net
  ```
* **Verification**:
  - Run `cmake --build build --config Debug` to verify clean compilation for both targets.

---

### Commit 3: UDP Discovery Broadcaster & DiscoveryListener
* **Commit Message**: `feat(net): implement DiscoveryBroadcaster in entt_dino and DiscoveryListener in entt_visualizer`
* **Objective**: Build the background UDP beacon broadcasting thread in `DiscoveryBroadcaster` and the incoming beacon receiver/host cache in `DiscoveryListener`.
* **Files Affected**:
  - `src/net/discovery_broadcaster.h` (New)
  - `src/net/discovery_broadcaster.cc` (New)
  - `src/net/discovery_listener.h` (New)
  - `src/net/discovery_listener.cc` (New)
* **Key Structures & Signatures**:
  ```cpp
  namespace omg::net {

  struct DiscoveredClient {
    std::string app_name;
    uint32_t pid{0};
    SocketAddress address;
    uint16_t tcp_port{0};
    std::string current_scene;
    uint32_t active_entities{0};
    double last_seen_seconds{0.0};
    bool is_stale{false};
  };

  class DiscoveryBroadcaster {
   public:
    DiscoveryBroadcaster();
    ~DiscoveryBroadcaster();
    bool Start(uint16_t broadcast_port = kDefaultDiscoveryPort, uint16_t advertised_tcp_port = kDefaultServerPort);
    void Stop();
    void UpdateMetadata(const std::string& scene_name, uint32_t active_entities, double uptime_seconds);
  };

  class DiscoveryListener {
   public:
    DiscoveryListener();
    ~DiscoveryListener();
    bool Start(uint16_t listen_port = kDefaultDiscoveryPort);
    void Stop();
    std::vector<DiscoveredClient> GetDiscoveredClients();
    void ClearStale(double max_age_seconds = 3.0);
  };

  }  // namespace omg::net
  ```
* **Verification**:
  - Run `cmake --build build --config Debug` to ensure both targets compile cleanly.

---

### Commit 4: Dedicated Thread GameServer & VisualizerClient with Dummy Stream
* **Commit Message**: `feat(net): implement dedicated thread GameServer and VisualizerClient with lock-free dummy streaming`
* **Objective**: Implement the dedicated worker thread TCP server in `entt_dino` with single-client session management and lock-free outbox polling, and the TCP client in `entt_visualizer` with background message parsing, lock-free inbox buffering, and round-trip ping calculations.
* **Files Affected**:
  - `src/net/game_server.h` (New)
  - `src/net/game_server.cc` (New)
  - `src/net/visualizer_client.h` (New)
  - `src/net/visualizer_client.cc` (New)
* **Key Structures & Signatures**:
  ```cpp
  namespace omg::net {

  enum class ConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Disconnecting,
    ConnectionError,
  };

  class GameServer {
   public:
    GameServer();
    ~GameServer();
    bool Start(uint16_t tcp_port = kDefaultServerPort, uint16_t broadcast_port = kDefaultDiscoveryPort);
    void Stop();
    // Non-blocking lock-free telemetry push from game loop:
    void PublishTelemetry(uint64_t frame_number, double elapsed_seconds, uint32_t fps, uint32_t active_entities, const std::string& scene_name);
    bool IsClientConnected() const;
    uint16_t listening_port() const;
   private:
    void WorkerThreadLoop();
    LockFreeRingBuffer<DummyTelemetryPayload, 128> telemetry_outbox_;
    std::thread worker_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> client_connected_{false};
  };

  class VisualizerClient {
   public:
    VisualizerClient();
    ~VisualizerClient();
    bool Connect(const std::string& host, uint16_t port);
    void Disconnect();
    ConnectionState state() const;
    std::vector<DummyTelemetryPayload> ConsumeReceivedTelemetry();
    double ping_ms() const;
    uint64_t total_packets_received() const;
    uint64_t total_bytes_received() const;
    void SendPing();
   private:
    void ReceiverThreadLoop();
    LockFreeRingBuffer<DummyTelemetryPayload, 256> telemetry_inbox_;
    std::thread receiver_thread_;
    std::atomic<bool> running_{false};
    std::atomic<ConnectionState> state_{ConnectionState::Disconnected};
  };

  }  // namespace omg::net
  ```
* **Verification**:
  - Run `cmake --build build --config Debug` to ensure both targets compile cleanly.

---

### Commit 5: Dear ImGui ConnectionVisualizer UI Integration
* **Commit Message**: `feat(ui): implement ConnectionVisualizer Dear ImGui window in entt_visualizer and entt_dino`
* **Objective**: Implement the Dear ImGui `ConnectionVisualizer` interface with auto-discovery table, manual connection inputs, live telemetry viewer, latency metrics, and integrate it into `entt_visualizer_main.cc` and `scenes/dinosaur.cc`.
* **Files Affected**:
  - `src/net/connection_visualizer.h` (New)
  - `src/net/connection_visualizer.cc` (New)
  - `src/entt_visualizer_main.cc` (Modify)
  - `src/core/game.h` (Modify)
  - `src/core/game.cc` (Modify)
  - `src/scenes/dinosaur.h` (Modify)
  - `src/scenes/dinosaur.cc` (Modify)
* **Integration Details**:
  1. In `src/core/game.h` / `game.cc`: Initialize `omg::net::NetInit` and instantiate `omg::net::GameServer`. Start server on game initialization and push telemetry per tick via lock-free outbox.
  2. In `src/entt_visualizer_main.cc`: Instantiate `omg::net::DiscoveryListener`, `omg::net::VisualizerClient`, and `omg::net::ConnectionVisualizer`. Add "Network Connection" toggle to the main menu bar.
  3. In `src/scenes/dinosaur.cc`: Display network server status badge in HUD / ImGui overlay.
* **Verification**:
  - Run `cmake --build build --config Debug`.
  - Launch `bin/Debug/entt_dino.exe` and `bin/Debug/entt_visualizer.exe` simultaneously.
  - Verify that `entt_visualizer` discovers the running `entt_dino` instance in the "Discovered Clients" table within ~500ms.
  - Click `"Connect"` in `entt_visualizer`:
    * Verify status transitions from `Disconnected` $\rightarrow$ `Connecting` $\rightarrow$ `Connected`.
    * Verify dummy telemetry stream fills with live incoming frame data at 60 Hz.
    * Click `"Send Ping"` and verify round-trip ping latency (~0.2–0.5 ms on loopback).
  - Test manual connection: disconnect, type `127.0.0.1` and `28889`, click `"Connect"`, and confirm streaming resumes.
  - Close `entt_dino`: verify `entt_visualizer` cleanly detects socket closure and transitions to `Disconnected`.

---

## 6. Verification & Quality Assurance Checklist

- [ ] **Dual Target Compilation**: `cmake --build build --config Debug` compiles both `entt_dino` and `entt_visualizer` cleanly with zero warnings/errors at each commit.
- [ ] **Platform Socket Initialization**: `WSAStartup` / `WSACleanup` handled safely via RAII on Windows.
- [ ] **Lock-Free Concurrency**: Inter-thread communication uses atomic ring buffers with zero mutex locks in the 60 Hz game loop.
- [ ] **UDP Discovery Broadcast**: `entt_dino` broadcasts UDP packets to `255.255.255.255:28888` every 500ms containing valid JSON discovery payloads.
- [ ] **Discovery Listener & Cache**: `entt_visualizer` receives beacons, displays discovered clients, and ages out stale hosts after 3 seconds of inactivity.
- [ ] **Manual & Auto-Discovery Connection**: Users can connect either by clicking `"Connect"` on a discovered entry or by typing `Host` and `Port` manually.
- [ ] **Binary Packet Framing**: TCP stream correctly handles packet headers, magic validation (`"ENTT"`), and variable-length payload assembly without buffer truncation.
- [ ] **Dummy Telemetry Transmission**: Continuous sequence of dummy telemetry packets flows from `entt_dino` to `entt_visualizer` displaying real-time frame numbers, timestamps, and test messages.
- [ ] **Zero Game Loop Hitching**: Game simulation maintains smooth 60 FPS update rate without blocking on socket operations.
- [ ] **Single-Client Session Enforcement**: Server manages 1 active client connection cleanly and gracefully recovers on disconnection.
- [ ] **Graceful Disconnect / Reconnect**: Visualizer and game can disconnect and reconnect repeatedly without crashing, resource leakage, or socket exhaustion.

---

## 7. Confirmed Design Decisions Summary

The following design decisions have been finalized and confirmed:

1. **Port Defaults**:
   - **Confirmed**: UDP Discovery Broadcast Port = **`28888`**, Default TCP Streaming Port = **`28889`**.
   - *Rationale*: Avoids conflicts with standard Tracy ports (`8086`/`8087`) while staying in the high unassigned dynamic range.
2. **Payload Serialization**:
   - **Confirmed**: 12-byte binary framed header + JSON payload (`nlohmann_json`).
   - *Rationale*: Leverages the bundled `nlohmann_json` library; provides clear readability for telemetry logs, debugging ease, and effortless schema evolution when EnTT storage pool structures are added in subsequent phases.
3. **Threading & Concurrency Architecture**:
   - **Confirmed**: Dedicated background worker threads in both applications utilizing **lock-free atomic SPSC ring buffers** (`omg::net::LockFreeRingBuffer`) for inter-thread telemetry passing.
   - *Rationale*: Guarantees zero game loop stutter (0 ms wait) and zero heap allocations during the 60 Hz game update.
4. **Session Topology**:
   - **Confirmed**: Single-client active connection model (1 active profiler connection per running `entt_dino` game instance, matching Tracy Profiler).

---

## 8. Approval & Sign-Off

> [!IMPORTANT]
> **Status: APPROVED & READY FOR IMPLEMENTATION**
> All technical specifications, threading models, packet formats, and the 5-commit atomic roadmap are finalized.
