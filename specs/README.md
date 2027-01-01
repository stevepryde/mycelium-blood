# Mycelium Engine for Blood — Specifications

Mycelium Engine for Blood is an AI-first game engine written in Blood `0.0.30` on [SGL for Blood](https://github.com/stevepryde/sgl-blood). AI coding agents author all gameplay Blood, RON data, procedural generators, and Slang shaders while the game runs; the human steers from inside the live game window via Director Mode (`@pin` / `@zone` spatial deixis, 60-second read-only rewind preview, and `@tune` feel sliders).

Every boundary has one owning contract below. Keep requirement and decision identifiers stable when amending specs.

## Specification Index

| Boundary | Contract | Key Identifiers |
| --- | --- | --- |
| Package DAG, capability/FFI boundary, threading, and budgets | [Architecture](architecture.md) | `ARCH-1`..`ARCH-12` |
| Pure-Blood RON, schema reflection, CoW ECS, dylib hot-reload, rollback, rewind, forks, and causal trace | [ECS and Hot Reload](ecs-and-hot-reload.md) | `RON-1`..`RON-4`, `ECS-1`..`ECS-12`, `HOT-1`..`HOT-5` |
| Chunked large-world coordinates, `ProcGen ⊕ Stamps`, prefabs, partitioned `sgl.physics`, and tiled NavMesh | [World and Procedural Generation](world-and-procgen.md) | `WORLD-1`..`WORLD-5`, `PG-1`..`PG-4`, `PHYS-1`..`PHYS-5`, `NAV-1`..`NAV-3` |
| `sgl.r3d`/`sgl.r2d` bridge, floating origin, isolated worker capture, GPU readback rings, offline PCM audio, and MP4 capture | [Rendering and Media](rendering-and-media.md) | `REN-1`..`REN-13`, `CAP-1`..`CAP-6` |
| Game-owned rendering and frame settlement | [Custom renderer](custom-renderer.md) | `CREN-1`..`CREN-6` |
| Out-of-process `mycelium.dev` MCP host, Director Mode (`@pin`/`@zone`, rewind, `@tune`), `audit_region`, forks, and autonomous play | [Director and Agent Loop](director-and-agent.md) | `DEV-1`..`DEV-4`, `DIR-1`..`DIR-7`, `AGT-1`..`AGT-12` |
| `standalone` / `server` / `client` roles, `sgl.core` prediction, and chunk-AOI quantized replication over `sgl.net` | [Multiplayer](multiplayer.md) | `NET-1`..`NET-10` |
| Game workspace layout, `myce` CLI, automated asset daemon, `game.bundle`, licence notices, and release exports | [Projects and Export](projects-and-export.md) | `PROJ-1`..`PROJ-8` |
| Durable architectural decisions and rationale | [Decisions](decisions.md) | `D-1`..`D-61` |

---

## Implementation Roadmap (4 Ordered Phases)

Build the workspace in four ordered phases so each phase yields a verified, testable vertical slice with zero throwaway scaffolding.

### Phase 1 — RON, Schema/API, CoW ECS, Hot-Reload, & Immortal MCP Supervisor
- **Packages:** `mycelium.ron`, `mycelium.schema`, `mycelium.api`, `mycelium.ecs`, `mycelium.protocol`, `mycelium.loader`, `mycelium.sim` (headless simulation), `mycelium.codegen`, `mycelium.build`, `mycelium.dev`, `myce`.
- **Deliverables:**
  - Pure-Blood RON parser/serializer with `line:col` spans (`RON-1`..`RON-4`).
  - `SchemaDescriptor`, FNV-64 / `BLAKE3` layout hashes, `@derive` / explicit schema registration, 3-way migration rules, and pure-Blood `game_logic` boundary (`ECS-1`..`ECS-5`, `ARCH-2`).
  - 64 KiB CoW page-backed columnar archetype ECS (`ECS-6`..`ECS-12`), host `Arena` (`SymbolId`/`BlobId`/`SliceId`), canonical `BLAKE3` world digest, `<1 ms` `World.fork()`, 60 s rewind ring, and causal trace ring.
  - Native `dev-hot` dynamic library loader (`blood build --dev --emit dylib`/`cdylib`), 3-way schema migration, trap-rollback transaction (`blood_last_trap_code()`), and hang watchdog (`HOT-1`..`HOT-5`).
  - `mycelium.dev` HTTP MCP server + loopback WebSocket hub (`http`, `watch`), background `blood build` watcher, process supervision, `.tape.ron` replay, and `myce new`/`init`/`dev`/`status`/`stop`/`check`/`test` (`DEV-1`..`DEV-4`, `AGT-1`, `AGT-2`, `AGT-9`, `AGT-12`).
- **Exit Gate:** Editing a system and component struct in a running game hot-swaps in `<450 ms`, migrates live entity state without closing the host, rolls back cleanly on an injected trap, and builds static native + `wasm32` targets with zero dev packages linked.

### Phase 2 — Chunked World, `ProcGen ⊕ Stamps`, `sgl.physics`, NavMesh, & `sgl.r3d` Presentation
- **Packages:** `mycelium.world`, `mycelium.sim`, `mycelium.render`, `mycelium.client`.
- **Deliverables:**
  - `(ChunkCoord, LocalPos)` coordinate space, chunk streaming state machine, `ProcGen ⊕ .region.ron Stamps ⊕ Entities` stack, `.prefab.ron` key-matched live patching, and `Lineage` registry (`WORLD-1`..`WORLD-5`, `PG-1`..`PG-4`).
  - Partitioned per-chunk pure-Blood `sgl.physics` (`TriangleSet`, `HeightField`, `ColliderSet`), built-in 3D/2D `Mover` systems with moving-platform carry & crush events, and off-thread tiled NavMesh + HPA\* + crowd steering (`PHYS-1`..`PHYS-5`, `NAV-1`..`NAV-3`).
  - `sgl.r3d` + `sgl.r2d` + `sgl.host` presentation bridge: chunk-aligned `Scene.move_origin`, upload budgets, `Mobility.Static` default, dirty-checked `Pose` + `SpringBones`, live validated `.slang` shaders, and `sgl.audio` spatial playback (`REN-1`..`REN-10`, `REN-13`, `CAP-4`).
- **Exit Gate:** A multi-kilometre procedural 3D world streams and remeshes live `.region.ron` edits at 60 FPS with zero steady-state heap allocations (`@budget(max_heap_allocs: 0)`), bit-identical native/`wasm32` physics digests, automatic NavMesh pathfinding, and zero floating-origin shadow/TAA resets.

### Phase 3 — Director Mode (`@pin`/`@zone`) & Multimodal Agent Superpowers
- **Packages:** `mycelium.director`, `mycelium.client_dev`, capture/QA extensions in `mycelium.render`, `mycelium.world`, `mycelium.build`, and `mycelium.dev`.
- **Deliverables:**
  - `Tab`-toggled Director Mode (`sgl.r2d` UI + overlays + `sgl.r3d` outlines): flycam, hybrid 3D ray + GPU `SourceId` picking, `@pin` / `@zone` spatial deixis with `Lineage`, read-only 60 s rewind preview, `@tune` drawer with commit-to-source writer, and the latest worker observation in PiP (`DIR-1`..`DIR-7`).
  - Single-view rendering with a three-slot cursor readback ring and persistent offscreen capture workers (RGB, annotated `@id`, depth, normal, `SourceId`), `audit_region` QA lints, tactical JSON sequence runner, deterministic fixed-`dt` `sgl.capture` MP4 + `sgl.audio` offline PCM recorder, and automated asset ingestion daemon (`REN-11`, `REN-12`, `CAP-1`..`CAP-6`, `AGT-3`..`AGT-11`, `PROJ-3`..`PROJ-5`).
- **Exit Gate:** Human pins a floating prop `@1` and paints `@zone_1` in Director Mode; an agent reads `get_director_focus`, inspects via `observe_view` without moving the human's camera, fixes the region/generator, passes `audit_region` with zero lints, runs a bot across the edited area, and records a verified MP4 + audio telemetry clip.

### Phase 4 — Predicted Chunk-AOI Multiplayer & Production Export Pipeline
- **Packages:** Netcode modules in `mycelium.net` / `mycelium.engine`, full `myce export` targets in `mycelium.build` with registration from `mycelium.codegen` and `myce`.
- **Deliverables:**
  - `standalone`, `server`, and `client` runtime roles; `sgl.core` `Predictor` local movement replay + `SnapshotBuffer` remote interpolation; chunk-AOI interest management and quantized delta baselines over `sgl.net` UDP + WebSocket (`NET-1`..`NET-10`).
  - Complete `myce export native | macos-app | web | server` packaging `game.bundle` and combined `THIRD_PARTY_NOTICES.txt` (`PROJ-6`..`PROJ-8`).
- **Exit Gate:** A native UDP client and a browser WebGPU WebSocket client share a streamed 3D session of 100+ moving entities and >32 simulated players under `sgl.net`'s `SimulatedNetwork` with zero prediction desyncs and verified standalone exports across all four targets.
