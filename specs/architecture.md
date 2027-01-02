# Architecture

Mycelium Engine for Blood is a modular Blood `0.0.30` game engine workspace and out-of-process MCP development supervisor built on [SGL for Blood](https://github.com/stevepryde/sgl-blood). AI coding agents build and verify large 3D and 2D games in typed Blood, RON data, and Slang shaders while the game runs (`D-1`, `D-3`), and export standalone native, browser (`wasm32` + WebGPU), and headless server executables (`D-25`, `D-27`).

Games that own their render passes can [compose SGL stages with the retained scene](../docs/README.md#game-owned-renderers) or [read ECS columns directly](custom-renderer.md#direct-ecs-rendering) (`D-61`). In both cases the host submits the encoder and settles the frame. Use the same pipeline for each client.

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
                 ┌────────────────┴───────────────────────────┐
                 ▼                                            ▼
           mycelium.sim                                 mycelium.media
                 ├─────────────────────────┬──────────────────┘
                 ▼                         ├────────────────────────┐
         mycelium.net + sgl.net            ▼                        ▼
                 │               mycelium.client_custom       mycelium.render
                 ▼                         └───────────┬────────────┘
          mycelium.engine                              ▼
                 ▼                              mycelium.client
           shells/server                         ┌─────┴────────────┐
                                                 ▼                  ▼
                                           mycelium.host    mycelium.client_dev
                                                 └─────┬────────────┘
                                                       ▼
                                               mycelium.host_dev
                                          + director, loader, protocol

         mycelium.codegen + mycelium.build → mycelium.dev → myce
         mycelium.codegen + mycelium.build → myce
         mycelium.client + mycelium.net      → mycelium.web
```

| Package | Path | Owns | Caps / FFI | Forbidden Dependencies |
| --- | --- | --- | --- | --- |
| `mycelium.ron` | `pkg/ron` | Pure-Blood RON parser, AST, serializer, exact `line:col` spans & diagnostics. | None | Any FFI, GPU, net, or I/O package |
| `mycelium.schema` | `pkg/schema` | `SchemaDescriptor`, `FieldKind`, `TuneMeta`, FNV-64 / `BLAKE3` hashes, Pod/value layout rules, 3-way migration descriptors, `EngineConfig` and `ReplayTape` RON codecs. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `http` |
| `mycelium.api` | `pkg/api` | Public surface imported by `game_logic`: `EntityId`, `ChunkCoord`, `WorldPos3d`, `WorldTransform3d`, `Query`/`Commands`/`SystemCtx`, `ChunkGenCtx`, `Mover3d`/`Mover2d`/`SpatialQuery`/`NavQuery`, `BotCtx`, `LogicVTable`. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `sgl.audio`, `sgl.input`, `http`, any `ffi` |
| `mycelium.ecs` | `pkg/ecs` | 64 KiB CoW page allocator, columnar archetype tables, host `Arena` (`SymbolId`, `BlobId`, `SliceId`), `WorldSnapshot`, 60 s rewind ring, `<1 ms` `World.fork()`, `StateHasher` digest, typed event ring, causal trace ring. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `http` |
| `mycelium.world` | `pkg/world` | `(ChunkCoord, LocalPos)` math, chunk streaming state machine, `ProcGen ⊕ .region.ron ⊕ Entities` evaluator, `.prefab.ron` loader & `Lineage` table, partitioned `sgl.physics` chunk broadphase, tiled NavMesh + HPA\* + crowd steering, CPU spatial `audit_region` lints. | None | `sgl.gpu`, `sgl.r2d`, `sgl.host`, `http` |
| `mycelium.protocol` | `pkg/protocol` | Shared JSON/binary wire schemas for loopback WebSocket control channel, MCP tool payloads, and `world.annotations.json`. | None | `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host` |
| `mycelium.loader` | `pkg/loader` | Isolated native `dylib`/`cdylib` loader (`dlopen`/`dlsym`), epoch-numbered temp copies, ABI/compiler/hash handshake, trap-code boundary (`D-4`). Native `dev-hot` only. | `ffi: Ffi { ... }`, `caps: []` | `sgl.gpu`, `sgl.r3d`, `http` |
| `mycelium.sim` | `pkg/sim` | Deterministic fixed steps, system scheduling, movers, probes, tactical goals, schema bindings, authored world mounting, fresh seeds and tape replay. | None | Any FFI, GPU, net or I/O package |
| `mycelium.net` | `pkg/net` | `NetDriver`, `NetClient`, `NetServer`, prediction, reconciliation, wire codecs and chunk AOI replication over `sgl.net`. | `.Net`, `.Random`, `.Clock`, `.Scheduler` | GPU, windowing, FFI |
| `mycelium.media` | `pkg/media` | Shared asset bytes, input, listener and sound extraction, live and offline PCM, audio telemetry. | `caps: []`, SGL audio and input dependency FFI | GPU, stock rendering, clients and native hosts |
| `mycelium.client_custom` | `pkg/client_custom` | `CustomSession`, frame callbacks, interpolated poses, shared client configuration and events, `CustomReadback`. | `caps: []`, SGL FFI and mock tests, `test_caps: [.Process]` | `mycelium.render`, `mycelium.client`, `sgl.r3d`, `sgl.r2d`, `sgl.post_fx`, `sgl.host` |
| `mycelium.render` | `pkg/render` | `sgl.r3d` + `sgl.r2d` presentation bridge, `Scene.move_origin`, upload budgets, `.slang` shader hot-swap and GPU readback primitives. | `caps: [.Scheduler]`, SGL FFI and mock tests | `mycelium.codegen`, `mycelium.build`, `mycelium.dev`, `sgl.host`, `sgl.capture` |
| `mycelium.director` | `pkg/director` | In-game `Tab` Director Mode (`sgl.r2d` UI + overlays + `sgl.r3d` outlines: flycam, `@pin`/`@zone`, read-only rewind preview, `@tune` drawer, PiP), outbound WebSocket control client (`D-11`) and offline MP4 encoding via `sgl.capture` (`D-24`). | `.Clock`, `.Env`, `.Fs`, `.Net`, `.Process`, `.Random`, `.Scheduler`, SGL FFI and mock tests | `mycelium.codegen`, `mycelium.build`, `mycelium.dev` |
| `mycelium.engine` | `pkg/engine` | `DedicatedServer` over `mycelium.sim`, `mycelium.net` and `sgl.net`. | Same as `mycelium.net` | `sgl.gpu`, `sgl.host`, `mycelium.director`, `mycelium.loader`, `mycelium.codegen`, `mycelium.build`, `mycelium.dev` |
| `mycelium.client` | `pkg/client` | Release `Session`, `ClientMedia` and `GpuPresenter` (`D-57`). Zero dev/Director/loader code (`ARCH-7`). | `caps: [.Scheduler]`, SGL FFI and mock tests, `test_caps: [.Process]` | `mycelium.director`, `mycelium.loader`, `mycelium.protocol`, `mycelium.codegen`, `mycelium.build`, `mycelium.dev` |
| `mycelium.client_dev` | `pkg/client_dev` | Dev client facade adding `mycelium.director` + `mycelium.loader` (native `dev-hot`) on top of `mycelium.client`. | Same as `mycelium.director`, plus loader FFI | `mycelium.codegen`, `mycelium.build`, `mycelium.dev` |
| `mycelium.web` | `pkg/web` | Browser session, WebGPU rendering, audio and networking. | `.Clock`, `.Net`, `.Random`, `.Scheduler`, SGL FFI and mock tests | `mycelium.codegen`, `mycelium.build`, `mycelium.dev`, native hosts, Director, loader and `sgl.capture` |
| `mycelium.host` | `pkg/host` | Owns `sgl.host`, bundle admission, frame submission and timing for native clients. | `.Clock`, `.Env`, `.Fs`, `.Net`, `.Process`, `.Random`, `.Scheduler`, `.Stdio`, dependency FFI only | `mycelium.codegen`, `mycelium.build`, `mycelium.dev`, Director, protocol, loader, TLS backend and `sgl.capture` |
| `mycelium.host_dev` | `pkg/host_dev` | Runs `mycelium.client_dev` with the native host. Owns Director hover readback and offscreen capture for the two experiment lanes. | Same as `mycelium.host`, dependency FFI only | `mycelium.codegen`, `mycelium.build`, `mycelium.dev` |
| `mycelium.codegen` | `pkg/codegen` | Scan directives and emit game registration and the hot adapter (`D-58`). | `caps: [.Fs]` | `mycelium.build`, `mycelium.dev`, `sgl.gpu`, `http`, `watch`, FFI |
| `mycelium.build` | `pkg/build` | Compile assets and Slang, pack bundles, resolve pinned notices and export releases (`D-58`). | `caps: [.Env, .Fs, .Process]`, `test_caps: [.Scheduler]` | `mycelium.codegen`, `mycelium.dev`, `http`, `watch`, `mycelium.tls_backend`, FFI |
| `mycelium.dev` | `pkg/dev` | Live MCP and WebSocket supervisor, watcher, hot builds, watchdog, browser Director, annotations and T3 delivery (`D-9`, `D-58`). | `.Clock`, `.Env`, `.Fs`, `.Net`, `.Process`, `.Random`, `.Scheduler`, watcher FFI | Interactive window ownership |
| `mycelium.tls_backend` | `pkg/tls_backend` | Shared TLS provider layer for development tools (D-51). | `.Fs` | Release shells |
| `mycelium.bench` | `pkg/bench` | Engine benchmarks and workloads. | Same as `mycelium.net`, render dependency FFI | Game and release shell code |
| `myce` | `pkg/myce` | CLI executable (`cli`): `myce new`, `myce init`, `myce dev`, `myce status`, `myce stop`, `myce check`, `myce test`, `myce audit`, `myce export`. | `.Fs`, `.Net`, `.Process`, `.Env`, `.Stdio`, `.Clock` | — |

## Requirements

- **ARCH-1 — Capability & FFI safety boundary (`D-4`).** Every pure engine package (`mycelium.ron`, `mycelium.schema`, `mycelium.api`, `mycelium.ecs`, `mycelium.world`, `mycelium.sim`, `mycelium.protocol`) and every game `pkg/game_logic` must declare no `ffi`, no `allow_ffi`, and `caps: []`. Native FFI implementations inside Mycelium are confined to `mycelium.loader` (a `<100` LoC `dlopen`/`dlsym`/trap-query shim used only on native `dev-hot`). GPU, window, audio, and input FFI are consumed solely through `sgl-blood` packages (`sgl.gpu`, `sgl.host`, `sgl.r3d`, `sgl.r2d`, `sgl.audio`, `sgl.input`).
  - A test or `main` can provide a C service through `deps` with `allow_ffi: true`. `mycelium.media` uses this permission for `sgl.audio` and `sgl.input` without declaring local FFI. A service in `test_deps` also requires a local FFI declaration. Only `mycelium.render`, `mycelium.client_custom`, `mycelium.client`, `mycelium.client_dev`, `mycelium.director` and `mycelium.web` declare empty `ffi: Ffi {}` for `sgl.gpu_mock.Record`. This permission applies to the whole package. Keep the mock in `test_deps` and define no native symbols in these packages. Neither native host declares local FFI.
- **ARCH-2 — Fast-compile gameplay boundary (`D-5`, `D-52`).** `myce check` follows both workspace and locked dependencies of `game_logic`. Production code can use `mycelium.api`, `mycelium.schema`, `sgl.core`, `sgl.physics`, `math` and `std`. Game packages may also use pure workspace helpers, `mycelium.ron` for authored data and Blood’s `image` codecs. The same transitive checks apply to each helper. Schema can use `mycelium.ron`. Paths through `test_deps` may also use `mycelium.sim`, `mycelium.world`, `mycelium.ecs`, `mycelium.ron` and `verify` (`D-38`). Each reachable workspace member must explicitly declare `caps: []`. Locked packages may omit empty grants. No path may grant host capabilities or FFI, including tests.
- **ARCH-3 — Incremental reload latency budget.** On reference Apple Silicon hardware (M-series), modifying one function in a 25k-LoC `game_logic` package under `--dev --emit dylib` must recompile, link, migrate schemas, and swap into the running process in `<450 ms` wall-clock time without dropping the window or resetting GPU resources.
- **ARCH-4 — Zero steady-state per-frame & per-tick allocations (`D-21`).** Once warmed up at a resolution, active chunk count, and entity high-water mark, render loops (`mycelium.render`, `mycelium.director`, `mycelium.client*`) and simulation ticks (`mycelium.ecs`, `mycelium.world`, `mycelium.sim`) must perform **zero CPU heap allocations** and **zero GPU buffer/texture/view/bind-group creations**. Preallocate, pool, and cache resources on their owners, clear and reuse scratch vectors/buffers, and grow capacity only when enlarging a pool, resizing, admitting new chunks, or reconfiguring. Verify with Blood's `@budget(max_heap_allocs: 0)`, `std.perf.heap_allocs()` / `buffer_copies()`, and `sgl.gpu_mock` GPU creation assertions.
- **ARCH-5 — Fixed-step determinism.** Authoritative simulation steps via `sgl.core.FixedClock` using integer tick counters and `sgl.core` seeded RNG (`derive_stream_seed`), decoupled from frame rate, GPU, and wall-clock time. Identical seeds, content, and player input streams must produce identical 32-byte `BLAKE3` world digests (`sgl.core.StateHasher`) across native desktop, headless server, and `wasm32-unknown-unknown`.
- **ARCH-6 — Package-enforced role separation.** Blood separates targets by package. Mycelium exposes four facade packages.
  - `mycelium.client_custom` supplies simulation and media to a game-owned renderer without linking the stock renderer.
  - `mycelium.engine`: headless simulation + `mycelium.net` server loop (zero `sgl.gpu`, `sgl.host`, or windowing).
  - `mycelium.client`: release presentation shared by standalone and network hosts (`mycelium.sim` + `mycelium.render`; zero dev/Director/loader packages).
  - `mycelium.client_dev`: development client adding `mycelium.director`, `mycelium.protocol`, and native `mycelium.loader`.
  - `mycelium.host_dev` owns native readback and capture workers. `mycelium.director` owns FFmpeg and filesystem output. Release presentation consumes asset bytes supplied by its host.
  - `shells/client_web_dev` links the browser Director to the shared `mycelium.web` session. The separate `shells/client_web` release entry omits the Director and the control channel.
- **ARCH-7 — Release stripping (`D-11`).** Release client shells (`shells/client` importing `mycelium.host` and `shells/client_web` without any native host) and server shells (`shells/server` importing `mycelium.engine`) must contain zero control-channel sockets, zero file watchers, zero `mycelium.loader`, zero `mycelium.director`, and zero `mycelium.protocol` code. All three omit `mycelium.codegen`, `mycelium.build`, `mycelium.dev`, `sgl.capture` and `mycelium.tls_backend`. Server graphs exclude GPU and presentation packages entirely. Web exports admit SGL rendering only through the shared WebGPU presentation graph and exclude native filesystem helpers. A game with a custom renderer can import `sgl.r3d` directly in `client_web` for browser targets and in `client_core` for the shared pipeline.
- **ARCH-8 — Threading model.**
  - **Main / Render Thread:** Owns `sgl.host.Window` / browser event loop, GPU device/queue/surface, `sgl.r3d` views, `mycelium.director` UI, and frame encoding/settlement.
  - **Simulation Execution:** Runs deterministic fixed steps between frames (or on a dedicated tick loop in `server` and `fork_world` workers); parallel read-only archetype work uses `std.tasks` (`PoolTasks` on native, single-threaded inline on `wasm32`) with canonical write ordering.
  - **Background Compute Pool:** Native bounded `std.tasks` worker pool executes off-thread chunk procedural generation, mesh/tangent construction, tiled `sgl.physics` & NavMesh building, and background shader/asset preparation. On `wasm32`, compute tasks execute in frame-budgeted slices.
- **ARCH-9 — Standard Blood build modes.**
  - **Dev hot-reload:** `blood build <entry> --dev --emit dylib` (or `--emit cdylib` with `--emit-header`) for fast incremental `game_logic` swaps, while engine hosts run optimized (`--release` / `--opt 2`). Blood 0.0.30 `hot_state_abi` v15 and `hot_box_tag` v3 require rebuilding `--export-rt` hosts and `--dylib`/`cdylib` plugins (including `game_logic_hot`) together.
  - **Release native & server:** `blood build <entry> --release --opt 3 --lto thin` links `game_logic` statically. Native builds using `sgl-cc` or another driver whose name does not start with `clang` use `--lto off` (`D-39`).
  - **Release web:** `blood build <entry> --release --target wasm32-unknown-unknown --emit cdylib --opt s --lto thin`.
- **ARCH-10 — Native and Browser parity (`D-25`).** Native desktop (macOS via `sgl.host`, plus Linux/Windows as `sgl-blood` support matures) and browser (`wasm32-unknown-unknown` + `sgl.gpu` WebGPU bridge) are both first-class targets. Platform-specific capabilities (`dev-hot` dylib, native FFmpeg capture, hardware ray queries) degrade cleanly by target contract.
- **ARCH-11 — `sgl-blood` upstream rule (`D-26`).** Mycelium pins `https://github.com/stevepryde/sgl-blood.git` at one shared Git revision across all packages in `package.lock`. Never copy, fork, or vendor SGL packages; land general rendering, audio, math, netcode, or kinematic physics primitives upstream in `sgl-blood`.
- **ARCH-12 — Coherence over legacy shims.** When an engine contract changes, migrate specs, templates, guides, and tests in one change; leave no deprecated aliases or compatibility shims behind.

## Acceptance

- Dependency inspection on `mycelium.api` and a template game's `game_logic` lists zero GPU, windowing, audio, network, or FFI packages (`ARCH-1`, `ARCH-2`).
- `blood check`, `blood lint`, and `blood test` pass across the entire workspace without requiring a live GPU (`sgl.gpu_mock` in `test_deps`), and portable packages compile for `wasm32-unknown-unknown` (`ARCH-10`).
- `mycelium.sim` has no transitive network, GPU, windowing or FFI dependencies. `mycelium.engine` uses `mycelium.net` and `sgl.net` and has no GPU or windowing dependency (`ARCH-6`).
- `mycelium.client` (release client facade) has zero transitive dependency on `mycelium.director`, `mycelium.loader`, or `mycelium.protocol` (`ARCH-7`).
- Warmed-up simulation ticks and render extraction pass `@budget(max_heap_allocs: 0)` (`ARCH-4`).
