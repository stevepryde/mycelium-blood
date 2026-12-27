# Architecture

Mycelium Engine for Blood is a modular Blood `0.0.22` game engine workspace and out-of-process MCP development supervisor built on [SGL for Blood](https://github.com/stevepryde/sgl-blood). AI coding agents build and verify large 3D and 2D games in typed Blood, RON data, and WGSL shaders while the game runs (`D-1`, `D-3`), and export standalone native, browser (`wasm32` + WebGPU), and headless server executables (`D-25`, `D-27`).

## Package DAG

Dependencies flow strictly downward. Cycles, upward imports, and GPU/FFI/network leakage into gameplay packages are forbidden and checked in CI.

```text
                       ┌──────────────────────┐
                       │ sgl.core / physics   │  (from sgl-blood, single pinned rev)
                       └──────────┬───────────┘
                                  ▼
                       ┌──────────────────────┐
                       │     mycelium.ron     │  (pure-Blood RON parser/serializer)
                       └──────────┬───────────┘
                                  ▼
                       ┌──────────────────────┐
                       │   mycelium.schema    │  (SchemaDescriptor, hashes, migration)
                       └──────────┬───────────┘
                                  ▼
                       ┌──────────────────────┐
                       │     mycelium.api     │◄─── imported by game's `game_logic`
                       └──────────┬───────────┘     (caps: [], ZERO FFI/GPU/net)
                                  ▼
                       ┌──────────────────────┐
                       │     mycelium.ecs     │  (64 KiB CoW pages, Arena, trace)
                       └──────────┬───────────┘
                                  ▼
                       ┌──────────────────────┐
                       │    mycelium.world    │  (Chunks, ProcGen ⊕ Stamps, sgl.physics, NavMesh)
                       └──────────┬───────────┘
                                  ▼
        ┌──────────────┬──────────┴───────────┬──────────────────┐
        ▼              ▼                      ▼                  ▼
┌───────────────┐ ┌──────────┐      ┌──────────────────┐ ┌──────────────────┐
│mycelium.loader│ │ sgl.net  │      │ sgl.gpu / r3d /  │ │mycelium.protocol │
│(native dev-hot│ └────┬─────┘      │ r2d / audio /    │ │(MCP + WS + ann.) │
│  dylib shim)  │      │            │ input / capture  │ └────────┬─────────┘
└───────┬───────┘      ▼            └────────┬─────────┘          │
        │        ┌──────────────┐            │                    │
        │        │ mycelium.sim │            │                    │
        │        └──────┬───────┘            │                    │
        │               ├────────────────────┘                    │
        │               ▼                                         │
        │        ┌───────────────┐   ┌─────────────────┐          │
        │        │mycelium.render│   │ mycelium.engine │ (headless/server facade)
        │        └──────┬────────┘   └─────────────────┘          │
        │               ├────────────────────┐                    │
        │               ▼                    ▼                    │
        │        ┌─────────────────┐  ┌────────────────┐          │
        │        │mycelium.director│◄─┤mycelium.client │ (release client facade)
        │        └──────┬──────────┘  └────────────────┘          │
        │               │                                         │
        └───────────────┼─────────────────────────────────────────┤
                        ▼                                         ▼
                 ┌───────────────────┐                     ┌──────────────┐
                 │mycelium.client_dev│                     │ mycelium.dev │ (MCP host)
                 │ (dev client shell)│                     └──────┬───────┘
                 └───────────────────┘                            ▼
                                                           ┌──────────────┐
                                                           │     myce     │ (CLI)
                                                           └──────────────┘
```

| Package | Path | Owns | Caps / FFI | Forbidden Dependencies |
| --- | --- | --- | --- | --- |
| `mycelium.ron` | `pkg/ron` | Pure-Blood RON parser, AST, serializer, exact `line:col` spans & diagnostics. | None | Any FFI, GPU, net, or I/O package |
| `mycelium.schema` | `pkg/schema` | `SchemaDescriptor`, `FieldKind`, `TuneMeta`, FNV-64 / `BLAKE3` hashes, Pod/value layout rules, 3-way migration descriptors, `std.meta` derives. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `http` |
| `mycelium.api` | `pkg/api` | Public surface imported by `game_logic`: `EntityId`, `ChunkCoord`, `WorldPos3d`, `WorldTransform3d`, `Query`/`Commands`/`SystemCtx`, `ChunkGenCtx`, `Mover3d`/`Mover2d`/`SpatialQuery`/`NavQuery`, `BotCtx`, `LogicVTable`. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `sgl.audio`, `sgl.input`, `http`, any `ffi` |
| `mycelium.ecs` | `pkg/ecs` | 64 KiB CoW page allocator, columnar archetype tables, host `Arena` (`SymbolId`, `BlobId`, `SliceId`), `WorldSnapshot`, 60 s rewind ring, `<1 ms` `World.fork()`, `StateHasher` digest, typed event ring, causal trace ring. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `http` |
| `mycelium.world` | `pkg/world` | `(ChunkCoord, LocalPos)` math, chunk streaming state machine, `ProcGen ⊕ .region.ron ⊕ Entities` evaluator, `.prefab.ron` loader & `Lineage` table, partitioned `sgl.physics` chunk broadphase, tiled NavMesh + HPA\* + crowd steering, CPU spatial `audit_region` lints. | None | `sgl.gpu`, `sgl.r2d`, `sgl.host`, `http` |
| `mycelium.protocol` | `pkg/protocol` | Shared JSON/binary wire schemas for loopback WebSocket control channel, MCP tool payloads, and `world.annotations.json`. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host` |
| `mycelium.loader` | `pkg/loader` | Isolated native `dylib`/`cdylib` loader (`dlopen`/`dlsym`), epoch-numbered temp copies, ABI/compiler/hash handshake, trap-code boundary (`D-4`). Native `dev-hot` only. | `ffi: Ffi { ... }`, `.Fs` | `sgl.gpu`, `sgl.r3d`, `http` |
| `mycelium.sim` | `pkg/sim` | Fixed-step loop (`sgl.core.FixedClock`), system scheduler, trap-isolated tick transaction, 3D/2D `sgl.physics` mover systems, `sgl.net` + `Predictor` chunk-AOI replication, tactical goal runner, `.tape.ron` recorder/player. Builds headless on native & `wasm32`. | `.Net`, `.Random`, `.Clock`, `.Scheduler` (net transports) | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host` |
| `mycelium.render` | `pkg/render` | `sgl.r3d` + `sgl.r2d` presentation bridge, `Scene.move_origin`, upload budgets, `.wgsl` shader hot-swap, `sgl.audio` live & offline PCM driver, triple-buffered GPU readback ring, `sgl.capture` MP4 encoder. Tests link `sgl.gpu_mock`. | `allow_ffi: true`, `.Fs`, `.Process` (capture) | `mycelium.dev`, `sgl.host` (owned by executable facade) |
| `mycelium.director` | `pkg/director` | In-game `Tab` Director Mode (`sgl.r2d` UI + overlays + `sgl.r3d` outlines: flycam, `@pin`/`@zone`, read-only rewind preview, `@tune` drawer, PiP) and outbound WebSocket control client (`D-11`). | `allow_ffi: true`, `.Fs`, `.Net`, `.Clock`, `.Random`, `.Scheduler` | `mycelium.dev` |
| `mycelium.engine` | `pkg/engine` | Headless/server runtime facade (`mycelium.sim` + `sgl.net`, zero GPU/FFI). Imported by `shells/server` and headless tests. | Same as `mycelium.sim` | `sgl.gpu`, `sgl.host`, `mycelium.director`, `mycelium.loader`, `mycelium.dev` |
| `mycelium.client` | `pkg/client` | Release client facade (`mycelium.sim` + `mycelium.render`). Zero dev/Director/loader code (`ARCH-7`). | `allow_ffi: true`, client caps | `mycelium.director`, `mycelium.loader`, `mycelium.protocol`, `mycelium.dev` |
| `mycelium.client_dev` | `pkg/client_dev` | Dev client facade adding `mycelium.director` + `mycelium.loader` (native `dev-hot`) on top of `mycelium.client`. | `allow_ffi: true`, dev client caps | `mycelium.dev` |
| `mycelium.host` | `pkg/host` | Owns `sgl.host`, bundle admission, frame submission, timing and readback for native clients. | Client caps and native FFI | Dev, Director, protocol and loader packages |
| `mycelium.host_dev` | `pkg/host_dev` | Runs `mycelium.client_dev` with the native host and two experiment lanes. | Dev client caps and native FFI | `mycelium.dev` |
| `mycelium.dev` | `pkg/dev` | Out-of-process MCP HTTP server (`http`), WebSocket control hub, file watcher (`watch`), background `blood build --dev --emit dylib` compiler, hang watchdog, bounded headless fork worker pool, automated asset daemon, and exporter (`D-9`, `D-28`). Never linked into a game binary. | `.Fs`, `.Net`, `.Process`, `.Env`, `.Stdio`, `.Clock`, `.Random`, `.Scheduler`, `allow_ffi: true` (headless render audit) | Interactive window ownership |
| `myce` | `pkg/myce` | CLI executable (`cli`): `myce new`, `myce init`, `myce dev`, `myce status`, `myce stop`, `myce check`, `myce test`, `myce audit`, `myce export`. | `.Fs`, `.Net`, `.Process`, `.Env`, `.Stdio`, `.Clock` | — |

## Requirements

- **ARCH-1 — Capability & FFI safety boundary (`D-4`).** Every pure engine package (`mycelium.ron`, `mycelium.schema`, `mycelium.api`, `mycelium.ecs`, `mycelium.world`, `mycelium.protocol`) and every game `pkg/game_logic` must declare no `ffi`, no `allow_ffi`, and `caps: []`. Native FFI inside Mycelium itself is confined to `mycelium.loader` (a `<100` LoC `dlopen`/`dlsym`/trap-query shim used only on native `dev-hot`). GPU, window, audio, and input FFI are consumed solely through `sgl-blood` packages (`sgl.gpu`, `sgl.host`, `sgl.r3d`, `sgl.r2d`, `sgl.audio`, `sgl.input`).
- **ARCH-2 — Fast-compile gameplay boundary (`D-5`).** `mycelium.api` and game `game_logic` must have zero transitive dependency on `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.post_fx`, `sgl.host`, `sgl.audio`, `sgl.input`, `sgl.capture`, `http`, or any `ffi` package. An automated CI check (`blood map --deps` / manifest check) must fail if any forbidden package enters `game_logic`'s graph.
- **ARCH-3 — Incremental reload latency budget.** On reference Apple Silicon hardware (M-series), modifying one function in a 25k-LoC `game_logic` package under `--dev --emit dylib` must recompile, link, migrate schemas, and swap into the running process in `<450 ms` wall-clock time without dropping the window or resetting GPU resources.
- **ARCH-4 — Zero steady-state per-frame & per-tick allocations (`D-21`).** Once warmed up at a resolution, active chunk count, and entity high-water mark, render loops (`mycelium.render`, `mycelium.director`, `mycelium.client*`) and simulation ticks (`mycelium.ecs`, `mycelium.world`, `mycelium.sim`) must perform **zero CPU heap allocations** and **zero GPU buffer/texture/view/bind-group creations**. Preallocate, pool, and cache resources on their owners, clear and reuse scratch vectors/buffers, and grow capacity only when enlarging a pool, resizing, admitting new chunks, or reconfiguring. Verify with Blood's `@budget(max_heap_allocs: 0)`, `std.perf.heap_allocs()` / `buffer_copies()`, and `sgl.gpu_mock` GPU creation assertions.
- **ARCH-5 — Fixed-step determinism.** Authoritative simulation steps via `sgl.core.FixedClock` using integer tick counters and `sgl.core` seeded RNG (`derive_stream_seed`), decoupled from frame rate, GPU, and wall-clock time. Identical seeds, content, and player input streams must produce identical 32-byte `BLAKE3` world digests (`sgl.core.StateHasher`) across native desktop, headless server, and `wasm32-unknown-unknown`.
- **ARCH-6 — Package-enforced role separation.** Because Blood `0.0.22` separates targets by package rather than Cargo feature flags, Mycelium exposes three distinct facade packages:
  - `mycelium.engine`: headless simulation + `sgl.net` server loop (zero `sgl.gpu`, `sgl.host`, or windowing).
  - `mycelium.client`: release standalone/network client (`mycelium.sim` + `mycelium.render`; zero dev/Director/loader packages).
  - `mycelium.client_dev`: development client adding `mycelium.director`, `mycelium.protocol`, and native `mycelium.loader`.
- **ARCH-7 — Release stripping (`D-11`).** Release client shells (`shells/client` importing `mycelium.host` and `shells/client_web` without any native host) and server shells (`shells/server` importing `mycelium.engine`) must contain zero control-channel sockets, zero file watchers, zero `mycelium.loader`, zero `mycelium.director`, and zero `mycelium.protocol` code.
- **ARCH-8 — Threading model.**
  - **Main / Render Thread:** Owns `sgl.host.Window` / browser event loop, GPU device/queue/surface, `sgl.r3d` views, `mycelium.director` UI, and frame encoding/settlement.
  - **Simulation Execution:** Runs deterministic fixed steps between frames (or on a dedicated tick loop in `server` and `fork_world` workers); parallel read-only archetype work uses `std.tasks` (`PoolTasks` on native, single-threaded inline on `wasm32`) with canonical write ordering.
  - **Background Compute Pool:** Native bounded `std.tasks` worker pool executes off-thread chunk procedural generation, mesh/tangent construction, tiled `sgl.physics` & NavMesh building, and background shader/asset preparation. On `wasm32`, compute tasks execute in frame-budgeted slices.
- **ARCH-9 — Standard Blood build modes.**
  - **Dev hot-reload:** `blood build <entry> --dev --emit dylib` (or `--emit cdylib` with `--emit-header`) for fast incremental `game_logic` swaps, while engine hosts run optimized (`--release` / `--opt 2`).
  - **Release native & server:** `blood build <entry> --release --opt 3 --lto thin` (linking `game_logic` statically).
  - **Release web:** `blood build <entry> --release --target wasm32-unknown-unknown --emit cdylib --opt s --lto thin`.
- **ARCH-10 — Native and Browser parity (`D-25`).** Native desktop (macOS via `sgl.host`, plus Linux/Windows as `sgl-blood` support matures) and browser (`wasm32-unknown-unknown` + `sgl.gpu` WebGPU bridge) are both first-class targets. Platform-specific capabilities (`dev-hot` dylib, native FFmpeg capture, hardware ray queries) degrade cleanly by target contract.
- **ARCH-11 — `sgl-blood` upstream rule (`D-26`).** Mycelium pins `https://github.com/stevepryde/sgl-blood.git` at one shared Git revision across all packages in `package.lock`. Never copy, fork, or vendor SGL packages; land general rendering, audio, math, netcode, or kinematic physics primitives upstream in `sgl-blood`.
- **ARCH-12 — Coherence over legacy shims.** When an engine contract changes, migrate specs, templates, guides, and tests in one change; leave no deprecated aliases or compatibility shims behind.

## Acceptance

- Dependency inspection on `mycelium.api` and a template game's `game_logic` lists zero GPU, windowing, audio, network, or FFI packages (`ARCH-1`, `ARCH-2`).
- `blood check`, `blood lint`, and `blood test` pass across the entire workspace without requiring a live GPU (`sgl.gpu_mock` in `test_deps`), and portable packages compile for `wasm32-unknown-unknown` (`ARCH-10`).
- `mycelium.engine` (server facade) has zero transitive dependency on `sgl.gpu` or `sgl.host` (`ARCH-6`).
- `mycelium.client` (release client facade) has zero transitive dependency on `mycelium.director`, `mycelium.loader`, or `mycelium.protocol` (`ARCH-7`).
- Warmed-up simulation ticks and render extraction pass `@budget(max_heap_allocs: 0)` (`ARCH-4`).
