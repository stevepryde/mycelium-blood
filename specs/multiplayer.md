# Multiplayer

Mycelium runs one deterministic Blood gameplay simulation across three process roles — `standalone`, `server`, and `client` — built on `sgl.net` transports and `sgl.core` prediction (`D-22`).

| Role | World Authority | Local Prediction | Presentation & Audio | Networking |
| --- | --- | --- | --- | --- |
| `standalone` | Yes | Not needed (0 ms local) | Yes | None |
| `server` | Yes | No | No (headless `mycelium.engine`, zero GPU) | Listens (UDP + WebSocket mux) |
| `client` | No | Yes (`PREDICTED` components) | Yes | Connects (UDP native, WebSocket web/native) |

## Requirements

- **NET-1 — Single Gameplay Codebase.** Systems in `game_logic` declare their execution domain (`SystemDomain.Authority` [default], `SystemDomain.Predicted` [runs on `standalone`, `server`, and client `Predictor` step/replay], or `SystemDomain.Presentation` [runs on `standalone` and `client` only]). Gameplay code never touches raw sockets or packet framing.
- **NET-2 — Shared Transports (`sgl.net`).** A dedicated `server` listens on one port for both native UDP and WebSocket via `sgl.net` multiplexing so native desktop and browser `wasm32` clients share the same session. Automated multiplayer tests run deterministically over `sgl.net` in-memory duplex and seeded `SimulatedNetwork` (latency, jitter, packet loss, reordering) with virtual `now_ms`.
- **NET-3 — Protocol & Schema Handshake.** `ClientHello` sends wire protocol version, `content_manifest_hash`, and combined `SchemaDescriptor` replication digest. Mismatches refuse cleanly; in dev mode, clients transiently skewed by 1 hot-reload generation retry and rejoin automatically.
- **NET-4 — Client-Sends-Intent-Only.** Clients never transmit entity or component state — only tick-stamped `PlayerInputFrame`s (unreliable inputs lane with redundant unacked history) and declared `ClientIntent` commands (reliable control lane, validated by `Authority` systems).
- **NET-5 — Local Client Prediction & Reconciliation (`sgl.core`).** The server buffers incoming frames in `sgl.core` `InputQueue`. The client steps its owned avatar and `PREDICTED` components immediately through a deterministic input and predicted-state history using the exact same `Predicted` Blood movement code and chunk-local `sgl.physics` world (`PHYS-1`). On authoritative baseline arrival for tick `T`, reconcile, replay `T+1..=now` on mismatch, and smooth visual offsets with `Correction`.
- **NET-6 — Remote Entity Interpolation (`SnapshotBuffer`).** Non-predicted replicated entities buffer server baselines in `sgl.core` `SnapshotBuffer`, rendering smoothly `interp_delay_ticks` (`2..3` ticks) behind arrival with bounded velocity extrapolation (`max_extrapolate_ticks = 4`).
- **NET-7 — Chunk Area-of-Interest (AOI) Management (`D-22`).** The server tracks each player's `interest_chunks` (`net_aoi_radius` around player anchor + global persistent entities), sending spawn + full replicated baseline on AOI enter (reliable world-state lane) and AOI-exit notices on leave.
- **NET-8 — Quantized Delta Baselines & Lane Priority.** Steady-state replicated updates encode compact binary deltas (`bind.Pack` + quantized chunk-local `LocalPos` 16/20-bit and smallest-three 32/48-bit `Quat`) against the client's last acknowledged baseline. Nearby movers pack into unfragmented `Unreliable` / `LatestState` datagrams (`<= 1,168 B`) with starvation-ordered priority; chunk deltas, spawns/despawns, and intents share `sgl.net`'s weighted reliable lanes.
- **NET-9 — Client-Local Presentation Entities.** `Presentation` systems may spawn/mutate/despawn local-only entities (VFX, UI, camera rigs) in a reserved local `EntityId` namespace bit; mutating server-owned `REPLICATED` components from `Presentation` is rejected.
- **NET-10 — Multi-Process Live Reload.** Under `mycelium.dev`, `1 server + N clients` hot-swap `game_logic` dylib and `.ron` edits across every running process without crashing peers during transient 1-tick skew.

## Runtime integration

`mycelium.net` owns `NetClient`, `NetServer` and the wire types. Both peers run the same capability-free `mycelium.sim.Simulation`. Each browser connection starts with a new transport and handshake.

The network host uses reliable lane 0 for admission, intents, generation notices, spawns, despawns and oversized baselines. Lane 1 carries inputs, deltas and explicit ACKs. Each delta names the generation and reliable sequence it depends on. ACKs cover only entities included in that packet. The client retains 128 predicted ticks and repeats up to eight unacknowledged frames with up to eight actions each. Hosts use `NetClient.local_entity` to resolve server IDs into the client ECS.

`NetServer.poll_and_step` accepts any `ServerIo`, including a populated `ServerIoMux`. Build the mux with SGL’s public `ServerSource` constructors. For separately scoped endpoints, call `poll_source` for each stable source ID, `step` once, then `flush_source` for each matching endpoint. Reserve source zero for `poll_and_step`.

After applying the local module manifest, notify the session with `set_logic_generation`. A schema change suspends replication until a matching hello arrives on the same connection. The server retains the avatar and starts a fresh baseline.

The allocation guard covers warmed simulation, prediction, reconciliation, replication and both ends of a memory duplex through `ServerIoMux`. Borrow events with `poll_each` and send responses after polling.

## Acceptance

- A movement/platforming game tested in `standalone` runs unchanged across `1 server + 2 native UDP clients + 1 browser WebSocket client` (`NET-1`, `NET-2`).
- Under `SimulatedNetwork` (`80 ms` RTT, `2%` packet loss), a predicted client crossing chunk boundaries and stairs matches server `MoverState` with zero permanent divergence (`digest_of` match on quiet frames) (`NET-5`, `NET-6`).
- A server with `50,000` entities across `400` chunks and `64` simulated players stays within per-client bandwidth budgets via chunk AOI (`NET-7`, `NET-8`).
