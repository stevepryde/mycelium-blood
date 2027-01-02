# Entities, spatial queries and captures

## Game routing and inspection

All remaining tools accept optional `process` and `target`. Select a native development client for the [Director dispatcher](../pkg/director/src/dispatch.blood). A [browser process](director.md#browser-director) serves `get_director_focus`, `set_history_recording` and `present_tuners` alongside the host annotation tools. Use a native process for forks, probes, captures and source commits. `target` defaults to `"live"`. **Fork before experiments**, pass the returned `fork_id` as `target` on the same process, then dispose of it. History preview redirects live inspection to the inspected tick and blocks live changes.

A vector is `[x,y,z]` with finite numbers. A chunk is three signed i32s. A point is `{"chunk":[0,0,0],"local":[1,2,3]}`. Omitting `chunk` or passing a bare vector uses chunk zero. Use the object form in `patch_world.fields`.

| Tool | Arguments and effect |
| --- | --- |
| `get_director_focus` | `{}` → camera, tick, pause, `history_recording`, pins, zones, clips, annotations and `dirty_tuners`. |
| `set_history_recording` | `{"enabled":true}` starts recording at the live tick. `false` exits preview and drops retained history. Returns `recording` and `tick`. Live only. |
| `describe_schemas` | `filter?` substring on slugs. Returns components, events, intents, tuners, systems, probes, generation stages, prefab and region slugs. |
| `query_entities` | `components?` (all required slugs), `without?` (excluded slugs), both arrays. `name?` and `lineage?` substring, `limit=100` (positive), `near?` e.g. `{"pin":"@1","radius":10}` or `{"chunk":[0,0,0],"local":[2,0,3],"radius":4}`. |
| `inspect_entity` | `entity` or `pin` bound to an entity. Returns component values, hierarchy links, pose when available and `lineage_info`. |
| `read_trace` | `entity?`, `component?`, `event?`, `system?`, `since_tick=0`, `limit=50` (positive), `kind?` from `spawned`, `despawned`, `component_mutated`, `event_emitted`, `logic_swapped`, `system_panicked`, `invalid_write`. Newest first. |
| `present_tuners` | Live standalone. `fields:["movement.speed"]` or `fields:[]` opens the drawer. The first selected pin can also expose component fields such as `camera3d.fov_y_degrees`. |
| `commit_tuners` | Native standalone. `{}` writes all dirty values to registered sources, including component defaults. Inspect the full dirty set before committing. |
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

[Camera and capture handler](../pkg/director/src/media.blood). `observe_view` leaves the player camera in place. A worker loads the terrain around both the eye and the subject, including shots above the subject’s chunk. It uses the selected simulation, assets and logic generation. All arguments are optional.

```json
{
  "pose":{"eye_chunk":[0,0,0],"eye_local":[4,3,8],"look_at_chunk":[0,0,0],"look_at_local":[4,1,2],"fov_y":55},
  "width":640,"height":360,"preset":"single","channels":["rgb","depth"],"annotated":true
}
```

- Start from the Director camera. Put pose fields inside `pose` or at top level. `eye` and `look_at` are vector aliases for `eye_local` and `look_at_local`. Chunks default to zero. `fov_y` is in degrees, strictly between 0 and 180.
- Aim at a `pin` or `zone` by name. For an orbit supply `"orbit":{"target":{"pin":"@1"},"radius":5,"azimuth_deg":0,"elevation_deg":20}`. The three numbers shown are defaults. Radius must be positive and elevation within ±90°. `target` can also be a point. The center is the first available orbit target, zone, pin or explicit `look_at`. It defaults to five metres forward.
- `width` and `height` default to 384 each, range 64–2048. `channels` is an array of `rgb` (default), `annotated`, `depth`, `normal` or `segmentation`. `annotated=true` adds that channel. `include_hud` and `annotated` default false.
- `preset` is `single` (default), `turntable_4`, `ortho_top_map` or `before_after`. The comparison requires a previous observation of the same size. Only HUD-free captures update the cached last frame. A fork has its own observation cache. A matching pick reuses the captured geometry and origin records even if the live scene has since moved. A different size requests another render.

| Tool | Arguments |
| --- | --- |
| `pick_pixel` | In-bounds integers `x`, `y`, optional `width`, `height` and `view` (`agent` default or `director`). Agent picks reuse the last camera and dimensions when available. Returns hit pose, normal, depth, entity and lineage or null. |
| `audit_region` | `center_chunk` (default zero), `radius_chunks=1` (0–1024), or `zone:"@zone_1"`. `bounds` accepts a zone name, `{"center":[0,0,0],"radius":10}` or `{"chunks":[[0,0,0],[1,0,1]]}`. For a two-entity finding, `entity` and `other_entity` identify both participants. Fork reports have no GPU telemetry. |
| `capture_clip` | `duration_ticks` (1–3600), `width=384` (64–1920), `height=216` (64–1080), `fps=30` (1–120), `include_audio=true`, `camera?` using pose fields. Without `camera`, play follows the primary game camera when available and Director holds the inspected view. Optionally choose `probe` slug or `sequence` step array. Writes MP4 and PNG under `.mycelium/captures/`. |
