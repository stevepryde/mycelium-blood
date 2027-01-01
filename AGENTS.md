# Agent Instructions — Mycelium Engine for Blood

Mycelium Engine for Blood is an AI-first game engine written in [Blood `0.0.30`](https://github.com/anomalyco/blood) on top of [SGL for Blood](https://github.com/stevepryde/sgl-blood). AI coding agents are the sole authors and maintainers of both this engine and the games built on it; the human owner steers visually and spatially from inside the running game (`D-1`, `D-11`, `D-12`).

Never assume a person writes Blood/RON/Slang by hand or performs authoring steps in a traditional GUI editor. Every build, hot-reload, spatial inspection, visual/audio capture, automated QA audit, simulation fork, playtest, and release export must be deterministic and drivable programmatically by agents.

## Hard rule — never let experiments drive the design

**Never let experiments drive the design.** Before experimenting, state the
required behavior, the underlying model, the invariants it must preserve and
the simplest architecture that satisfies them. Start from first principles
and established practice. For a port, trace the reference implementation
end to end and explain any deliberate departure.

Use experiments to isolate a defect, falsify a hypothesis or verify a
design. State the prediction and an independent way to tell if it is wrong.
If the evidence contradicts the model, stop patching. Revisit the assumptions
and design before changing the implementation. Never accumulate special cases,
tuned constants or extra passes because individual experiments looked better.

Before shipping, review the whole path again from first principles. Remove
experimental machinery and any complexity that the design cannot justify.
Verify the result on isolated cases and the real workload, including cases
outside the original failure.

### First-principles architecture & review workflow

Protect output quality first—never weaken review rigor or reasoning effort in
ways that cause extra rework rounds:

1. **Direct Implementer vs. Design Gate:**
   - For **complex rendering, ECS/CoW/hot-reload, physics, worldgen, netcode, or
     ABI architecture**, run a pre-coding **Design Gate (`gemini-4-carbon` at
     `high`, or `gpt-6.3-astra` at `high`/`xhigh`)** to pin down the model,
     invariants, and a **numbered contract checklist (3–6 items per pass)**.
   - For **routine engine wiring, plumbing, or well-specified fixes**, implement
     directly in one warm session without an extra coordinator hop.
   - Keep **`high` effort** for complex Blood engine/rendering/concurrency
     implementation; use `medium` only for straightforward, well-specified
     plumbing (or `gpt-6.2-sol` at `medium` for tightly-scoped mechanical
     checklists), and escalate immediately to `high` on any non-obvious failure.
2. **100% Verbatim Handover + Completion Matrix:**
   - Save the architect's or reviewer's **exact, verbatim** contract, math, and
     blockers to a `.md` file and pass that file path directly—**never summarize
     or paraphrase**.
   - Before declaring an implementation or remediation pass done, the implementer
     must emit a **Completion Matrix** mapping every numbered requirement
     `#1..#N` → exact `file:line` → exact test/assertion name (or `BLOCKED`), so
     nothing is silently dropped before review.
3. **Mandatory Fresh-Context Adversarial Review & Delta Re-Review until `APPROVE`:**
   - For non-trivial rendering, ECS, physics, worldgen, netcode, or engine
     changes, run a **fresh, zero-history adversarial reviewer at `high` effort**
     (`Carbon` for core rendering/physics/math/ABI parity; cross-model `Astra` ↔
     `Neon` for general engine work) scoped to the exact diff range and target
     files—probing invariants, coordinate/precision edge cases, boundary clamping,
     hot-loop CPU/GPU allocations, native vs `wasm32`/WebGPU parity, linear
     ownership/error paths, and test falsifiability.
   - After fixing any blockers, **always run a fresh delta re-review until
     verdict is `APPROVE`**. On any unexpected failure, stop and report the exact
     measurement instead of weakening assertions or improvising patches.

## Non-Negotiable Invariants

1. **100% Blood + RON + Slang (`D-1`):** Game shaders are `.slang` callbacks compiled by the pinned SGL tools (`D-48`). There is no embedded scripting language. All gameplay logic, procedural generation, and custom playtest probes are pure Blood (`caps: []`, no `ffi`) inside a game's `pkg/game_logic`. Authored data files use `.ron` (parsed by `mycelium.ron`) for parity with Rust Mycelium; `world.annotations.json`, `.mcp.json`, and MCP/control-channel wire messages use JSON (`std.json`).
2. **Host-Owned State & Clean Package Boundaries (`D-2`..`D-7`, `ARCH-1`, `ARCH-2`):**
   - Authoritative state lives in `mycelium.ecs`'s 64 KiB Copy-on-Write archetype pages and host `Arena` (value/Pod components + `SymbolId`/`BlobId`/`SliceId` handles — never heap pointers escaping a hot-reloaded module).
   - `mycelium.ron`, `mycelium.schema`, `mycelium.api`, `mycelium.ecs`, `mycelium.world`, `mycelium.protocol`, and game `game_logic` must **never** declare `ffi`, `allow_ffi`, or depend on `sgl.gpu`, `sgl.r3d`, `sgl.r2d`, `sgl.host`, `sgl.audio`, `sgl.input`, or `http`.
   - Native FFI is confined strictly to `mycelium.loader` (native `dev-hot` dynamic library shim) and `sgl-blood`'s own FFI packages consumed by `mycelium.render`, `mycelium.director`, and `mycelium.client*`.
   - Release stripping and zero-GPU servers are enforced by package separation (`mycelium.engine` headless/server, `mycelium.client` release presentation, `mycelium.client_dev` live Director + hot-reload).
3. **Zero Steady-State Per-Frame & Per-Tick Allocations (`ARCH-4`, `REN-10`, `D-21`):** Render loops, simulation ticks, and other hot paths must allocate neither CPU heap storage nor GPU resources (buffers, textures, views, bind groups, pipelines) once warmed. Preallocate, pool, and cache resources on their owners, clear and reuse scratch vectors/buffers, and grow capacity only when enlarging a pool, resizing, streaming a new chunk, or reconfiguring. In `sgl.r3d` render paths, use `BytePacker`, `write_stage_words`, `fill_zero_u32`, and `view_buffers_into` for reusable uploads and bindings. Verify hot paths with `@budget(max_heap_allocs: 0, max_buffer_copies: 0)`, `std.perf.heap_allocs()` / `buffer_copies()`, and `sgl.gpu_mock` resource-creation checks.
4. **Large-World First & Pure-Blood Physics (`D-15`..`D-20`):** Never build flat global scene or global `TriangleSet` assumptions. All spatial systems operate on `(ChunkCoord, LocalPos)` chunks, `ProcGen ⊕ .region.ron Stamps ⊕ Entities` layers, chunk-aligned `sgl.r3d.Scene.move_origin`, chunk-local pure-Blood `sgl.physics` worlds (no rigid-body FFI; respecting `4,096` triangle/cell query caps), `Mobility.Static` defaults, and dirty-checked skeletal deformations.
5. **Linear Ownership & Native/Browser Parity (`ARCH-10`, `D-25`):** Linear owners (worlds, render bridges, `sgl.r3d` scenes/views, audio outputs, capture writers, network handles, dylib generations) are released explicitly (`Type.release(move x)` / `defer` / `errdefer`). Desktop native (`sgl.host` + `scripts/sgl-cc`) and `wasm32-unknown-unknown` (WebGPU) are both first-class targets.
6. **SGL Upstream Boundary (`ARCH-11`, `D-26`):** Consume `sgl-blood` packages at one shared Git revision pinned in `package.lock` (`https://github.com/stevepryde/sgl-blood.git`). Never fork or vendor patched SGL code; land reusable rendering, audio, physics, or transport primitives upstream in `sgl-blood`.
7. **TLS backend (`D-51`):** Anything that actually uses TLS (`wss`/`https` clients, downloads, `jwt`/`crypto.Crypto`) must take the backend from **one** shared layer, `mycelium.tls_backend.TlsBackend`, provided once at each `main`/`test` root. Mycelium's MCP/HTTP/WebSocket surfaces are plaintext `127.0.0.1`, so the layer stays `pub layer TlsBackend = { tls.Disabled }`. Blood 0.0.30 ships `tls.awslc` / `crypto.awslc` and removes the openssl backends. The switch target is exactly `provide { tls.awslc.Sys, tls.awslc.Live }` with `Dep { name: "tls.awslc", source: .Blood, allow_ffi: true, caps: [.Fs, .Random] }` as a **direct** dep of every package whose `main`/`test` provides it (Blood only lets main/test provide a C service from a direct FFI dep), plus `allow_ffi: true` on local path edges that reach it transitively. Downstream `Dep` and `Grant` entries for `crypto.awslc` must declare `caps: [.Random]` (`crypto.awslc.Live` does not add `std.sys.Random` to `needs`). AWS-LC lacks RSA-PSS-PSS. Packages that never need TLS omit the layer.

## Read by Task

| Task | Owning Contract |
| --- | --- |
| Plan or implement an engine package, or check the 4-phase build order | [Spec Index & Roadmap](specs/README.md), [Architecture](specs/architecture.md), [Decisions](specs/decisions.md) |
| Work on RON parser, schema reflection, CoW ECS, hot-swap, rewind, or trap rollback | [ECS and Hot Reload](specs/ecs-and-hot-reload.md) |
| Work on chunk streaming, `ProcGen ⊕ Stamps`, prefabs, `Lineage`, `sgl.physics`, or tiled NavMesh | [World and Procedural Generation](specs/world-and-procgen.md) |
| Work on `sgl.r3d`/`sgl.r2d` rendering, `AgentView`, GPU readback ring, audio telemetry, or MP4 capture | [Rendering and Media](specs/rendering-and-media.md) |
| Work on `mycelium.dev` MCP server, Director Mode (`@pin`/`@zone`, rewind, `@tune`), `audit_region`, or bots/tapes | [Director and Agent Loop](specs/director-and-agent.md) |
| Work on `standalone`/`server`/`client` netcode, `Predictor`, or chunk-AOI replication | [Multiplayer](specs/multiplayer.md) |
| Work on `myce` CLI, game template, automated asset daemon, `game.bundle`, or exports | [Projects and Export](specs/projects-and-export.md) |
| Build games or update game-facing APIs, directives, content, CLI or MCP tools | [Game Agent Reference](docs/README.md) |

## Verification Commands

Run from the repository root (`workspace.blood` pins Blood `0.0.30`):

```sh
blood check                                     # Type-check & ownership verify workspace
blood --json check                              # Read diagnostics as JSON
blood lint                                      # Soundness, style & dead-code lints
blood test --skip-tag slow                      # Fast loop without compiler and game builds
blood test --failed                             # Rerun failures from the last Blood test run
blood test                                      # Run all unit/integration tests
blood test <package-name>                       # Run one package's tests (e.g. mycelium.ron)
BLOOD_NO_VERDICT_CACHE=1 blood test <pkg>       # Bypass test verdict cache when debugging
blood bench --samples 5                         # Engine hot paths, add -k SUBSTR to focus
blood guide perf                                # Benchmarks, profiles, budgets and PGO
blood map --sig 'mycelium.*'                    # Inspect exact signatures across packages
blood show --callers mycelium.ecs.World.spawn   # Find direct callers before changing an API
blood guide list                                # Blood 0.0.30 language/std/ffi/traps reference
```

## Workflow & Engineering Discipline

- **Spec before code:** If an implementation reveals a better boundary or contradicts a spec, amend the owning `specs/*.md` and record/supersede the decision in [specs/decisions.md](specs/decisions.md) in the same change. Leave no compatibility shims or dead paths behind (`ARCH-12`).
- **Performance:** Warm fixtures before timing. Use private test wrappers for budgets and keep engine benchmarks in `*_bench.blood` so local game snapshots exclude them. Interleave runs on one machine before changing layouts. See [Performance and budgets](docs/gameplay-api.md#performance-and-budgets).
- **Cohesion:** Keep `.blood` modules focused on a single responsibility (split files before ~600 LoC where distinct concerns emerge).
- **Blood `0.0.30` rules:** Prefer `blood guide` / `blood map` over guessing stdlib or `sgl.*` signatures. Avoid hidden clones (`v.get_view(i)` / `v[i]` over `v.get(i)`), use `std.SecureMap` for untrusted keys, and test zero-allocation hot paths with `@budget(max_heap_allocs: 0, max_buffer_copies: 0)` / `std.perf.heap_allocs()`. In `match`, `is`, `let`, `catch`, and `quote` patterns, `{ CONST }` always binds a local; write `{ CONST: CONST }` to match a const or unit variant. `pub impl` is a syntax error; `priv impl` with an all-public head is a privacy violation — write a bare `impl`, and do not put `pub`/`priv` on `impl` methods or `layer` operations. Do not name root-namespace tests `"~impl:..."`. Native FFI manifests use `Ffi.links` (run `blood rewrite --pass ffi-links --apply` for leftover OS sections). `std.sys.Poller` is move-only; `std.os.from_raw` and watch fd helpers need `std.os.Libc`. Do not rebind a lent local while an inline slot borrow from it is still live, including across sibling call arguments; returning or storing a `view buf<T>` from a lent local is `view_escapes` — bind a fresh local, finish the borrow, or clone. Blood `hot_state_abi` is v15 and `hot_box_tag` is v3 — rebuild `--export-rt` hosts and `--dylib`/`cdylib` plugins together. Non-Windows AArch64 needs Clang 18+ or Apple Clang 17+.
- **Determinism & allocation guards:** Accompany ECS, physics, worldgen, and netcode features with canonical `BLAKE3` `state_digest()` (`sgl.core.StateHasher`) tests and zero-steady-state-allocation tests.
