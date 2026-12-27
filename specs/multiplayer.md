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
- **NET-6 — Remote Entity Interpolation (`SnapshotBuffer`).** Non-predicted replicated entities buffer server baselines in `sgl.core` `SnapshotBuffer`, rendering two ticks behind arrival and holding the latest pose during gaps. The separate `remote_position` query supports bounded velocity extrapolation (`max_extrapolate_ticks = 4`).
- **NET-7 — Chunk Area-of-Interest (AOI) Management (`D-22`).** The server tracks each player's `interest_chunks` (`net_aoi_radius` around player anchor + global persistent entities), sending spawn + full replicated baseline on AOI enter (reliable world-state lane) and AOI-exit notices on leave.
- **NET-8 — Quantized Delta Baselines & Lane Priority.** Steady-state replicated updates encode compact binary deltas (`bind.Pack` + quantized chunk-local `LocalPos` 16/20-bit and smallest-three 32/48-bit `Quat`) against the client's last acknowledged baseline. Nearby movers pack into unfragmented `Unreliable` / `LatestState` datagrams (`<= 1,168 B`) with starvation-ordered priority; chunk deltas, spawns/despawns, and intents share `sgl.net`'s weighted reliable lanes.
- **NET-9 — Client-Local Presentation Entities.** `Presentation` systems may spawn/mutate/despawn local-only entities (VFX, UI, camera rigs) in a reserved local `EntityId` namespace bit; mutating server-owned `REPLICATED` components from `Presentation` is rejected.
- **NET-10 — Multi-Process Live Reload.** Under `mycelium.dev`, `1 server + N clients` hot-swap `game_logic` dylib and `.ron` edits across every running process without crashing peers during transient 1-tick skew.

## Runtime integration

`mycelium.net` owns `NetClient`, `NetServer` and the wire types. Both peers run the same capability-free `mycelium.sim.Simulation`. Each browser connection starts with a new transport and handshake. A tap while WebSocket opens remains queued for the first network step. Focus loss or opening the Director releases held inputs.

The native dev client first probes generation zero for an exported server. A development authority can instead request the installed hot generation. Compare the actual installed versions for the one-generation skew allowance. On a running connection, a schema change requires a compatible server announcement and matching client module before prediction resumes. Start a new handshake timeout when an established connection leaves for reload.

Gameplay protocol 4 carries sound batches on reliable lane 0 alongside admission, intents, generation notices, spawns, despawns and oversized baselines. The SGL WebSocket subprotocol is unchanged. Lane 1 carries inputs, deltas and explicit ACKs. The client retains 128 predicted ticks and repeats up to eight unacknowledged frames with up to eight actions each. Hosts use `NetClient.local_entity` to resolve server IDs into the client ECS.

Each entity record carries the authoritative ECS parent. The high bit of the row count indicates a following 64-bit server ID with generation. A clear bit detaches the child. Parent-only changes use the same per-entity acknowledgements and reliable fallback as component changes. Bind only to a mapped local entity of that exact generation. Detach surviving children before removing a parent replica and retry pending links when the parent enters interest or the hierarchy changes. Resolve `BoneAttachment3d.parent_entity` independently.

`NetConfig.max_datagrams_per_client_per_tick` defaults to two and is clamped to 1–8. Each datagram fits `AoiConfig.max_unreliable_bytes` and the 1,168-byte transport limit. Send a single heartbeat when no changes fit and the budget allows a header. Each entity occurs at most once per tick. An entity too large for any datagram uses a reliable baseline. Prioritize the oldest acknowledged baseline, breaking ties in favor of movers waiting longest for a send. Rotate a repeated leading update through the available slots so persistent loss in one slot cannot starve it. A changed avatar reconciles on its own update. An unchanged avatar can be confirmed by the first datagram.

Each delta names its generation, tick, minimum reliable sequence and datagram index. The client holds up to 64 outstanding datagrams in dependency order, keeping the earliest when full. Apply distinct same-tick updates independently as soon as their dependency arrives. Only ordered reliable messages advance the reliable sequence. When that lane leads, apply fresh rows from delayed datagrams and skip entities that have left, reentered or already received a newer baseline. Never copy a newer position into an earlier sample. An ACK carries the generation, tick and an eight-bit receipt mask. Only the entities in the acknowledged packets advance their baselines. Retain 64 ticks of send history. A new session or generation starts with fresh baselines.

`WorldTransform3d` and `BonePose3d` use ordinary component deltas, including explicit removals. Native and browser hosts call `NetClient.sample_remote_poses` before presentation. Each moving remote root and each bone override retain up to 12 samples. Every accepted update to that entity advances both histories, including unchanged rows. On the same two-tick display clock, interpolate chunk-relative translation, scale and bone weight linearly. Use shortest-path spherical interpolation for root rotation and bones selected in both samples. For matching enabled translation nodes, interpolate the local translation linearly. Rotation mask changes, translation target changes and disabling a translation take effect at the sample tick. Compose child transforms and bone attachments from the sampled root once. An active camera cut snaps its contributing root, including the owned avatar. Retain the cut across split updates for that tick, even if the next lens update clears it in the same poll. Preserve subsequent motion and unrelated roots.

During an arrival gap playback advances to the last pose and holds. When updates resume, playback waits for the interpolation delay to recover without stepping backwards. Component removal and AOI exit discard the affected history immediately. The owned avatar uses the reconciled row immediately. Fade its visible position correction over 100 ms, including the camera and attached children, unless a cut, removal or a new session resets it. Display samples never enter ECS state or prediction history.

After each committed server tick, read the sound ring once. Queue only `PlaySoundEvent` cues with `replicated` set and a nonempty clip for peers already admitted. Preserve the audio bus on each cue. Positive-range spatial cues use the listener's chunk AOI at emission. Other cues reach every admitted peer.

A blocked endpoint retains up to 256 pending cues in emission order, ignoring further cues until space becomes available. Retry whole rows up to the available reliable capacity and discard pending cues on generation change or disconnect. Rotate reliable service among pending despawns, spawns, oversized baselines and sound batches after each successful send. A blocked class keeps its turn across flushes and ticks until capacity returns. Skip messages above the transport’s hard size limit so the remaining classes can progress. Clients validate each entire batch and append it to the presentation ring once. Replaying prediction produces no sound. Live client systems may play local cues with `replicated` clear.

`NetServer.poll_and_step` accepts any `ServerIo`, including a populated `ServerIoMux`. Build the mux with SGL’s public `ServerSource` constructors. For separately scoped endpoints, call `poll_source` for each stable source ID, `step` once, then `flush_source` for each matching endpoint. Reserve source zero for `poll_and_step`.

After applying the local module manifest, notify the session with `set_logic_generation`. A schema change suspends replication until a matching hello arrives on the same connection. The server retains the avatar and starts a fresh baseline.

The allocation guard covers warmed simulation, prediction, reconciliation, replication and both ends of a memory duplex through `ServerIoMux`. Borrow events with `poll_each` and send responses after polling.

## Acceptance

- A movement/platforming game tested in `standalone` runs unchanged across `1 server + 2 native UDP clients + 1 browser WebSocket client` (`NET-1`, `NET-2`).
- Under `SimulatedNetwork` (`80 ms` RTT, `2%` packet loss), a predicted client crossing chunk boundaries and stairs matches server `MoverState` with zero permanent divergence (`digest_of` match on quiet frames) (`NET-5`, `NET-6`).
- A server with `50,000` entities across `400` chunks and `64` simulated players stays within per-client bandwidth budgets via chunk AOI (`NET-7`, `NET-8`).
