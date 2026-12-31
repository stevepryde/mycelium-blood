# Gameplay in Blood 0.0.29

## Simulation tests and host integration

In a local engine snapshot, add `test_deps: [Dep { name: "mycelium.sim" }]` with `test_caps: []` to run `mycelium.sim.Simulation` from gameplay tests. Keep `mycelium.net` and `sgl.net` in host packages. The client and server types are `mycelium.net.NetClient` and `mycelium.net.NetServer`.

For a custom network host, call `NetClient.sample_remote_poses(alpha, mut presentation.remote_roots, mut presentation.remote_bones)` before extraction. Use the fraction of a network tick elapsed since the last poll. Remote rigs play two ticks behind the server and hold during packet gaps. The predicted avatar stays on its own clock.

For a custom client, call `Session.apply_events` and `advance_frame`, synchronize the assets for the new tick, then call `present_frame`. Pass the active module’s generator and an empty mesh slice for automatic camera streaming. Passing meshes directly makes the caller responsible for residency. Settle only a rendered frame. Use the split calls when changing levels or generations, or when the game generates chunks.

In a predicted system, iterate `world.players()` and look up each `world.player_avatar(player)`. The host supplies the local entity for the current world. Player IDs, server entity IDs and client entity IDs are distinct. An unbound or despawned avatar returns `.None`. Read that player’s actions and aim through the same view on authority, prediction and replay.

## Performance and budgets

In `pkg/game_logic/src/*_bench.blood`, use `pub fn bench_motion(mut b: std.perf.Bencher) -> u64` without type parameters, `needs`, `fails` or `requires`. Prepare and warm the fixture once, run one operation per `while b.step()` and consume its result with `.black_box()`. Return a per-operation checksum that stays stable when Blood changes the iteration count. Defer release of linear owners. In tests, call a private wrapper marked `@budget(max_heap_allocs: 0, max_buffer_copies: 0)` after warm-up. A trap identifies the allocation or copy. Borrow rows and reuse scratch buffers.

`myce bench` regenerates bindings, creates a missing lock and runs Blood from the game root. The optional filter matches a substring. Interleave old and new runs on one machine. Use a separate profile baseline for a deterministic, finite executable with stable output.

```sh
mkdir -p out
myce bench motion --samples 5 --save ./out/motion.json
myce bench motion --samples 5 --compare ./out/motion.json
blood profile ENTRY --alloc --save ./out/profile.json
blood profile ENTRY --alloc --compare ./out/profile.json
blood profile ENTRY --static
```

Replace `ENTRY` with the workload entry point. Use `--alloc` to locate allocations and copies, and `--static` to inspect remaining traps and spills. In the engine checkout, `blood bench --samples 5` covers ECS iteration and forks, physics, navigation, simulation, network deltas and CPU render extraction.

For profile-guided optimization, build the matching `client.main` or `server.main` with `blood build ENTRY --release --opt 3 --pgo generate`. Run a representative workload and merge its raw profiles with the matching LLVM tool, e.g. `llvm-profdata merge *.profraw -o out/game.profdata`. Inspect counts with `blood profile --profdata out/game.profdata`. Pass the regular file to `myce export server --pgo out/game.profdata` or the corresponding `native` or `macos-app` export. Paths are relative to the game root. Web exports reject PGO. Keep profiles and baselines out of source control.

## Add a system, probe and terrain stage

Append this block to the generated `pkg/game_logic/src/game.blood`, inside its existing `namespace game_logic`. The starter’s predicted `tick_actor` calls `move_player`. Keep `visit_actors` for the shells’ fallback view. The system creates one charge reserve on tick 1. The terrain stage adds a plateau in the starting chunk, keeping the terrain bake local for each property trial. Run `reserve_exists` on a fresh standalone seed to check the spawn after the phase barrier.

```blood
@repr(C)
@derive(Copy)
// @schema_value
pub struct Capacity { pub maximum: u32 = 10 }

@repr(C)
@derive(Copy)
// @component(replicated)
pub struct Reserve {
    pub capacity: Capacity = Capacity {},
    pub charges: u32 = 0,
}

@repr(C)
@derive(Copy)
// @tune
pub struct ChargeRules {
    // @tune(min=0, max=10, step=1, unit="charges")
    pub initial: u32 = 3,
}

@repr(C)
@derive(Copy)
// @event
pub struct Charged { pub amount: u32 = 0 }

@repr(C)
@derive(Copy)
// @intent
pub struct Spend { pub amount: u32 = 1 }

// @system(phase=Gameplay, domain=Authority)
pub fn create_reserve<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    frame: mycelium.api.SystemFrame, mut world: W, mut q: Q) {
    if frame.tick != 1 { return }
    let rules = ChargeRules.get(world) ?? ChargeRules {}
    let actor = q.spawn(mycelium.schema.EntityFlags.DEFAULT_ACTOR)
    Reserve { charges: rules.initial }.insert(world,mut q,actor)
    Charged { amount: rules.initial }.emit(mut q)
}

// @probe(description="Check the first tick created one reserve")
pub fn reserve_exists<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    step: u64, _frame: mycelium.api.SystemFrame, mut world: W, mut _q: Q)
    -> Option<mycelium.api.ProbeOutcome> {
    let count = 0u64
    Reserve.each(world,{ _,_ => count += 1 })
    .Some(mycelium.api.ProbeOutcome { passed: count == 1, ticks_run: step + 1 })
}

// @procgen(priority=10)
pub fn plateau(ctx: mycelium.api.ChunkGenCtx, mut out: mycelium.api.ChunkGenOutput) {
    if ctx.chunk != mycelium.schema.ChunkCoord.ZERO { return }
    out.height_grid_resolution = 2
    for _ in 0..4 {
        out.height_samples.push(mycelium.api.TerrainSample { height: 1.0, material_id: 0 })
    }
}
```

Run `myce gen`, `blood check` and `blood lint game_logic` from the game root. `Spend` declares an intent only. To handle it, use `Spend.each(world,{ player,spend => ... })` in an authority system and validate sender and amount before mutating a row.

To exercise the example in `myce dev --headless`, use these [Director calls](mcp-and-director.md) on the same process. Replace `<id>` with the `fork_id` from the first call.

| Tool | Arguments | Expected observation |
| --- | --- | --- |
| `fork_world` | `{"from":"fresh_seed:7"}` | New fork at tick 0 |
| `run_probe` | `{"target":"<id>","probe":"reserve_exists","max_ticks":5}` | Passes in one tick on a detached copy |
| `step_sim` | `{"target":"<id>","ticks":1}` | Fork reaches tick 1 with the same digest |
| `query_entities` | `{"target":"<id>","components":["reserve"]}` | One reserve |
| `dispose_fork` | `{"target":"<id>"}` | Releases the fork even if a previous observation failed |

## Typed component access

Use the component type in game logic. After adding a field such as `stamina: u32 = 2`, run `myce gen`. It updates the layout, default bytes and scratch sizes together. Code that reads or writes the component needs no buffer edits.

| Operation | Game component | Engine component |
| --- | --- | --- |
| Read one entity | `Reserve.get(world,id)` | `mycelium.api.Transform3d.ROWS.get(world,id)` |
| Queue an insert or replacement | `value.insert(world,mut q,id)` | `mycelium.api.Transform3d.ROWS.insert(world,mut q,id,pose)` |
| Queue removal | `Reserve.remove(world,mut q,id)` | `mycelium.api.Transform3d.ROWS.remove(world,mut q,id)` |
| Read matching entities | `Reserve.each(world,visit)` | `mycelium.api.Transform3d.ROWS.each(world,visit)` |
| Edit matching entities | `Reserve.each_mut(mut world,visit)` | `mycelium.api.Transform3d.ROWS.each_mut(mut world,visit)` |

`get` returns `.None` if the component is unregistered or the entity lacks it. Queries visit each match in host page order. Unregistered components have no matches and queue no changes. Use `each` with a nested `get` to filter on another component or to queue structural changes.

```blood
Reserve.each(world,{ id,reserve =>
    if reserve.charges == 0 && SampleActor.get(world,id).is_some() {
        Reserve.remove(world,mut q,id)
    }
})
```

Queued changes become visible at the phase barrier. To update existing rows immediately, use `each_mut`. The callback borrows the world exclusively. Read input and tuning before the visit. Keep entity lookups or structural edits that require the same world in a separate read pass.

```blood
Reserve.each_mut(mut world,{ _,mut reserve =>
    if reserve.charges < reserve.capacity.maximum { reserve.charges += 1 }
})
```

## Events, intents and global tuners

| Directive | Queue a value | Read from the world |
| --- | --- | --- |
| `@event` | `event.emit(mut q)` | `Charged.each(world,{ event => ... })` |
| `@intent` | `intent.send(player,mut q)` | `Spend.each(world,{ player,intent => ... })` |
| `@tune` | `rules.write(mut q)` | `ChargeRules.get(world) ?? ChargeRules {}` |

The next phase sees queued changes. Event and intent readers visit matching payloads, including empty markers. An intent carries the player ID separately. Validate the sender and request on authority. Reading does not consume a message; events and intents expire at the end of the tick, so emit or send them in an earlier phase than their readers.

In `mycelium.api`, use `CollisionEvent3d.each`, `CrushEvent3d.each` and `PlaySoundEvent.each` the same way. A `PlaySoundEvent` also supports `emit`. The [courtyard systems](../examples/showcase/pkg/game_logic/src/game.blood) show one-shot audio.

Use `Environment3d.TUNER`, `GraphicsSettings3d.TUNER` and `AudioSettings.TUNER` for global settings. Each offers `.get(world)` and `.write(mut q,value)`. For example, read the current mix, edit one field and queue the whole row. A per-entity `.ROWS` override still takes precedence.

```blood
if mycelium.api.AudioSettings.TUNER.get(world) is .Some(mix) {
    mix.music_volume = 0.5
    mycelium.api.AudioSettings.TUNER.write(mut q,mix)
}
```

## Dash and test the cooldown

Append this block inside the 3D starter’s `namespace game_logic` and run `myce gen`. On a fresh standalone seed, player 1 controls the single `SampleActor`. The probe supplies a `dash` action directly. PreSim sends the request, Gameplay checks the cooldown once per actor, and Physics applies the accepted dash to the chunked pose.

```blood
@repr(C)
@derive(Copy)
// @tune
pub struct DashRules {
    // @tune(min=1, max=60, step=1, unit="ticks")
    pub cooldown: u64 = 4,
}

@repr(C)
@derive(Copy)
// @component
pub struct DashClock { pub ready: u64 = 0 }

@repr(C)
@derive(Copy)
// @intent
pub struct Dash {}

@repr(C)
@derive(Copy)
// @event
pub struct Dashed { pub actor: mycelium.schema.EntityId }

// @system(phase=PreSim)
pub fn request_dash<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    _frame: mycelium.api.SystemFrame, mut world: W, mut q: Q) {
    if world.action_held(1,mycelium.schema.fnv1a_64("dash")) { Dash {}.send(1,mut q) }
}

// @system(phase=Gameplay)
pub fn accept_dash<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    frame: mycelium.api.SystemFrame, mut world: W, mut q: Q) {
    let requested = false
    Dash.each(world,{ player,_ => if player == 1 { requested = true } })
    if !requested { return }
    let rules = DashRules.get(world) ?? DashRules {}
    SampleActor.each(world,{ actor,_ =>
        let clock = DashClock.get(world,actor) ?? DashClock {}
        if frame.tick >= clock.ready {
            DashClock { ready: frame.tick + rules.cooldown }.insert(world,mut q,actor)
            Dashed { actor }.emit(mut q)
        }
    })
}

// @system(phase=Physics)
pub fn move_dash<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    frame: mycelium.api.SystemFrame, mut world: W, mut q: Q) {
    Dashed.each(world,{ event =>
        let pose = mycelium.api.WorldTransform3d.ROWS.get(world,event.actor) ?? mycelium.api.WorldTransform3d {}
        pose.local.position.x += 2.0
        pose.normalize(frame.chunk_size)
        mycelium.api.WorldTransform3d.ROWS.insert(world,mut q,event.actor,pose)
    })
}

// @probe(description="Holding dash for four ticks should move two metres at the default cooldown")
pub fn dash_once<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    step: u64, frame: mycelium.api.SystemFrame, mut world: W, mut q: Q) -> Option<mycelium.api.ProbeOutcome> {
    let action = mycelium.schema.fnv1a_64("dash")
    if step == 0 { q.set_bot_action(1,action,true,1.0) }
    if step < 4 { return .None }
    q.set_bot_action(1,action,false,0.0)
    let x = 0.0f32
    SampleActor.each(world,{ actor,_ =>
        if mycelium.api.WorldTransform3d.ROWS.get(world,actor) is .Some(pose) {
            x = pose.relative_to_chunk(mycelium.schema.ChunkCoord.ZERO,frame.chunk_size).x
        }
    })
    let metrics = std.json.object()
    metrics.push("x_metres",std.json.Value.from_f64(x.to_f64()))
    .Some(mycelium.api.ProbeOutcome { passed: x == 2.0, ticks_run: step + 1, metrics: metrics.finish() })
}
```

Run `dash_once` with `max_ticks: 5` on a fresh fork. Step 0 runs after the actor spawns, so the input affects ticks 2–5. The default passes with `x_metres: 2`. Set `dash_rules.cooldown` to 2 before running again on a fresh fork. Two dashes now move four metres and the original expectation fails.

## Shrink a gameplay failure

After adding the dash example to a local starter, put these fields in `pkg/game_logic/package.blood` and run `blood pkg lock`.

```blood
    test_caps: []
    test_deps: [Dep { name: "mycelium.sim" }, Dep { name: "verify", source: .Blood }]
```

Save this as `pkg/game_logic/src/dash_tests.blood` and run `blood test game_logic -k "dash limit"`. The property checks that the actor moves at most two metres in the first four ticks. Fork the world for a typed read through `visit` so the invariant leaves the trial untouched.

```blood
namespace game_logic

// Each trial starts a new simulation and bakes the plateau for navigation.
@timeout(ms: 120000)
test "dash limit" {
    let config = mycelium.sim.PropertyConfig { seed: 7, actions: ["dash"], max_ticks: 4, max_steps: 4 }
    let game = manifest()
    verify.property(seed: 89, trials: 100) { mut t =>
        let report = mycelium.sim.run_property_tape_with(mut t, config, game,
            { i, f, _ctx, mut v, mut q =>
                provide { mycelium.api.EmptySpatial } { run_system(i, f, mut v, mut q) }
            },
            { i,ctx,_,mut out => generate_chunk(i,ctx,mut out); true },
            { _, sim =>
                let copy = sim.world.fork()
                defer copy.release()
                let x = 0.0f32
                copy.visit({ mut v, _ =>
                    SampleActor.each(v, { id, _ =>
                        if mycelium.api.WorldTransform3d.ROWS.get(v, id) is .Some(pose) {
                            x = pose.relative_to_chunk(mycelium.schema.ChunkCoord.ZERO, config.chunk_size.to_f32()).x
                        }
                    })
                })
                if x > 2.0 { .Some("second dash too early") } else { .None }
            }) ?? return false
        if !report.passed && t.tracing {
            t.show("reason", report.reason)
            t.show("tape", report.to_tape_ron("dash-limit"))
        }
        report.passed
    }
}
```

`verify` varies the input schedule while `config.seed` fixes the world. Each step waits, then toggles one action or changes aim if `allow_aim` is set. Inputs persist through `max_ticks`. The first failed invariant or system rollback ends the trial. The same runner accepts the tape from a Blood fuzz test with parameters `(seed: u64, mut t: std.Tape)`.

To see a failure, change the default `DashRules.cooldown` to 2, run `myce gen` and repeat the test. The shrunk case holds dash from tick 1 and fails on tick 4. Save the RON record from the `tape` note in `tapes/dash-limit.tape.ron` and run `myce test dash-limit`. Replay checks the final BLAKE3 digest with the same game and chunk size. It does not run the invariant. After fixing the bug, rerun the property and update any changed checkpoint from the corrected replay.

## Registration and row layout

[Scanner](../pkg/codegen/src/gen_scan.blood) · [layout](../pkg/codegen/src/gen_layout.blood) · [emitter](../pkg/codegen/src/gen_emit.blood)

`myce gen` scans `pkg/game_logic/src/**/*.blood` except `*_tests.blood` and `generated_manifest.blood`. Use a standalone `// @tag` on the line immediately before `pub struct` or `pub fn`. Put Blood attributes above the comment. Use one directive per declaration. Omit parentheses when there are no options. Options are comma-separated, unique and on one line.

Every declaration accepts `slug="my_slug"`. Struct names default to snake case, function names to the exact identifier. Use unique names and slugs across kinds. Slugs start with a lowercase ASCII letter, then lowercase letters, digits or single internal underscores.

| Directive | Declaration and options |
| --- | --- |
| `@component` | Entity row. Bare flags `replicated`, `predicted`, `spatial`, `tuneable`. |
| `@schema_value` | Nested record with a codec. No standalone manifest slot. |
| `@tune` | Global tuner row with the tuneable flag. |
| `@event`, `@intent` | Event or player intent payload. No field tuning. |
| `@system` | Takes `(frame, mut world, mut q)`. `phase=Gameplay`, `domain=Authority` by default. `before=["other"]` and `after=["other"]` are system slug lists, default `[]`. Use bare enum names. |
| `@probe` | Optional `description="..."`. Called after each completed tick, starting at step 0 in the [dev shell](../pkg/myce/src/control.blood). Return `.None` to continue or `.Some(ProbeOutcome { ... })` to finish. Supply `passed: bool` and `ticks_run: u64`, optionally `message: str` and `metrics: std.json.Value`. |
| `@procgen` | Signed `priority` (i32, default 0). See [chunk generation](world-and-content.md). |

Inside a component, tuner or schema value, put `// @tune(min=0, max=1, step=0.1, unit="s")` immediately before a scalar field with a literal default. Require finite `min < max`. Optional `step` defaults to 0 and cannot be negative. `unit` defaults to `""`. For the Director drawer, register a tuner struct.

Keep field types on one line. Use these Pod types in `@repr(C)`, `@derive(Copy)` records.

- `bool`, `u8`, `u16`, `u32`, `u64`, `i8`, `i16`, `i32`, `i64`, `f32`, `f64`.
- `math.Vec2`, `math.Vec3`, `math.Vec4`, `math.Quat`, `math.Mat4`.
- `mycelium.schema.IVec2`, `mycelium.schema.IVec3`, `mycelium.schema.ChunkCoord`, `mycelium.schema.EntityId`, `mycelium.schema.SymbolId`, `mycelium.schema.AssetId`, `mycelium.schema.BlobId`, `mycelium.schema.SliceId`. The scanner also accepts unqualified leaf names and `math.IVec2` / `math.IVec3`. Generated integer vector reads construct the schema types.
- Acyclic `@schema_value` records and fixed arrays `[T; N]` with positive literal length. Use exactly N elements or `[value; N]`. Layout uses aligned offsets and tail padding. Stay within 65,536 bytes per row and the manifest depth limit of 20.

Unspecified leaf bytes start at zero. Nested defaults and array elements inherit their record defaults. `Capacity { maximum: 20 }` overrides the named field. Use literals, typed lane records, constants such as `math.Quat.IDENTITY` or simple constructors such as `math.Vec3.new(1.0,2.0,3.0)`. The scanner does not evaluate arbitrary expressions.

Generation owns `pkg/game_logic/src/generated_manifest.blood` ([typed helpers](#typed-component-access), type `ROW_SIZE`, `schema()`, `read_bytes`, `write_bytes`, `manifest()`, `presentation_system`, `run_system`, `step_probe`, `generate_chunk` and `tuner_sources()`). The latter maps `slug.field` to a source path and UTF-8 byte interval `[start,end)` for literal commit-back. The adapter lives in `pkg/game_logic_hot/{package.blood,hot_shim.c,src/hot.blood}`. Regenerate after edits, including moves that shift spans.

## Scheduling and host calls

[Role rules](../pkg/api/src/module.blood) · [frame and traits](../pkg/api/src/frame.blood)

`SystemPhase` runs `PreSim` → `Gameplay` → `Physics` → `PostSim`. `SystemDomain.Authority` runs on `Standalone` and `Server` outside prediction. `Predicted` runs in all roles including prediction. `Presentation` runs on `Standalone` and `Client` outside prediction. Keep authoritative results independent of presentation.

`SystemFrame` contains `tick: u64`, `fixed_dt: f32`, `chunk_size: f32`, `role: SimRole`, `phase: SystemPhase`, `system_index: u32`, `lane: u32` and `is_prediction_step: bool` (default false).

For dynamic inspection or custom host adapters, the lower-level API resolves IDs with `world.component_id("reserve")` and hashes actions, events, intents and tuners with `mycelium.schema.fnv1a_64`. Page callbacks borrow matching entity IDs and contiguous row bytes only during the visit. Use `write_pages` for in-place changes. Queued payloads are copied on submission. Structural changes flush at phase barriers in lane order, preserving call order within each lane.

The following are the trait signatures from `mycelium.api`.

```blood
pub trait WorldView {
    fn is_alive(w: Self, entity: mycelium.schema.EntityId) -> bool
    fn entity_flags(w: Self, entity: mycelium.schema.EntityId) -> Option<mycelium.schema.EntityFlags>
    fn component_id(w: Self, slug: str) -> Option<mycelium.schema.ComponentId>
    fn read_component(w: Self, entity: mycelium.schema.EntityId, id: mycelium.schema.ComponentId, mut row: [u8]) -> bool
    fn read_pages(w: Self, id: mycelium.schema.ComponentId, visit: ([mycelium.schema.EntityId], [u8]) -> ())
    fn write_pages(mut w: Self, id: mycelium.schema.ComponentId, visit: ([mycelium.schema.EntityId], mut [u8]) -> ())
    fn read_events(w: Self, slug_hash: u64, visit: [u8] -> ())
    fn read_intents(w: Self, slug_hash: u64, visit: (u32, [u8]) -> ())
    fn read_tuner(w: Self, slug_hash: u64, mut row: [u8]) -> bool
    fn resolve_symbol(w: Self, id: mycelium.schema.SymbolId) -> Option<view str> from { w }
    fn read_blob(w: Self, id: mycelium.schema.BlobId) -> Option<[u8]> from { w }
    fn players(w: Self) -> [u32] from { w }
    fn player_avatar(w: Self, player: u32) -> Option<mycelium.schema.EntityId>
    fn player_aim(w: Self, player: u32) -> PlayerAim
    fn action_held(w: Self, player: u32, action: u64) -> bool
    fn action_value(w: Self, player: u32, action: u64) -> f32
    fn presentation_input(w: Self) -> mycelium.schema.PresentationInput
    fn random_u64(mut w: Self) -> u64
}

/// The queue copies each borrowed payload into host-owned storage before return.
pub trait CommandQueue {
    fn spawn(mut q: Self, flags: mycelium.schema.EntityFlags) -> mycelium.schema.EntityId
    fn despawn(mut q: Self, entity: mycelium.schema.EntityId)
    fn insert(mut q: Self, entity: mycelium.schema.EntityId, id: mycelium.schema.ComponentId, row: [u8])
    fn remove(mut q: Self, entity: mycelium.schema.EntityId, id: mycelium.schema.ComponentId)
    fn emit_event(mut q: Self, slug_hash: u64, row: [u8])
    fn send_intent(mut q: Self, player: u32, slug_hash: u64, row: [u8])
    fn write_tuner(mut q: Self, slug_hash: u64, row: [u8])
    fn intern_symbol(mut q: Self, text: str) -> mycelium.schema.SymbolId
    fn alloc_blob(mut q: Self, bytes: [u8]) -> mycelium.schema.BlobId
    fn set_bot_action(mut q: Self, player: u32, action: u64, held: bool, value: f32)
    fn set_bot_aim(mut q: Self, player: u32, aim: PlayerAim)
    fn request_scene_load(mut q: Self)
}
```

## Query resident geometry

Add `needs { mycelium.api.Spatial }` to a system, probe or its helper. The generated shells bind the current simulation on native and WebGPU. Keep `caps: []`. Generation stages cannot query the resident world. This probe checks for a floor under the origin in a loaded scene.

```blood
// @probe
pub fn floor_at_spawn<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    _step: u64, _frame: mycelium.api.SystemFrame, mut _world: W, mut _q: Q)
    -> Option<mycelium.api.ProbeOutcome> needs { mycelium.api.Spatial } {
    let start = mycelium.api.WorldPos3d { local: math.Vec3.new(0.0, 2.0, 0.0) }
    let floor = mycelium.api.Spatial.ground_under(start, 4.0, mycelium.api.LAYER_WORLD_SOLID, .None)
    .Some(mycelium.api.ProbeOutcome { passed: floor.is_some(), ticks_run: 1 })
}
```

Use chunk and local coordinates throughout. Physics reads the last synchronized partition. A command queued in this system is invisible until the host applies and synchronizes it.

| Call on `mycelium.api.Spatial` | Result |
| --- | --- |
| `raycast3d(origin, dir, max_dist, mask, ignore)` | Nearest hit, including matching sensors, or `.None`. |
| `ground_under(origin, max_dist, mask, ignore)` | Downward solid hit or `.None`. Material ID is currently zero. |
| `line_of_sight(from, to, mask, ignore_a, ignore_b)` | True for a clear segment. Pass optional entity IDs to skip the endpoints. |
| `overlap_sphere(center, radius, mask, ignore, mut hits)` | Number of ordered `OverlapHit3d` entries written. |
| `nav_path(from, to, mut points)` | Number of `WorldPos3d` waypoints written. Zero for no route. Check the last point before treating a full buffer as a complete path. |

Reuse buffers. Overlaps and paths write at most `mycelium.api.MAX_SPATIAL_QUERY_RESULTS` (4,096) entries, bounded by the slice length. Only the returned prefix is valid. Empty slices and invalid inputs return no results. Host scratch grows when a request or resident mesh exceeds its previous capacity. In custom simulation callbacks the third argument is `SystemContext`. Bind `provide { mycelium.world.WorldSpatial(ctx.spatial) }` around `run_system(i, frame, mut v, mut q)`. For isolated tests without partitions, `mycelium.api.EmptySpatial` returns no hits, false visibility and zero counts.

## Built-in registry

Use the exact slugs in RON maps, MCP and lookups. [Registration](../pkg/api/src/api.blood) lists the built-in components, independent tuner slots and events. Use `describe_schemas` to see the active fields, offsets and defaults.

| `mycelium.api` component | Slug | Authoring convention |
| --- | --- | --- |
| `Transform2d` | `transform2d` | `position`, `scale`, `rotation`, `z_order`. |
| `Transform3d` | `transform3d` | Local `position`, quaternion `rotation` and `scale`. Use for parent-relative poses. |
| `WorldTransform3d` | `world_transform3d` | Chunked root pose. Set `chunk` and `local` (a `Transform3d`), then `normalize(frame.chunk_size)`. |
| `Mover3d` | `mover3d` | Capsule motion via `velocity`, `radius`, `half_height`, `step_height`, `snap_distance`, `collision_mask`. Read `grounded`, `floor_entity` and the supporting `floor_normal` (world up when airborne). On a jump, set upward velocity and leave support intact for physics to impart platform motion. Use `clear_floor()` when warping independently. |
| `Mover2d` | `mover2d` | 2D `velocity`, `half_extents`, `radius` and `bounce`. |
| `Collider2d` | `collider2d` | Use `Collider2d.ROWS` with `Transform2d`. Positive `radius` selects a circle, otherwise use `half_extents`. Set `layers` and `active` for collision filtering. |
| `Collider3d` | `collider3d` | Dynamic `shape_kind` 0 box, 1 ball, 2 capsule. Set `layers`, `offset`, `is_sensor` and `active`. Static entities can select compiled model triangles with `mesh_asset`. |
| `AuditPlacement3d` | `audit_placement3d` | Use `mode:Mounted` or `mode:Floating` to exempt intentionally suspended geometry from the floor check. The default is `Grounded`. A mesh without a solid collider may set `use_local_min_y:true,local_min_y:-0.4` for its scaled base. `skip_penetration:true` exempts deliberate intersections independently. |
| `NavAgent3d` | `nav_agent3d` | Set `goal_chunk`, `goal_local`, `has_goal`, `max_speed` and `arrival_radius`. Inspect `reached_goal` and `path_blocked`. |
| `NavLink3d` | `nav_link3d` | `start_chunk` / `start_local` to `end_chunk` / `end_local`, `bidirectional` and `cost_multiplier`. |
| `Camera3d` | `camera3d` | Pose plus `active`, `priority`, `fov_y_degrees`, `near`, `far` or `orthographic` and `ortho_height`. Mark discontinuities with `camera_cut`. |
| `Mesh3d` | `mesh3d` | `asset` and `shader` are `AssetId` values. Update `shader_data` (Vec4) for per-instance shader values. `primitive_kind` is a u32 defaulting to 0. The [renderer](../pkg/render/src/instances.blood) selects registered or loaded geometry by `asset` and has no numeric primitive dispatch. |
| `PreloadAsset3d` | `preload_asset3d` | Keep one [asset declaration](#scene-loading) per entity. Set `kind`, `asset` and optionally a model `shader`. |
| `WaterField3d` | `water_field3d` | Center the square field on the entity. Set positive `extent`, `depth`, `displacement_bound` and a grid `resolution` of at least 2. Set `active: false` to release the field. Toggle `foam` independently. Increment `reset_revision` to reset waves. |
| `WaterObstacle3d` | `water_obstacle3d` | World-axis `half_extents` around the entity. Only active boxes intersecting the basin block cells. |
| `PlanarReflector3d` | `planar_reflector3d` | Local `normal` defaults to +Y. Use a negative `clip_margin` (the default) for automatic clipping. Set `target_asset`, `target_shader` or both. Empty targets select reflective shaders. The lowest matching reflector entity ID wins. |
| `WaterCaustics3d` | `water_caustics3d` | Set `target_material` to the floor kit or receiver mesh, match field extent, set the depth interval, IOR and attenuation, and select a directional light with `light_slot` (default 0). |
| `WaterMedium3d` | `water_medium3d` | Identify a transmitting surface by `surface_asset`, `surface_shader` or both. Ties use the lowest asset and shader IDs. With `use_ocean` and no asset selector, the ocean patch can supply the surface. The volume extends down by `depth`. Set `half_extents_xz`, `extinction`, `in_scattering`, `use_water_field` and `use_ocean`. Set `active: false` to disable the medium. |
| `Ocean3d` | `ocean3d` | Set `shader` for the centered patch. A patch needing `water_field` waits until its field is active. Drive `seconds` in simulation time. Set height, wind, extent and foam for the waves. Set `base_color`, `roughness`, `ior` and `transmission` for the surface. Disable via `active` or `GraphicsSettings3d.ocean = .Off`. |
| `Decal3d` | `decal3d` | Set `base_color_map`, optional `normal_map` and `metallic_roughness_map`, projection size, tint, mix and fades. |
| `Glow3d` | `glow3d` | Use `GlowShape3d.Billboard.tag()`, `.TaperedPlume` or `.Line`. The first two use width and height in `extent_or_tail.xy`. Lines use a local tail vector. |
| `ParticlePool3d` | `particle_pool3d` | Set `pool_tag`, `capacity` and world-axis `half_extents`. Increment `reset_revision` to clear the pool. |
| `ParticleBurst3d` | `particle_burst3d` | Set `pool_tag`, positive `count`, `velocity` and nonnegative `spread`. Change `serial` for each burst. |
| `FogField3d` | `fog_field3d` | Local box with full `size`, `density`, `albedo`, linear `emission`, `edge_fade`, `pattern`, `seed` and `phase`. |
| `AnimationState3d` | `animation_state3d` | Four `AnimationLayer3d` slots per rigged mesh. Use `play_clip_name(mut commands,"idle",true)` or `play_clip(symbol,true)`, then `state.step(dt)` each tick. See [layered animation](#layered-animation). |
| `BonePose3d` | `bone_pose3d` | Bit i in `mask` selects local GLB node i in `rotations` (0–31). Independently, set `translation_node` to any source node index and `translation` to its absolute position in parent space. The default −1 disables translation. `weight` blends both overrides after the clips. |
| `BoneAttachment3d` | `bone_attachment3d` | Place on a child mesh. Set `parent_entity` with `mycelium.schema.PodEntityId.some(parent)`, plus an interned `bone_name` or zero-based `bone_index`. |
| `DirectionalLight3d` | `directional_light3d` | Orient via pose. The two lowest visible entity IDs with positive `illuminance` fill slots 0 and 1 for lighting and water caustics. Set `color`, `fog_energy`, `shadow_distance` and `shadow_cascades`. Set distance or cascades to zero to disable shadows. |
| `PointSpotLight3d` | `light3d` | `shape` 0 point, 1 spot, 2 rectangle. Use `intensity`, `range`, `inner_angle_deg` / `outer_angle_deg` or `rect_size`. |
| `LiveSpecularProbe3d` | `live_specular_probe3d` | Local reflection capture. Set `capture_offset`, `influence_min`, `influence_max`, `blend` and optional `proxy_min` / `proxy_max`. |
| `SkyLayer3d` | `sky_layer3d` | One procedural sky overlay. Set `shader`, `enabled` and `params` (six Vec4s). |
| `RayEmission3d` | `ray_emission3d` | Drive emission for GI and reflection hits by `target_asset` or `target_shader`. Set a pattern or a custom `shader`. |
| `HdrEffect3d` | `hdr_effect3d` | One primary-view effect. Set `shader` and `enabled`. Blocks of at least 16 bytes receive `params` (Vec4) at offset zero. |
| `AudioEmitter3d` | `audio_emitter3d` | Persistent spatial `clip` with `bus`, `volume`, `range`, `looping` and `playing`. |
| `AudioSettings` | `audio_settings` | Local mixer override. Global tuner uses `audio_settings_tuner`. |
| `GameplayPause` | `gameplay_pause` | `active` flag. |
| `HudAnchor2d` | `hud_anchor2d` | Optional screen-space position for sprites and text. See [HUD layout](#hud-layout). |
| `Sprite2d` | `sprite2d` | `texture` asset, `size`, `color` and `screen_space` (default false). |
| `Text2d` | `text2d` | Pair with `Transform2d`. Set interned `text`, `font_size`, `color` and `align` (0 left, 1 center, 2 right). Text wraps at the viewport edge and honors newlines. `screen_space` defaults to true. Leave `font` unset (`AssetId.NONE`) to use `RenderBridge.set_default_font` if configured (skipping text when that asset is missing), or embedded IBM Plex Sans Regular otherwise. An explicit TrueType `font` overrides both. |
| `Environment3d` | `environment3d` | Environment override. Global tuner uses `environment3d_tuner`. |
| `GraphicsSettings3d` | `graphics_settings3d` | Graphics override. Global tuner uses `graphics_settings3d_tuner`. |

| Event type | Slug | Payload |
| --- | --- | --- |
| `CollisionEvent3d` | `collision3d` | `entity_a`, `entity_b`, `normal`, `is_sensor` |
| `CrushEvent3d` | `crush3d` | `victim`, `crusher`, `support_entity`, `press_translation`, `from_carrier` |
| `PlaySoundEvent` | `play_sound` | One-shot `clip`, `bus`, `chunk`, `local_position`, `volume`, `range`, `spatial` and `replicated` |

Field definitions live in [spatial components](../pkg/api/src/builtins.blood), [rendering](../pkg/api/src/builtins_render.blood), [media and events](../pkg/api/src/builtins_media.blood), [particle pools and fog fields](../pkg/api/src/particle_pool.blood), [environment](../pkg/api/src/environment.blood) and [graphics](../pkg/api/src/graphics.blood).

## HUD layout

Keep `Transform2d` for rotation, scale and draw order. For a screen-space row, `HudAnchor2d` replaces its position with a normalized viewport anchor plus a pixel offset. Positive Y points down. Choose a `math.Vec2` preset on `HudAnchor2d` for either the anchor or sprite pivot.

| Left | Middle | Right |
| --- | --- | --- |
| `TOP_LEFT` | `TOP_CENTER` | `TOP_RIGHT` |
| `CENTER_LEFT` | `CENTER` | `CENTER_RIGHT` |
| `BOTTOM_LEFT` | `BOTTOM_CENTER` | `BOTTOM_RIGHT` |

For a sprite inset 12 pixels from the lower right, use `"hud_anchor2d": (anchor: (1,1), offset: (-12,-12), pivot: (1,1))`. The default anchor is top left and the default sprite pivot is the center. Text uses its own `align` at the anchor and ignores the pivot. World-space rows and rows without an anchor keep their transform position.

## Scene loading

The standalone native and WebGPU shells run tick 1 before preparing the scene when the game has systems. Create the initial camera, preloads and any first sound there. The first live frame plays the queued sound once. A failed setup tick rolls back and retries with the pending input.

Set the destination camera, scene rows and [preloads](../pkg/api/src/preload.blood) in the same tick as `q.request_scene_load()`. The committed tick ends standalone catch-up. The client shows the requesting tick's 2D HUD before admitting chunks. It uses a progress bar if there is no loading HUD. Ticks resume after uploads, audio preloads and pipeline preparation finish. Network prediction and simulation-only runs continue on their own clocks.

If a supervised game holds at the loading screen, check `build_status.asset_diagnostics` and `build_status.runtime_diagnostics` for the blocking file or asset ID. Repair it in place. The game processes content changes while paused. Runtime diagnostics keep recent history, so check `list_processes` for a moving tick after the repair.

Keep declarations alive while the asset can spawn. Even disabled or hidden owners preload. Remove the row to release the declaration. Use [project-relative asset paths](world-and-content.md#ingest-media-and-shaders) and the exact shader variant you will spawn.

| RON `kind` | `PreloadAsset3d` constructor | What loads |
| --- | --- | --- |
| 0 | `model(asset)` or `model_with_shader(asset, shader)` | One model variant. Declare any water or ocean resources its shader needs. |
| 1, 2, 3 | `decal_color(asset)`, `decal_data(asset)`, `decal_color_and_data(asset)` | Color, linear data or both atlas channels. |
| 4 | `audio(clip)` | Imported clip. Clients attempt up to 24 new audio preloads per native frame or 8 on web. |
| 5 | `material(key)` | A kit and its maps. An invalid explicit preload blocks completion even if a live mesh could use a fallback. |
| 6 | `blended_model(asset)` or `blended_model_with_shader(asset, shader)` | Both opaque and fading draws. |
| 7 | `sprite2d(asset)` | HUD or world sprite. The gate always warms the white texture. |
| 8 | `font(asset)` | Printable ASCII at 14, 16, 18, 22, 24, 28, 36 and 48 px. Use `AssetId.NONE` for the embedded face. |
| 9 | `light_cookie(asset)` | Spot cookie in the color decal atlas. |
| 10 | `particle_texture(asset)` | Particle sprite and both additive and blended draw variants. |
| 11 | `ray_emission_pattern()` | Shared built-in ray emission program. Declare the target model too. |

Hidden scene meshes participate in pipeline planning. After loading, inspect `RenderStatus.mid_game_uploads` for frames with nonzero asset uploads, `mid_game_decodes` for audio, image, GLB and font decode attempts, and `mid_game_pso_compiles` for newly compiled 3D pipelines. The next loading gate resets all three.

## Presentation controls

For each of `environment3d`, `graphics_settings3d`, `sky_layer3d` and `hdr_effect3d`, the enabled, visible entity with the lowest raw ID supplies the whole row. A winning layer or effect with `enabled:false` switches it off and still permits shader warm-up during loading. Audio settings require only an enabled entity. Without an eligible component, the three settings with tuners use a live tuner override, then the host graphics configuration or the API defaults.

Use `GraphicsSettings3d.low()`, `.medium()`, `.high()` or `.ultra()` to initialize a full quality profile in Blood. RON `preset` accepts `Low`, `Medium` or `High`. Omitted fields retain inherited or high defaults. The ultra constructor combines High with individual overrides. See [graphics settings](../pkg/api/src/graphics.blood) and [quality values](../pkg/api/src/quality.blood) for resolution, upscaling, AA, filtering, lighting, reflections, water and post-processing options. Actual ray tracing and upscaling support depends on SGL and the device.

This prefab `components` map preloads a wind clip and selects a binaural mix.

```ron
{
    "preload_asset3d": (kind: 4, asset: "assets/wind.ogg"),
    "audio_settings": (ambience_volume: 0.6, spatialization: Binaural),
    "environment3d": (atmosphere: true, auto_exposure: true),
    "graphics_settings3d": (tone_mapping: Agx, water_caustics: High, fog_fields: true),
}
```

Use `Environment3d` for exposure, grading, sky, hemisphere light, fog and mist. `dynamic_gi:false` disables voxel GI regardless of graphics quality. With `sky_requires_gi:true`, unavailable GI zeros the diffuse and reflection environment intensities while preserving the backdrop.

### Audio

Route emitters and one-shots to `Sfx` (default), `Ambience`, `Music` or `Ui`. The [mixer](../pkg/api/src/audio_settings.blood) uses linear `master_volume` and per-bus gains. Muting advances voices silently. Pausing holds their positions. Use `muted` / `paused` globally or fields such as `music_muted` and `music_paused`. Host mute and pause still apply, and host gain multiplies master gain. Choose `Stereo` or `Binaural`, set `reverb_wet` and `reverb_damping` from 0 to 1, and give `reverb_decay` and `reverb_predelay` in seconds. Offline clips follow the same mix.

## Layered animation

Add `animation_state3d` to the entity with the rigged `mesh3d`. Author all four layer records. Set `weight` on every layer you want to see. An unused slot defaults to zero weight. With `playing: false` a weighted layer holds its pose.

```ron
"animation_state3d": (
    layers: [
        (clip: "idle", playing: true, weight: 1),
        (playing: false),
        (clip: "look", mask_root: "Spine", time: 0.3, weight: 0.5),
        (clip_index: 7, additive: true, playing: true, weight: 0.2),
    ],
    playback_rate: 1,
    spring_bones_enabled: true,
),
```

Use `AnimationState3d.play_clip_name(mut commands,"idle",true)` to start from gameplay. When a transition begins, call `state.crossfade_to(1,mycelium.api.AnimationLayer3d.from_clip_name("walk"),0.25)` once. Choose a free slot so the outgoing clip stays available during the fade. Call `state.step(frame.fixed_dt)` each simulation tick and write the row back. This keeps playback reproducible for forks and recordings. Speed and `playback_rate` scale clip time. Fades use unscaled seconds. Set `paused` to hold both.

An interned clip name takes priority over `clip_hash` and then `clip_index`. Base layers share their combined weight, leaving unused weight at the rest pose. A full-body crossfade leaves masked and additive layers running. A named `mask_root` includes its descendants. The `bone_mask` bits select rig node indices within that subtree, with bit 63 covering indices 63 and higher. Masked layers override the base in slot order, then additive layers apply changes from their first frame. The mesh and attached children use the same pose after spring motion and bone overrides.

## Attachments, particles, fog and reflections

- **Attachments.** The renderer composes the parent mesh pose, sampled rig node and attachment `local_position`, `local_rotation`, `local_scale`. This leaves simulation transforms unchanged. A nonempty name takes precedence over the index. An unresolved node falls back to the parent origin. Missing parents and attachment cycles suppress the child mesh.
- **Particles.** Enabled pools and bursts can be hidden. Use a unique `pool_tag` per active pool. The lowest eligible owner ID wins a duplicate tag. Place bursts inside that pool and keep each count within capacity. The pool supplies lifetime, gravity, drag, seed, color, size, fades, jitter, optional sprite `image` and `blend` (0 additive, 1 blended). Moving or reconfiguring the pool resets its particles. With no tag-zero pool declared, tag-zero bursts use their own size, color, gravity and lifetime. Unmatched nonzero tags emit nothing.
- **Fog.** Enable atmosphere in the environment and allow atmosphere and fog fields in graphics. The lowest five valid visible field IDs win. Rotation and absolute scale apply. Set `pattern` to 0 plume, 1 fireball, 2 drifting mist, 3 threshold haze or 4 rising steam. Advance `phase` in seconds. Mist and steam scroll continuously through a fixed density texture. Other patterns update at 30 Hz.
- **Live probes.** Up to 16 share one face size. Host probes reserve slots first, then the lowest active visible entity IDs win. The first ECS probe in an empty array rounds `face_size` up to a power of two within 64–1024. Boxes follow translation and rotation, ignoring scale. Disable the box proxy with `use_box_proxy:false`. Set `refresh_pace` to 0 for one face per call, 1 for faces then filtering, or 2 for a whole capture. `warmup_refreshes` defaults to 2. Increment `refresh_revision` after room edits or set `refresh_interval_frames` for periodic captures (0 disables them).

## Water, shaders and procedural models

Use one active field, ocean, caustics receiver and optical volume per presentation. For each wave event write up to eight `impulses` as `(x, z, radius, height)` in metres from the field’s minimum X/Z corner, set `impulse_count` and increment `impulse_serial`. Pausing preserves the pending event. Ocean wind speed must be 1–100 and extent 16–4096 metres.

Author one Slang callback per `shaders/*.slang` file. Start line 1 with a `// mycelium:` RON record. The importer checks the selected SGL contract, reflects parameter offsets and builds both targets together. When migrating a `.wgsl` file, port its callback and parameter types, change the asset path in RON or Blood, and remove the old source. Run `myce check` before publishing.

For `HdrEffect3d`, save this as `shaders/tint.slang` and use `params` for the tint.

```slang
// mycelium: (kind: "hdr")
struct EffectParams { float4 tint; };
float3 hdr_effect(float3 color, EffectContext ctx, EffectParams p) {
    return color * p.tint.rgb;
}
```

For `Mesh3d` and `Ocean3d`, declare `ShaderParams` and use `material_vertex` and `material_surface`. Resource order determines shader input order. Use `resources: ["ocean"]` for a shader that samples the ocean spectrum. Set `displacement_bound` to a nonnegative distance, `transmission` from 0 to 1 and `ior` to at least 1. This water example reads a field in the vertex stage and the shore texture in the surface stage.

```slang
// mycelium: (kind: "material", displacement_bound: 0.45, reflective_blend: true, transmission: 0.92, ior: 1.333, resources: ["water_field", "water_shore"])
struct ShaderParams { float4 tint; };
MaterialVertex material_vertex(MaterialVertex v, VertexContext ctx, ShaderParams p) {
    v.position.y += shader_vertex_0(ctx, 0u).x;
    return v;
}
MaterialSurface material_surface(MaterialSurface s, SurfaceContext ctx, ShaderParams p) {
    s.base_color *= shader_input_1(uint2(0, 0));
    return s;
}
```

With `procedural_sky:true`, a [sky layer](../pkg/api/src/sky_emission.blood) uses `kind: "sky"` and `float3 sky_layer(float3 base, SkyLayerContext ctx, SkyLayerParams p)`. Declare `SkyLayerParams` to read up to 96 bytes of `params`.

For ray emission select a model asset, a surface shader or both to narrow the match. To target a material kit use its path as `target_asset` alone. The lowest active visible entity ID with a usable program wins per material.

- Built-in patterns use `color_a`, `color_b`, `intensity` and `phase` in seconds at 30 Hz. Set `pattern` to 0 solid pulse, 1 scanline projection, 2 portal slit or 3 alert board.
- A custom `shader` uses `kind: "emission"` and `float3 ray_emission(float2 uv, RayEmissionContext ctx, RayEmissionParams p)`. Declare `RayEmissionParams` to read up to 64 bytes of `shader_params` (four Vec4s). `shader_width` and `shader_height` clamp to 1–512. Sky and emission shaders take no resource inputs.

Check MCP `build_status.asset_diagnostics` for import failures, including Slang source locations. Native dev sessions report rejected shader revisions in `build_status.runtime_diagnostics` with the asset path and any supplied source location. Custom hosts can inspect `bridge.shader_diagnostics()` after preparation for the asset ID and SGL error on a failed activation.

In a custom host use `bridge.register_model(key, parts)?` for multiple `ChunkVisualMesh` parts in one local coordinate space, or `register_mesh(key, mesh)?` for one. Use `unregister_mesh(key)?` before reusing the key. Each part or streamed chunk can point `material_key` at a bundled [material kit](world-and-content.md#material-kits) via `AssetId.from_path`. UV scales multiply and both mesh and kit must permit GI emission. A broken kit uses mesh factors and a checker pattern. Bad texture slots fall back independently. Check `RenderStatus.material_fallbacks` for newly rejected revisions.
