# MCP and Director Mode

Use the HTTP endpoint printed by `myce status` (normally `http://127.0.0.1:7801/mcp`). For JSON-RPC `tools/call`, pass `params` as `{"name":"list_processes","arguments":{}}`. Check `result.isError`. Host replies include `structuredContent`. Game replies use `content` text blocks containing JSON or PNG image blocks.

The [host](../pkg/dev/src/mcp.blood) exposes **32 tools**. It adds seven host tools to the [25 protocol definitions](../pkg/protocol/src/tools.blood), replacing the four annotation definitions. Use the host shapes below. `?` marks optional inputs and `=` gives defaults. Names, slugs, paths and process IDs are strings. Use raw unsigned 64-bit entity numbers without rounding.

## Host supervision

| Tool | Arguments and effect |
| --- | --- |
| `list_processes` | `{}` → configured roles and supervised processes. Select the returned `id`. With multiple running instances, specify `process` for calls that select one. |
| `start_process` | `role`, `name?` (process ID, 1–64 ASCII letters, digits, hyphens or underscores), `headless=false`. Unnamed clients get `client-1`, `client-2`, etc. |
| `stop_process` | `process?`. Stop one instance and keep its logs. |
| `restart_process` | `process?`. Restart with the same instance ID and data directory. |
| `build_status` | `{}` → build, diagnostics, reload and fault information. Fix failed builds before forwarding game tools. |
| `read_logs` | `process?`, `tail=200` (unsigned), `errors_only=false`. |
| `export_game` | `target` is `native`, `macos-app`, `web` or `server`. Writes a release. |

## Shared annotation queue

Read [project notes](../pkg/dev/src/annotations.blood) before editing. Offline, read `world.annotations.json`. Preserve human text and spatial references. Use MCP to serialize writes. On revision conflict, reload the record and reassess.

| Tool | Arguments |
| --- | --- |
| `list_annotations` | Optional `id`, `kind` (`note`, `rule`, `instruction`), `status` (`saved`, `queued`, `working`, `needs_input`, `ready`, `resolved`), `entity`, `pin`, `lineage` and `near:{"pos":[x,y,z],"radius":r}` in global coordinates. |
| `add_annotation` | `text`, `kind="note"` or `"rule"`, `process?`. Host assigns the ID. Optionally choose one anchor source — `from` (existing annotation ID), `pos` (global triple), `entity`, or a combination of bookmark names `pin`, `zone`, `clip`. |
| `update_annotation` | `id`, `revision` (current unsigned integer), optional `text` for agent notes/rules, nonempty `reply` or `status`. Only active instructions accept `working`, `needs_input` or `ready`. |
| `delete_annotation` | `id` and current `revision`. Only agent-authored notes and rules can be deleted. |

For an assigned queued instruction, set `working`. Reply with a specific question and `needs_input` when blocked, or evidence and `ready` when done. Leave `resolved` to the owner. Fetch the current revision before each update.

## Game routing and inspection

All remaining tools accept optional `process` and `target`. Select a native development client for the [Director dispatcher](../pkg/director/src/dispatch.blood). The generated browser control loop handles heartbeat, shutdown and reload. Use the native session for full inspection. `target` defaults to `"live"`. **Fork before experiments**, pass the returned `fork_id` as `target` on the same process, then dispose of it. History preview redirects live inspection to the inspected tick and blocks live changes.

A vector is `[x,y,z]` with finite numbers. A chunk is three signed i32s. A point is `{"chunk":[0,0,0],"local":[1,2,3]}`. Omitting `chunk` or passing a bare vector uses chunk zero. Use the object form in `patch_world.fields`.

| Tool | Arguments and effect |
| --- | --- |
| `get_director_focus` | `{}` → camera, tick, pause, pins, zones, clips, annotations and `dirty_tuners`. |
| `describe_schemas` | `filter?` substring on slugs. Returns components, events, intents, tuners, systems, probes, generation stages, prefab and region slugs. |
| `query_entities` | `components?` (all required slugs), `without?` (excluded slugs), both arrays. `name?` and `lineage?` substring, `limit=100` (positive), `near?` e.g. `{"pin":"@1","radius":10}` or `{"chunk":[0,0,0],"local":[2,0,3],"radius":4}`. |
| `inspect_entity` | `entity` or `pin` bound to an entity. Returns component values, hierarchy links, pose when available and `lineage_info`. |
| `read_trace` | `entity?`, `component?`, `event?`, `system?`, `since_tick=0`, `limit=50` (positive), `kind?` from `spawned`, `despawned`, `component_mutated`, `event_emitted`, `logic_swapped`, `system_panicked`, `invalid_write`. Newest first. |
| `present_tuners` | Live only. `fields:["movement.speed"]` or `fields:[]` for all. Opens the drawer. |
| `commit_tuners` | Live only. `{}` writes all dirty values to registered sources. Inspect the full dirty set before committing. |
| `patch_world` | One ephemeral `op` per request. See below. |
| `spatial_query` | One `kind` and `params` or a `queries` array. See below. |

### World patches

[Patch handler](../pkg/director/src/entities.blood). Put operation arguments beside `op`. For example, `{"target":"<fork_id>","op":"set_component","entity":42,"component":"sample_actor","fields":{"health":25}}`. Substitute a current entity ID.

| `op` | Other arguments |
| --- | --- |
| `spawn` | None for a bare actor, `fields` as a point for placement, or `component` slug with `fields` as a field patch. Returns `entity`. The handler also reads an optional `name` outside the advertised schema. |
| `spawn_prefab` | `prefab` slug, optional point `fields`. Returns the root `entity`. |
| `despawn` | `entity` |
| `set_component` | `entity`, `component` slug and `fields` object. Patches the current row or descriptor defaults. |
| `teleport` | `entity`, `fields` point. Normalizes `world_transform3d`. |
| `set_tuner` | `"tuner":"movement","fields":{"speed":8}` or `"tuner":"movement.speed","fields":{"value":8}`. |
| `set_time_scale` | `time_scale` number in [0,100]. |
| `pause`, `resume` | No additional fields. Standalone only. |

### Spatial queries

[Spatial handler](../pkg/director/src/spatial.blood). Send `{"kind":"ground_under","params":{"origin":[1,5,1],"max_dist":10}}` or `{"queries":[{"kind":"ground_under","params":{"origin":[1,5,1]}}]}`. Batch results preserve order.

Every `params` takes a start point as `origin` (aliases `from`, `center`, `position`, `start`, or the point object itself). `layer_mask` defaults to 4294967295. `max_dist` defaults to 1000 and must be nonnegative. Sweeps use `delta` for travel.

| `kind` | Additional parameters and result |
| --- | --- |
| `raycast3d`, `raycast` | Nonzero vector `dir` or `direction`. Uses `max_dist`. Hit or null. |
| `ground_under` | Uses `max_dist`. Hit or null. |
| `cast_sphere3d` | Positive `radius`, vector `delta`. Hit or null. |
| `sweep_capsule` | Positive `radius`, `half_height=0` (nonnegative), vector `delta`. Hit or null. |
| `overlap_sphere` | Positive `radius`. Array of entity, collider and lineage IDs. |
| `line_of_sight` | `to` point. Boolean. |
| `nav_path` | `goal` or `to` point. Array of waypoints. |

## Offscreen inspection and QA

[Camera and capture handler](../pkg/director/src/media.blood). `observe_view` leaves the player camera in place. All arguments are optional.

```json
{
  "pose":{"eye_chunk":[0,0,0],"eye_local":[4,3,8],"look_at_chunk":[0,0,0],"look_at_local":[4,1,2],"fov_y":55},
  "width":640,"height":360,"preset":"single","channels":["rgb","depth"],"annotated":true
}
```

- Start from the Director camera. Put pose fields inside `pose` or at top level. `eye` and `look_at` are vector aliases for `eye_local` and `look_at_local`. Chunks default to zero. `fov_y` is in degrees, strictly between 0 and 180.
- Aim at a `pin` or `zone` by name. For an orbit supply `"orbit":{"target":{"pin":"@1"},"radius":5,"azimuth_deg":0,"elevation_deg":20}`. The three numbers shown are defaults. Radius must be positive and elevation within ±90°. `target` can also be a point. Center precedence is orbit target, zone, pin, then five units forward.
- `width` and `height` default to 384 each, range 64–2048. `channels` is an array of `rgb` (default), `annotated`, `depth`, `normal` or `segmentation`. `annotated=true` adds that channel. `include_hud` and `annotated` default false.
- `preset` is `single` (default), `turntable_4`, `ortho_top_map` or `before_after`. The comparison requires a previous observation of the same size. Only HUD-free captures update the cached last frame.

| Tool | Arguments |
| --- | --- |
| `pick_pixel` | In-bounds integers `x`, `y`, optional `width`, `height` and `view` (`agent` default or `director`). Agent picks reuse the last camera and dimensions when available. Returns hit pose, normal, depth, entity and lineage or null. |
| `audit_region` | `center_chunk` (default zero), `radius_chunks=1` (0–1024), or `zone:"@zone_1"`. `bounds` accepts a zone name, `{"center":[0,0,0],"radius":10}` or `{"chunks":[[0,0,0],[1,0,1]]}`. Fork reports have no GPU telemetry. |
| `capture_clip` | `duration_ticks` (1–3600), `width=384` (64–1920), `height=216` (64–1080), `fps=30` (1–120), `include_audio=true`, `camera?` using pose fields. Optionally choose `probe` slug or `sequence` step array. Writes MP4 and PNG under `.mycelium/captures/`. |

## Isolated playtests and tapes

| Tool | Arguments |
| --- | --- |
| `fork_world` | `from` defaults to `live`. Also `director`, `tick:120`, `rewind:30`, `clip:@clip_1` (start), `fresh_seed:7`. `name?` is advertised, but use the returned `fork_id`. Default pool limit 8, idle expiry 300 seconds. |
| `dispose_fork` | Required `target` equal to the fork ID. Release it in cleanup even on failure. |
| `step_sim` | `ticks=1` (1–100000), `watchpoints?`. Check `faulted`, `matched_watchpoint`, `ticks_run` and `digest`. |
| `run_sequence` | `steps` array, optional `watchpoints` and `capture_clip=false`. Check `passed`, `message` and `matched_watchpoint`. |
| `run_probe` | `probe` slug, `max_ticks=600` (1–100000). Runs a detached copy. |
| `sim_batch` | `probe`, nonempty `seeds` array of u64s, `max_ticks=1200` (1–100000). Fresh simulations per seed. |
| `save_tape` | `path` such as `tapes/arrival.tape.ron`, `from` defaults to `live` or use `director`, a clip name or `clip:<name>`. Keep any snapshot sidecar. |
| `replay_tape` | `path`, `verify_digests=true`. Replay in isolation. Both tape paths must be relative, end in `.tape.ron` and contain neither `..` nor backslashes. |

### Sequence steps and watchpoints

[Playtest parser](../pkg/director/src/playtest.blood). Each step has a string `step` discriminator. The handler additionally reads top-level `player` (u32, default 0) and fallback `entity` outside the published schema. Supply the entity on the relevant step. For starter movement, select player 1.

```json
{
  "target":"<fork_id>", "player":1,
  "steps":[
    {"step":"hold_action","action":"move_right","ticks":20},
    {"step":"wait_ticks","ticks":2},
    {"step":"assert","predicate":{"kind":"entity_count","component":"sample_actor","op":"ge","value":1}}
  ],
  "watchpoints":[{"kind":"system_fault"}]
}
```

| `step` | Fields |
| --- | --- |
| `wait_ticks` | `ticks=1` |
| `wait_until` | `predicate`, `timeout_ticks=600` |
| `assert` | `predicate` |
| `hold_action` | Nonempty `action`, `ticks=1`, `value=1` |
| `tap_action` | Nonempty `action`, `value=1` |
| `interact` | `action="interact"`, `ticks=1` |
| `move_to` | `entity`, `to`, `arrival_radius=0.75`, `timeout_ticks=600`, `action="move"`. Supply a movement action supported by the game. |
| `look_at` | `entity`, `target` destination |

Step tick counts and timeouts range from 1 to 100000. Destinations accept a point, `{"pin":"@1"}`, `{"kind":"pin","name":"@1"}` or `{"kind":"entity","id":42}`.

`watchpoints` is an array of predicate objects. Use one such object for `predicate`. Comparison `op` is `eq`, `ne`, `lt`, `le`, `gt` or `ge`.

| `kind` | Other fields |
| --- | --- |
| `system_fault` | None |
| `event_emitted` | `event` slug |
| `entity_near` | `entity`, `target` point, `radius` |
| `entity_count` | `component`, `op`, unsigned `value` |
| `component_field` (also default) | `component`, `field`, optional `entity`, `op` and `value` matching the scalar field type |

## Native Director controls

[Input routing](../pkg/client_dev/src/dev_session.blood) · [composer](../pkg/client_dev/src/interaction.blood) · [selection](../pkg/director/src/state.blood)

- **Tab** toggles Director, pausing standalone. **Right drag** looks, **WASD** flies, **Q/E** descends/ascends, **Shift** boosts and the wheel adjusts speed.
- **Left click** a hit for `@1`. **Shift-click** adds pins. **Z** toggles area selection, then drag between hits for `@zone_1`. **F** faces the latest pin. **T** teleports its entity to a different hovered hit or the camera in Director mode.
- Selection opens the composer. **Enter** queues an instruction, **Ctrl+S** saves a note, **Ctrl+Shift+S** saves a rule. **Escape** dismisses the composer, drawer, help or history preview in order before leaving Director.
- Drag the lower timeline to inspect history. **F2** toggles tuners. Drag values, scroll the drawer and use its commit/revert controls. **F1** toggles help, **H** hides overlays and **P** toggles the inset.

## Playbooks

- **Visual defect** — Read focus, capture `rgb` and `annotated`, pick a pixel and inspect lineage. Edit the owning prefab, stamp or generator. After a successful reload, repeat the pose and use `before_after` if the cached frame is still available.
- **Simulation defect** — Fork the inspected tick, reproduce with a sequence, stop on a predicate and read the trace. Save a tape when useful, dispose of the fork, then replay against the fix. Use `sim_batch` for seed-sensitive behavior.
- **Tune a value** — Test `set_tuner` on a fork, dispose of it, then present the live fields for selection. Review `dirty_tuners` before an authorized commit. Regenerate and check the source diff.
