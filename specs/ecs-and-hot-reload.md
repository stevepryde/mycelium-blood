# ECS, RON, and Hot Reload

`mycelium.ron`, `mycelium.schema`, `mycelium.api`, `mycelium.ecs`, and `mycelium.loader` own RON parsing/serialization, component schema reflection, 64 KiB Copy-on-Write columnar world state, deterministic system execution, dynamic-library hot-reload, trap rollback, 60-second rewind previews, and `<1 ms` world forks (`D-1`..`D-8`).

## Pure-Blood RON (`mycelium.ron`)

- **RON-1 — Syntax coverage.** `mycelium.ron` must parse and serialize the RON subset used across Mycelium authored files (`engine.ron`, `*.prefab.ron`, `*.region.ron`, `*.mat.ron`, `*.tape.ron`, `tuning/*.ron`, `assets/LICENSES.ron`):
  - Scalars: `bool`, signed/unsigned integers (decimal, hex `0x`, binary `0b`, octal `0o`, `_` separators), IEEE-754 floats (`f32`/`f64`, scientific notation; finite check enforced by schema callers), chars (`'a'`, escapes), quoted strings (`"..."` with `\n \r \t \\ \" \0 \xNN \u{...}`) and raw strings (`r#"..."#`).
  - Compounds: unit `()`, tuples `(a, b)`, lists `[a, b]`, maps `{ k: v }`, named structs `Name(field: val, ...)` and anonymous structs `(field: val, ...)`, enum variants (unit `Foo`, tuple `Foo(a, b)`, struct `Foo(x: 1)`), `Some(v)` / `None`.
  - Comments & trivia: `//` line comments, nested `/* ... */` block comments, trailing commas, and optional `#![enable(...)]` extension headers (`implicit_some`, `unwrap_newtypes`, `unwrap_variant_newtypes`).
- **RON-2 — Exact source spans & diagnostics.** Every parsed `mycelium.ron.Node` retains byte offsets and 1-based `(line, col)` spans. Parse errors return a typed `mycelium.ron.Error` containing `ErrorKind`, message, byte offset, `(line, col)`, and context token — never trapping on malformed or adversarial input (including deep nesting in values or block comments, which must fail cleanly once `MAX_DEPTH = 128` is exceeded).
- **RON-3 — Canonical formatting & round-trip.** `to_ron_pretty()` and `to_ron_compact()` serialize valid representable `Document`/`Node`/`Value` trees deterministically (preserving field/entry order and rejecting unrepresentable manually-constructed AST shapes such as empty structs, empty anonymous tuples, or invalid identifiers with `ErrorKind.InvalidAst`) such that `parse(serialize(v)) == v` for all finite representable values.
- **RON-4 — Zero-FFI purity.** `mycelium.ron` declares `caps: []`, zero `ffi`, and zero external dependencies beyond Blood `std`.

## Data Model & Schema Reflection (`mycelium.schema`, `mycelium.api`)

- **ECS-1 — Generational `EntityId`.** An `EntityId` is a non-zero `u64` packing a 32-bit slot index and a non-zero 32-bit generation. Despawned slots increment generation on reuse; stale `EntityId` lookups return `.None` in `O(1)`.
- **ECS-2 — Built-in entity headers.** Every live entity carries an engine-owned header column: `parent: Option<EntityId>`, intrusive first-child / sibling links (allocation-free deterministic hierarchy traversal), `flags: EntityFlags` (`VISIBLE`, `ENABLED`, `PERSISTENT`, `STATIC`), `name: SymbolId` (`SymbolId.EMPTY` when unnamed), and `lineage: LineageId` (`LineageId.DYNAMIC` when spawned imperatively).
- **ECS-3 — Value-only `@repr(C)` components (`D-6`).** Every component registered by engine or `game_logic` must be `@derive(Copy)` `@repr(C)` with deterministic zero-initialized padding. Allowed `FieldKind`s:
  - Primitives: `bool`, `u8`, `u16`, `u32`, `u64`, `i8`, `i16`, `i32`, `i64`, `f32`, `f64` (`NaN` and `±Inf` rejected at validation boundaries).
  - Math (`math`): `Vec2`, `Vec3`, `Vec4`, `IVec2`, `IVec3`, `Quat`, `Mat4`, `ChunkCoord` (`IVec3`).
  - Handles: `Option<EntityId>`, `SymbolId` (host-interned immutable UTF-8), `AssetId`, `BlobId` / `SliceId` (immutable CoW slice in host `Arena`).
  - Composites: fixed arrays `[T; N]`, nested `@repr(C)` schema structs, and `@repr(C, u32)` tagged enums containing only `FieldKind` fields.
  - Heap-owning types (`Box`, `Vec`, `str`, `Map`, raw pointers) inside components are rejected by schema validation.
- **ECS-4 — `SchemaDescriptor`.** The generator emits a validated `mycelium.schema.Descriptor` for each annotated type. Its fields include
  - `slug: str` (globally unique `lower_snake_case`, e.g. `"health"`, `"transform3d"`),
  - `slug_hash: u64` (FNV-1a 64-bit hash; collision checked at registration),
  - `layout_hash: sgl.core.Digest` (canonical `BLAKE3` over field names, `FieldKind` tags, byte offsets, size, and alignment),
  - `size: u64` (at most 65,536 bytes), `align: u64` (a power of two up to 4,096 bytes, including for empty markers), `flags: ComponentFlags` (`REPLICATED`, `PREDICTED`, `SPATIAL`, `TUNEABLE`),
  - `fields: Vec<FieldDescriptor>` (name, `FieldKind`, byte offset, default bytes, optional `TuneRange { min, max, step, unit }`),
  - `default_bytes: Vec<u8>` (canonical zero-padded default image).
- **ECS-5 — Stable host `ComponentId` binding.** Archetype lookup, queries, serialization, replication, and MCP inspection key components solely by host-assigned dense `ComponentId` (`u16`, resolved from `slug` / `slug_hash`), never compiler-internal type IDs. Modules bind their cached `ComponentId` slots at load/init time and validate against the world's slug table so fresh and migrated worlds can run the same module concurrently.

### Game declarations and generated registration

Place one directive on the line immediately above each public declaration in `pkg/game_logic/src`. Put Blood attributes before the directive. The generator uses sorted relative paths, then declaration order within each file. It ignores `*_tests.blood` and `generated_manifest.blood`. A type defaults to its snake-case name and a function to its declared name. Use `slug = "lower_snake_case"` to override either. Slugs must be unique.

```blood
@repr(C)
@derive(Copy)
// @component(replicated, predicted)
pub struct SampleActor { pub health:u32 = 100 }

@repr(C)
@derive(Copy)
// @tune
pub struct Movement {
    // @tune(min = 0, max = 100, step = 0.5, unit = "m/s")
    pub speed:f32 = 10.0,
}
```

- Systems and probes may declare `needs { mycelium.api.Spatial }`. The generator rejects other services and keeps procgen independent of residency. Both generated dispatch functions carry this effect. Host shells bind it lexically for a single invocation.
- `@component` accepts the flags `replicated`, `predicted`, `spatial` and `tuneable`. A resource marked `@tune` has one row per world. Use `@event` and `@intent` for message rows. A nested `@schema_value` contributes a record layout without occupying a registry slot.
- Field-level `@tune` on a component, resource or schema value requires a scalar literal and finite `min < max`. The optional step defaults to zero and the unit to an empty string. The generator records half-open UTF-8 byte offsets, including any sign and type suffix. Director registers them with the loaded generation alongside RON sources. For example, patch `movement.speed` and invoke `commit_tuners` to edit the Blood default. A resource edit targets a singleton. A pinned component edit targets one instance and may persist its declaration default. Track the instance value separately from that default across compatible field moves and widening. Reject overlapping owners, conflicting edits to one declaration, and stale baselines. Refresh and commit check the owning declaration, field name and scalar type against the current source.
- Each type gains `ROW_SIZE`, `schema()`, `read_bytes(bytes)` and `write_bytes(mut bytes)`. Rows use natural C alignment, zero padding and little-endian lanes. Defaults accept typed scalar literals, vector and quaternion constructors, fixed arrays and nested values. Partial record literals override the named fields at their schema offsets and retain declared defaults for omitted fields. Schema IDs use their raw integer width. Blood 0.0.30 provides floating vectors in `math`. Use `mycelium.schema.IVec2` and `mycelium.schema.IVec3` for integer lanes on this toolchain. Qualify names as required by Blood.
- **Typed access (D-47).** Each `@component` gains `T.get(world,entity)`, `T.each(world,visit)`, `T.each_mut(mut world,visit)`, `value.insert(world,mut q,entity)` and `T.remove(world,mut q,entity)`. Resolve the declared slug in the current view. A missing binding produces no match or command. An absent entity row reads as `.None`. Read visitors receive an entity and decoded value. Mutable visitors edit one decoded value at a time and write it back through the host’s writable page view. This retains copy-on-write, validation, presentation restrictions and rollback. Inserts and removals go through the command queue. Built-in components expose the same operations on `T.ROWS`, with the inserted value as the last argument. Blood 0.0.30 treats a generic `T.decode_row(page_bytes)` as a view of the page, so `Column.each_mut` copies the row into scratch bytes and calls `ComponentRow.edit_row`; each concrete impl constructs an owned value before the visitor mutates it.
- Resource `@tune` types gain `T.get(world)` returning an optional value and `value.write(mut q)`. Game `@event` types gain `value.emit(mut q)` and `T.each(world, visit)`. An `@intent` gains `value.send(player, mut q)` and `T.each(world, visit)` with the player ID before the payload. Generated helpers use the schema’s canonical sizes and hashes, including empty marker rows, without per-row heap allocations. These methods add no ABI operations.
- `@system` defaults to `phase = Gameplay` and `domain = Authority`. Phases are `PreSim`, `Gameplay`, `Physics` and `PostSim`. Domains are `Authority`, `Predicted` and `Presentation`. Use `before = ["other"]` and `after = ["earlier"]` for scheduling. Systems take exactly three parameters (D-50). Use typed helpers or `world.component_id(slug)` for dynamic lookup. Generated `game_logic.run_system(index, frame, mut world, mut q)` requires `mycelium.api.Spatial`. Only systems that query geometry need to declare that service.
- `@probe` takes an optional description. Return `.None` while pending. `@procgen` takes a signed priority, defaulting to zero.

```blood
// @system(phase = Gameplay, domain = Predicted)
pub fn update<W:mycelium.api.WorldView,Q:mycelium.api.CommandQueue>(
    frame:mycelium.api.SystemFrame, mut world:W, mut q:Q)

// @probe(description = "Check arrival")
pub fn arrival<W:mycelium.api.WorldView,Q:mycelium.api.CommandQueue>(
    step:u64, frame:mycelium.api.SystemFrame, mut world:W, mut q:Q) -> Option<mycelium.api.ProbeOutcome>

// @procgen(priority = -1)
pub fn terrain(ctx:mycelium.api.ChunkGenCtx, mut out:mycelium.api.ChunkGenOutput)
```

Static and hot builds call the same indexed dispatch functions. The native wrapper runs game code in a scoped Blood task. The export thread serves synchronous host operations and retains exclusive access to the loader callback. Each concurrent dispatch borrows its own channels and scratch buffers from the generation. Refresh players, symbols and blobs in place before each dispatch and release the storage on unload. A component or tuner read copies only an exact-sized successful result. Completed probes submit one JSON outcome. Chunk generation returns the declaration-order binary representation from `ChunkGenOutput.encode`, with little-endian scalars and 64-bit collection and text lengths.

The native logic ABI is version 6. The adapter uses the bound component ID slice to associate validation plans with dense slots before gameplay dispatch. Operations 32 through 36 append Raycast3d, GroundUnder, LineOfSight, OverlapSphere and NavPath after PlayerAvatar. The replicated HudAnchor2d descriptor participates in the engine API hash. Host operation 30 (`RequestSceneLoad`) carries no payload. A successful tick coalesces requests from `CommandQueue.request_scene_load()` into one presentation signal. Rollback discards the signal. The host stops local catch-up at that tick and clears the accumulated clock fraction. In network play, prediction and replication keep their own clocks. Rebuild the game module and host together when updating the ABI.

## 64 KiB Copy-on-Write Storage (`mycelium.ecs`)

- **ECS-6 — CoW archetype pages (`D-7`).** Every archetype table partitions entities into fixed **64 KiB `Page` blocks** managed by explicit reference-counted handles (`PageHandle` / refcount table owned by the host). Each page stores contiguous SoA columns (`capacity = floor((65536 - header) / sum(component_sizes))`) plus per-column dirty-tick stamps; rare rows exceeding 64 KiB fall back to a `capacity = 1` overflow block under the same refcounted CoW discipline (matching Rust `mycelium-ecs`).
  - Reading a page borrows directly with zero copy.
  - Each dirty stamp includes a world-local write revision so barriers within one tick and prediction clock resets remain distinguishable. Readers keep independent cursors. A bounded journal identifies changed headers, transitions and despawns, including entities with no surviving rows. Readers that miss journal entries or encounter a new world, restore, rollback or schema generation rebuild from current rows. These cursors and revisions stay outside the canonical digest.
  - Writing a column on a uniquely owned page (`refcount == 1`) mutates in place with **zero heap allocation and zero copy**.
  - Writing a column on a frozen page or a shared page (`refcount > 1`, retained by a snapshot, rewind checkpoint, or active fork) claims one 64 KiB block from the host's pooled page freelist, copies the 64 KiB block, decrements the old refcount, and mutates the private copy.
  - Linear ownership: `World` and `WorldSnapshot` explicitly release page refcounts back to the pool on `release(move ...)`.
- **ECS-7 — Host `Arena` CoW.** Interned `SymbolId` tables are append-only per world lineage; `BlobId` / `SliceId` payloads up to 64 KiB live in 64 KiB CoW arena pages under the same refcounted discipline (payloads `> 64 KiB` use dedicated immutable large-blob blocks), so snapshots and forks share variable-length strings/paths/inventories in `O(1)`.
- **ECS-8 — Snapshots, Rewind Ring, and `<1 ms` Forks.**
  - `World.snapshot()` clones only page handle tables, entity slot directory pages, RNG cursor, tick counter, active event ring header, and chunk delta headers — completing in **`<100 µs` for 100,000 entities**.
  - **Opt-in rewind ring (dev).** While enabled, retains 60 seconds of recorded input and periodic CoW checkpoints (plus checkpoints on edits and chunk residency changes) to reconstruct read-only inspection worlds.
  - **`World.fork()`** retains local handles under the same semaphore-gated host for snapshots and rewind. A reentrant lease on the same thread traps.
  - **`World.fork_isolated()`** gives simulation workers a private host and shares frozen data by handle index (`D-54`). The first fork and chained unmodified forks copy no page payloads. A pinned base can require copying pages written since the freeze. Unmodified simulation forks target `<1 ms` (`AGT-9`).
- **ECS-9 — Canonical `BLAKE3` World Digest.** `World.state_digest()` feeds tick, RNG cursor, sorted live non-local `EntityId`s, entity headers, and every authoritative component's declared field bytes (skipping padding via `SchemaDescriptor`, normalizing `-0.0` to `+0.0`, hashing `SymbolId`/`BlobId`/`SliceId` handle values directly for zero-alloc `O(entity_bytes)` speed) into `sgl.core.StateHasher`, yielding a target-independent 32-byte `sgl.core.Digest` (`ARCH-5`).

## Deterministic System Execution & Causal Trace

- **ECS-10 — Fixed Step Schedule.** Each authoritative `SimWorld.step(inputs)` executes deterministic phases in strict order:
  1. Advance `tick += 1`; apply queued structural world/region/scene transitions.
  2. Ingest tick-stamped player `ActionState` edges and external commands.
  3. **`PreSim`** systems (timers, lifecycle hooks, AI sensor refresh).
  4. **`Gameplay`** systems (`game_logic` systems in topological `before`/`after` order; ties broken lexicographically by `slug`).
  5. **`Physics`** systems (built-in 3D/2D `sgl.physics` movers, sweep contacts, trigger overlaps).
  6. **`PostSim`** systems (`game_logic` reaction handlers, hierarchy world-matrix & spatial broadphase cache refresh).
  7. Flush deferred `Commands` (`spawn`, `despawn`, `insert`, `remove`, typed events) deterministically at each phase barrier in ascending `(system_index, lane, sequence)` order.
  - In standalone play, sample `GameplayPause` at the tick boundary; while active only presentation runs while tick numbers and input history keep advancing (`D-35`).
- **ECS-11 — Typed Event Ring.** Gameplay events live in double-buffered typed ring queues (readable during current and next phase, cleared after `PostSim`), capped by `max_events_per_step` (`65,536` default).
- **ECS-12 — Causal Trace Ring (dev).** Records up to `8,192` recent structural commands, emitted events, trap reports, and sampled component mutations `(tick, phase, system_slug, entity, component_slug, old_bytes, new_bytes)`. Disabled in release builds with zero overhead.

## Dual-Linkage Blood Hot Reload & Trap Isolation (`mycelium.loader`)

- **HOT-1 — `LogicVTable` ABI Contract (`D-3`).** `mycelium.api` defines a `@repr(C)` `LogicVTable` carrying `abi_version: u32`, `compiler_version_hash: u64`, `engine_api_hash: [u8; 32]`, schema/system/procgen/probe descriptors, and `bind_ids`.
  - ABI 6 requires system snapshots, lazy column reads, ordered write batches and rejected-write records. It passes the world seed and a separate 64-bit stage seed to `mycelium_logic_generate_chunk`. The host derives the stage seed from the world seed, chunk and stage slug, including the region slug and stamp key for `RunGenerator`. Both static and hot calls preserve `ctx.world_seed` and initialize `ctx.rng` directly from this stage seed. A buffer retry uses the same seeds and declaration index. Reject earlier ABI versions before dispatch.
  - Host call 31 (`PlayerAvatar`) resolves one player to the live entity in the current world or returns `NotBound`. The host binds the authority or predicted replica with the input frame. The static and hot `WorldView` expose that same binding during prediction and replay.
  - Under native `dev-hot`: a generated thin shared-library wrapper compiles `game_logic` via `blood build --dev --opt 2 --emit cdylib` (or `--emit dylib`), exporting `mycelium_logic_entry() -> Ptr<LogicVTable>` while `game_logic` itself keeps `caps: []` and zero `ffi`.
  - Cache component IDs across systems while the manifest and bound slot layout match. Snapshot flags, player and presentation input and reservation cursors once per invocation. Refresh only appended symbols and blobs, invalidating on a shorter or changed prefix.
  - Fetch columns on first access and index rows by entity. Validate rows and writable page runs with the same compiled plans as static dispatch. Keep the prior bytes on rejection and record the fault in order with accepted edits and commands. Only a clean worker join permits a single batch to reach the host. Structural edits retain the normal command barrier.
  - Under release, server, `wasm32`, and tests: the exact same `game_logic` package links statically via a safe Blood `logic_vtable()` entry.
- **HOT-2 — Background Build & Epoch Swap.** When `mycelium.dev` detects changes under `pkg/game_logic/`:
  1. Runs `blood build ... --dev --opt 2 --emit cdylib --format=json` asynchronously while the game continues running at full frame rate.
  2. On compiler refusal: keeps the current generation running and publishes structured `file:line:col` diagnostics to `build_status` and Director.
  3. On success: copies the artifact to `.mycelium/hot/libgame_logic_gen<N>.<ext>` and sends `SwapLogic { gen: N, path }` over the control channel.
- **HOT-3 — Tick-Boundary 3-Way Schema Migration (`D-8`).** At the tick barrier:
  1. Verify `abi_version`, `compiler_version_hash`, and `engine_api_hash`.
  2. Unchanged `layout_hash`: keep archetype pages untouched (`O(1)`).
  3. Changed `layout_hash`: rewrite affected pages once using the 3-way field rule (preserve gameplay-mutated fields of identical/widened compatible `FieldKind`, update unchanged fields to new authored/default values, initialize added fields from prefab override or default, drop removed fields).
  4. Bind `ComponentId`s, swap active `LogicVTable`, and keep up to `4` retired library handles parked until all detached workers and trace frames finish using them before `dlclose`.
- **HOT-4 — Trap Rollback Transaction.** In dev builds, before `SimWorld.step`, the host takes a `<100 µs` CoW `pre_tick_snapshot`. Each hot-loaded `@export` system/generator/probe call checks `blood_last_trap_code()` immediately upon return:
  - If a trap occurred (non-zero trap code): restore `pre_tick_snapshot`, record the trap code and message (`blood_last_trap_msg()`) against the faulting `system_slug`, fault-pause that system until the next `SwapLogic`, and **keep the window, GPU renderer, and MCP connection alive**.
- **HOT-5 — Infinite-Loop Watchdog.** `mycelium.dev` monitors tick heartbeats; if a tick exceeds `watchdog_ms` (`500 ms` default), `mycelium.dev` captures a diagnostic sample, terminates the wedged process, respawns it from the last periodic CoW checkpoint in `.mycelium/recovery.snap`, and reports the fault to the agent.

## Acceptance

- `mycelium.ron` round-trips every Mycelium `.ron` fixture with exact `(line, col)` spans and refuses malformed/over-nested inputs cleanly without trapping (`RON-1`..`RON-4`).
- Adding `armor: f32` (default `25.0`) to `Health` and hot-swapping into a 10,000-entity world preserves live `hp`, initializes `armor == 25.0`, and completes in `<450 ms` (`ECS-6`, `HOT-2`, `HOT-3`).
- `World.fork()` on a 50,000-entity world completes in `<1 ms`; mutating 100 entities copies only touched 64 KiB pages; steady-state tick passes `@budget(max_heap_allocs: 0)` (`ECS-6`, `ECS-8`, `ARCH-4`).
- Scrubbing back 1,200 ticks in the rewind ring and stepping forward reproduces the exact 32-byte `BLAKE3` `state_digest()` (`ECS-8`, `ECS-9`).
- A deliberate trap inside a hot-loaded `Gameplay` system restores the exact pre-tick digest and keeps rendering and MCP alive (`HOT-4`).
