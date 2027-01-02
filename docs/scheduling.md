# Registration and scheduling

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

Generation owns `pkg/game_logic/src/generated_manifest.blood` ([typed helpers](components.md#typed-component-access), type `ROW_SIZE`, `schema()`, `read_bytes`, `write_bytes`, `manifest()`, `presentation_system`, `run_system`, `step_probe`, `generate_chunk` and `tuner_sources()`). The latter maps `slug.field` to a source path and UTF-8 byte interval `[start,end)` for literal commit-back. The adapter lives in `pkg/game_logic_hot/{package.blood,hot_shim.c,src/hot.blood}`. Regenerate after edits, including moves that shift spans.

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
