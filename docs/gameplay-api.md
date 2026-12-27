# Gameplay in Blood 0.0.25

## Simulation tests and host integration

In a local engine snapshot, add `test_deps: [Dep { name: "mycelium.sim" }]` with `test_caps: []` to run `mycelium.sim.Simulation` from gameplay tests. Keep `mycelium.net` and `sgl.net` in host packages. The client and server types are `mycelium.net.NetClient` and `mycelium.net.NetServer`.

A custom client can call `Session.apply_events`, then `advance_frame`, synchronize scene assets and chunks from the resulting world, and call `present_frame`. Settle only a rendered frame. Use this sequence in place of `encode_frame` when a level or epoch can change during a tick.

## Add a system, probe and terrain stage

Append this block to the generated `pkg/game_logic/src/game.blood`, inside its existing `namespace game_logic`. Keep the starter functions, including `move_player` and `visit_actors` used by the shells. The system creates one charge reserve on tick 1. Run `reserve_exists` on a fresh standalone seed to check the spawn after the phase barrier.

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
    frame: mycelium.api.SystemFrame, _ids: [mycelium.schema.ComponentId],
    mut world: W, mut q: Q) {
    if frame.tick != 1 { return }
    let id = world.component_id("reserve") ?? return
    let rules = [0u8;4]
    let amount = if world.read_tuner(mycelium.schema.fnv1a_64("charge_rules"),mut rules) {
        ChargeRules.read_bytes(rules).initial
    } else { ChargeRules {}.initial }
    let actor = q.spawn(mycelium.schema.EntityFlags.DEFAULT_ACTOR)
    let row = [0u8;8]
    Reserve { charges: amount }.write_bytes(mut row)
    q.insert(actor,id,row)
    let event = [0u8;4]
    Charged { amount }.write_bytes(mut event)
    q.emit_event(mycelium.schema.fnv1a_64("charged"),event)
}

// @probe(description="Check the first tick created one reserve")
pub fn reserve_exists<W: mycelium.api.WorldView, Q: mycelium.api.CommandQueue>(
    step: u64, _frame: mycelium.api.SystemFrame, mut world: W, mut _q: Q)
    -> Option<mycelium.api.ProbeOutcome> {
    let count = 0u64
    if world.component_id("reserve") is .Some(id) {
        world.read_pages(id,{ entities,_ => count += entities.len })
    }
    .Some(mycelium.api.ProbeOutcome { passed: count == 1, ticks_run: step + 1 })
}

// @procgen(priority=10)
pub fn plateau(ctx: mycelium.api.ChunkGenCtx, mut out: mycelium.api.ChunkGenOutput) {
    if ctx.chunk.y != 0 { return }
    out.height_grid_resolution = 2
    for _ in 0..4 {
        out.height_samples.push(mycelium.api.TerrainSample { height: 1.0, material_id: 0 })
    }
}
```

Run `myce gen`, `blood check` and `blood lint game_logic` from the game root. `Spend` declares an intent only. To handle it, use `read_intents` in an authority system and validate sender and amount before mutating a row.

To exercise the example in `myce dev --headless`, use these [Director calls](mcp-and-director.md) on the same process. Replace `<id>` with the `fork_id` from the first call.

| Tool | Arguments | Expected observation |
| --- | --- | --- |
| `fork_world` | `{"from":"fresh_seed:7"}` | New fork at tick 0 |
| `run_probe` | `{"target":"<id>","probe":"reserve_exists","max_ticks":5}` | Passes in one tick on a detached copy |
| `step_sim` | `{"target":"<id>","ticks":1}` | Fork reaches tick 1 with the same digest |
| `query_entities` | `{"target":"<id>","components":["reserve"]}` | One reserve |
| `dispose_fork` | `{"target":"<id>"}` | Releases the fork even if a previous observation failed |

## Registration and row layout

[Scanner](../pkg/dev/src/gen_scan.blood) · [layout](../pkg/dev/src/gen_layout.blood) · [emitter](../pkg/dev/src/gen_emit.blood)

`myce gen` scans `pkg/game_logic/src/**/*.blood` except `*_tests.blood` and `generated_manifest.blood`. Use a standalone `// @tag` on the line immediately before `pub struct` or `pub fn`. Put Blood attributes above the comment. Use one directive per declaration. Omit parentheses when there are no options. Options are comma-separated, unique and on one line.

Every declaration accepts `slug="my_slug"`. Struct names default to snake case, function names to the exact identifier. Use unique names and slugs across kinds. Slugs start with a lowercase ASCII letter, then lowercase letters, digits or single internal underscores.

| Directive | Declaration and options |
| --- | --- |
| `@component` | Entity row. Bare flags `replicated`, `predicted`, `spatial`, `tuneable`. |
| `@schema_value` | Nested record with a codec. No standalone manifest slot. |
| `@tune` | Global tuner row with the tuneable flag. |
| `@event`, `@intent` | Event or player intent payload. No field tuning. |
| `@system` | `phase=Gameplay`, `domain=Authority` by default. `before=["other"]` and `after=["other"]` are system slug lists, default `[]`. Use bare enum names. |
| `@probe` | Optional `description="..."`. Called after each completed tick, starting at step 0 in the [dev shell](../pkg/myce/src/control.blood). Return `.None` to continue or `.Some(ProbeOutcome { ... })` to finish. Supply `passed: bool` and `ticks_run: u64`, optionally `message: str` and `metrics: std.json.Value`. |
| `@procgen` | Signed `priority` (i32, default 0). See [chunk generation](world-and-content.md). |

Inside a component, tuner or schema value, put `// @tune(min=0, max=1, step=0.1, unit="s")` immediately before a scalar field with a literal default. Require finite `min < max`. Optional `step` defaults to 0 and cannot be negative. `unit` defaults to `""`. For the Director drawer, register a tuner struct.

Keep field types on one line. Use these Pod types in `@repr(C)`, `@derive(Copy)` records.

- `bool`, `u8`, `u16`, `u32`, `u64`, `i8`, `i16`, `i32`, `i64`, `f32`, `f64`.
- `math.Vec2`, `math.Vec3`, `math.Vec4`, `math.Quat`, `math.Mat4`.
- `mycelium.schema.IVec2`, `mycelium.schema.IVec3`, `mycelium.schema.ChunkCoord`, `mycelium.schema.EntityId`, `mycelium.schema.SymbolId`, `mycelium.schema.AssetId`, `mycelium.schema.BlobId`, `mycelium.schema.SliceId`. The scanner also accepts unqualified leaf names and `math.IVec2` / `math.IVec3`. Generated integer vector reads construct the schema types.
- Acyclic `@schema_value` records and fixed arrays `[T; N]` with positive literal length. Use exactly N elements or `[value; N]`. Layout uses aligned offsets and tail padding. Stay within 65,536 bytes per row and the manifest depth limit of 20.

Unspecified leaf bytes start at zero. Nested defaults and array elements inherit their record defaults. `Capacity { maximum: 20 }` overrides the named field. Use literals, typed lane records, constants such as `math.Quat.IDENTITY` or simple constructors such as `math.Vec3.new(1.0,2.0,3.0)`. The scanner does not evaluate arbitrary expressions.

Generation owns `pkg/game_logic/src/generated_manifest.blood` (type `ROW_SIZE`, `schema()`, `read_bytes`, `write_bytes`, `manifest()`, `presentation_system`, `run_system`, `step_probe`, `generate_chunk` and `tuner_sources()`). The latter maps `slug.field` to a source path and UTF-8 byte interval `[start,end)` for literal commit-back. The adapter lives in `pkg/game_logic_hot/{package.blood,hot_shim.c,src/hot.blood}`. Regenerate after edits, including moves that shift spans.

## Scheduling and host calls

[Role rules](../pkg/api/src/module.blood) · [frame and traits](../pkg/api/src/frame.blood)

`SystemPhase` runs `PreSim` → `Gameplay` → `Physics` → `PostSim`. `SystemDomain.Authority` runs on `Standalone` and `Server` outside prediction. `Predicted` runs in all roles including prediction. `Presentation` runs on `Standalone` and `Client` outside prediction. Keep authoritative results independent of presentation.

`SystemFrame` contains `tick: u64`, `fixed_dt: f32`, `chunk_size: f32`, `role: SimRole`, `phase: SystemPhase`, `system_index: u32`, `lane: u32` and `is_prediction_step: bool` (default false).

Use `world.component_id("reserve")` for a component. Hash action, event, intent and tuner slugs with `mycelium.schema.fnv1a_64`. Page callbacks borrow matching entity IDs and contiguous row bytes only during the visit. Use `write_pages` for in-place changes. Queued payloads are copied on submission. Structural changes flush at phase barriers in lane order, preserving call order within each lane.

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
}
```

## Built-in registry

Use the exact slugs in RON maps, MCP and lookups. [Registration](../pkg/api/src/api.blood) lists the built-in components, independent tuner slots and events. Use `describe_schemas` to see the active fields, offsets and defaults.

| `mycelium.api` component | Slug | Authoring convention |
| --- | --- | --- |
| `Transform2d` | `transform2d` | `position`, `scale`, `rotation`, `z_order`. |
| `Transform3d` | `transform3d` | Local `position`, quaternion `rotation` and `scale`. Use for parent-relative poses. |
| `WorldTransform3d` | `world_transform3d` | Chunked root pose. Set `chunk` and `local` (a `Transform3d`), then `normalize(frame.chunk_size)`. |
| `Mover3d` | `mover3d` | Capsule motion via `velocity`, `radius`, `half_height`, `step_height`, `snap_distance`, `collision_mask`. Read `grounded` and `floor_entity`. |
| `Mover2d` | `mover2d` | 2D `velocity`, `half_extents`, `radius` and `bounce`. |
| `Collider3d` | `collider3d` | Dynamic `shape_kind` 0 box, 1 ball, 2 capsule. Set `layers`, `offset`, `is_sensor` and `active`. |
| `AuditPlacement3d` | `audit_placement3d` | Use `mode:Mounted` or `mode:Floating` to exempt intentionally suspended geometry from the floor check. The default is `Grounded`. A mesh without a solid collider may set `use_local_min_y:true,local_min_y:-0.4` for its scaled base. `skip_penetration:true` exempts deliberate intersections independently. |
| `NavAgent3d` | `nav_agent3d` | Set `goal_chunk`, `goal_local`, `has_goal`, `max_speed` and `arrival_radius`. Inspect `reached_goal` and `path_blocked`. |
| `NavLink3d` | `nav_link3d` | `start_chunk` / `start_local` to `end_chunk` / `end_local`, `bidirectional` and `cost_multiplier`. |
| `Camera3d` | `camera3d` | Pose plus `active`, `priority`, `fov_y_degrees`, `near`, `far` or `orthographic` and `ortho_height`. Mark discontinuities with `camera_cut`. |
| `Mesh3d` | `mesh3d` | `asset` and `shader` are `AssetId` values. Update `shader_data` (Vec4) for per-instance shader values. `primitive_kind` is a u32 defaulting to 0. The [renderer](../pkg/render/src/instances.blood) selects registered or loaded geometry by `asset` and has no numeric primitive dispatch. |
| `WaterField3d` | `water_field3d` | Center the square field on the entity. Set positive `extent`, `depth`, `displacement_bound` and a grid `resolution` of at least 2. Toggle `foam` independently. Increment `reset_revision` to reset waves. |
| `WaterObstacle3d` | `water_obstacle3d` | World-axis `half_extents` around the entity. Only active boxes intersecting the basin block cells. |
| `PlanarReflector3d` | `planar_reflector3d` | Local `normal` defaults to +Y. Set `clip_margin`, `target_asset` and/or `target_shader`. Empty targets select reflective shaders. |
| `WaterCaustics3d` | `water_caustics3d` | Set `target_material` to the floor kit or receiver mesh, match field extent, and set the depth interval, IOR and attenuation. |
| `WaterMedium3d` | `water_medium3d` | Identify the surface by `surface_asset` and `surface_shader`. The volume extends down by `depth`. Set `half_extents_xz`, `extinction`, `in_scattering`, `use_water_field` and `use_ocean`. |
| `Ocean3d` | `ocean3d` | Set `shader` for the centered patch. Drive `seconds` in simulation time. Height, wind, extent, foam, IOR and transmission describe the sea. Disable via `active` or `GraphicsSettings3d.ocean = .Off`. |
| `Decal3d` | `decal3d` | Set `base_color_map`, optional `normal_map` and `metallic_roughness_map`, projection size, tint, mix and fades. |
| `Glow3d` | `glow3d` | Use `GlowShape3d.Billboard.tag()`, `.TaperedPlume` or `.Line`. The first two use width and height in `extent_or_tail.xy`. Lines use a local tail vector. |
| `ParticleBurst3d` | `particle_burst3d` | Change `serial` for each burst of `count` particles. Use a positive count and nonnegative spread. Set velocity, size, color, gravity and lifetime. |
| `AnimationState3d` | `animation_state3d` | Two ordered `AnimationLayer3d` values per rigged mesh. Use `play_clip_name(mut commands,"idle",true)` or `play_clip(symbol,true)`, then `state.step(dt)` each tick. |
| `BonePose3d` | `bone_pose3d` | Bit i in `mask` selects local GLB node i in `rotations` (0–31). `weight` blends the override after the clips. |
| `DirectionalLight3d` | `directional_light3d` | Orient via pose. Set `color`, `illuminance`, `shadow_distance` and `shadow_cascades`. |
| `PointSpotLight3d` | `light3d` | `shape` 0 point, 1 spot, 2 rectangle. Use `intensity`, `range`, `inner_angle_deg` / `outer_angle_deg` or `rect_size`. |
| `HdrEffect3d` | `hdr_effect3d` | One visible effect. Set `shader` and `enabled`. The first 16 parameter bytes receive `params` (Vec4). |
| `AudioEmitter3d` | `audio_emitter3d` | Persistent `clip` asset with `volume`, `range`, `looping` and `playing`. |
| `GameplayPause` | `gameplay_pause` | `active` flag. |
| `Sprite2d` | `sprite2d` | `texture` asset, `size`, `color` and `screen_space` (default false). |
| `Text2d` | `text2d` | Pair with `Transform2d`. Set a TrueType `font`, interned `text`, `font_size`, `color` and `align` (0 left, 1 center, 2 right). Text wraps at the viewport edge and honors newlines. `screen_space` defaults to true. A missing font ID uses `RenderBridge.set_default_font` when configured. |
| `Environment3d` | `environment3d` | Environment override. Global tuner uses `environment3d_tuner`. |
| `GraphicsSettings3d` | `graphics_settings3d` | Graphics override. Global tuner uses `graphics_settings3d_tuner`. |

| Event type | Slug | Payload |
| --- | --- | --- |
| `CollisionEvent3d` | `collision3d` | `entity_a`, `entity_b`, `normal`, `is_sensor` |
| `CrushEvent3d` | `crush3d` | `victim`, `crusher`, `support_entity`, `press_translation`, `from_carrier` |
| `PlaySoundEvent` | `play_sound` | One-shot `clip`, `chunk`, `local_position`, `volume`, `range`, `spatial` and `replicated` |

Field definitions live in [spatial components](../pkg/api/src/builtins.blood), [rendering](../pkg/api/src/builtins_render.blood), [media and events](../pkg/api/src/builtins_media.blood), [environment](../pkg/api/src/environment.blood) and [graphics](../pkg/api/src/graphics.blood).

## Water, shaders and procedural models

Use one active field, ocean, caustics receiver and optical volume per presentation. For each wave event write up to eight `impulses` as `(x, z, radius, height)` in metres from the field’s minimum X/Z corner, set `impulse_count` and increment `impulse_serial`. Pausing preserves the pending event. Ocean wind speed must be 1–100 and extent 16–4096 metres.

A material WGSL file may start with a single RON comment. Resource order is shader input order. An ocean shader uses `resources: ["ocean"]`.

```wgsl
// mycelium: (displacement_bound: 0.45, reflective_blend: true, transmission: 0.92, ior: 1.333, resources: ["water_field", "water_shore"])
```

Use `bridge.register_model(key, parts)?` for multiple `ChunkVisualMesh` parts in one local coordinate space, or `register_mesh(key, mesh)?` for one. Use `unregister_mesh(key)?` before reusing the key. Each part and each streamed chunk can point its `material_key` at a bundled `.mat.ron` file via `AssetId.from_path`. A missing or malformed kit, or a missing or corrupt texture, falls back to the mesh’s scalar material. Check `RenderStatus.material_fallbacks` for newly rejected revisions. Authored `emits_into_gi` and `uv_scale` override the mesh values only when present. Texture paths are bundle-relative.

```ron
(base_color: (1, 1, 1, 1), emissive_color: (0, 0, 0), emissive_strength: 1,
 roughness_factor: 0.8, metallic_factor: 0, alpha_cutoff: 0.5,
 alpha_masked: false, double_sided: false, uv_scale: (2, 2),
 albedo_texture: Some("assets/stone.png"), normal_texture: None, orm_texture: None)
```
