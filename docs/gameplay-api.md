# Gameplay API

- [Frame budgets and profiling](performance.md)
- [Components, events and tuners](components.md)
- [Registration and scheduling](scheduling.md)
- [Built-in components](builtins.md)
- [HUD, loading, animation and audio](presentation.md)
- [Water, shaders and models](shaders.md)

## Simulation tests and host integration

In a local engine snapshot, add `test_deps: [Dep { name: "mycelium.sim" }]` with `test_caps: []` to run `mycelium.sim.Simulation` from gameplay tests. Keep `mycelium.net` and `sgl.net` in host packages. The client and server types are `mycelium.net.NetClient` and `mycelium.net.NetServer`.

For a custom network host, call `NetClient.sample_remote_poses(alpha, mut presentation.remote_roots, mut presentation.remote_bones)` before extraction. Use the fraction of a network tick elapsed since the last poll. Remote rigs play two ticks behind the server and hold during packet gaps. The predicted avatar stays on its own clock.

For a custom client, call `Session.apply_events` and `advance_frame`, synchronize the assets for the new tick, then call `present_frame`. Pass the active module’s generator and an empty mesh slice for automatic camera streaming. Passing meshes directly makes the caller responsible for residency. Settle only a rendered frame. Use the split calls when changing levels or generations, or when the game generates chunks.

In a predicted system, iterate `world.players()` and look up each `world.player_avatar(player)`. The host supplies the local entity for the current world. Player IDs, server entity IDs and client entity IDs are distinct. An unbound or despawned avatar returns `.None`. Read that player’s actions and aim through the same view on authority, prediction and replay.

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
