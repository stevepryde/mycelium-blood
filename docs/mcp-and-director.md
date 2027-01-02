# MCP and Director Mode

Use the HTTP endpoint printed by `myce status` (normally `http://127.0.0.1:7801/mcp`). For JSON-RPC `tools/call`, pass `params` as `{"name":"list_processes","arguments":{}}`. Check `result.isError`. Host replies include `structuredContent`. Game replies use `content` text blocks containing JSON or PNG image blocks.

Discover the current inventory with `myce tools` or MCP `tools/list` whenever you attach. Read the schema with `myce tools <name>` and call through your MCP client or `myce call <name> '<arguments>'`, replacing the placeholder with a JSON object. Both CLI commands use the running checkout's verified host. For example, `myce call read_logs '{"process":"standalone","tail":5}'` fetches recent output.

The [host](../pkg/dev/src/mcp.blood) adds supervision and export tools to the [protocol definitions](../pkg/protocol/src/tools.blood) and replaces the annotation definitions. Use the running host’s schemas for the current set of tools and arguments. Below, `?` marks optional inputs and `=` gives defaults. Names, slugs, paths and process IDs are strings. Use raw unsigned 64-bit entity numbers without rounding.

## Host supervision

| Tool | Arguments and effect |
| --- | --- |
| `list_processes` | `{}` → roles and processes. Use `id` as `process` when selecting among running instances. `connected` reports the game socket. `director_bound` reports whether a T3 thread was selected. |
| `start_process` | `role`, `name?` (process ID, 1–64 ASCII letters, digits, hyphens or underscores), `headless=false`, `director_thread?` (except server). Reuses a running instance by ID and role. Unnamed clients get `client-1`, `client-2`, etc. |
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

Work only on the instruction assigned to you. Set `working` when starting. Reply with a specific question and `needs_input` when blocked, or evidence and `ready` when done. Leave `resolved` to the owner. Fetch the current revision before each update.

### Connect Director to T3 Code

Run `myce dev` or `myce dev --web` from the intended T3 thread in the game checkout. [myce](../pkg/myce/src/attach.blood) passes `T3CODE_THREAD_ID` on launch and reattach. For MCP, call `start_process` with `{"role":"standalone","director_thread":"<thread-id>"}`. Thread IDs accept 1–256 ASCII letters, digits, dots, underscores and hyphens, with no leading hyphen. Omit the thread to keep an existing binding or inherit the supervisor's launch thread for a new game. The server has no Director.

The [supervisor](../pkg/dev/src/director_route.blood) uses `T3CODE_CLI_PATH` if set at startup. Otherwise it prefers `~/.t3/bin/t3` and falls back to `t3` on PATH. It checks the project and worktree before delivery. To switch threads on a running game, finish work and drain the old queue, then repeat the launch command from the new thread. Both threads must be reachable.

| What you see | What to do |
| --- | --- |
| **Agent busy** or waiting count | Leave the supervisor running. It delivers one turn at a time per thread across games. Busy threads and temporary CLI outages hold pending work. |
| **Needs input** | Open the instruction and **Reply** from a game bound to the asking thread. Replies made while offline travel together in order. An answer to a pending T3 question takes precedence over queued work. A question posted through MCP can outlive a completed turn. Replies return to the original thread. Check T3 directly if the question belongs to another turn or multiple requests are pending. |
| **Ready** | Review the reply and change, then **Resolve** or **Reply** to follow up. |
| **Queued** after an unbound launch, full queue or host restart | The record survives in `world.annotations.json`. Reattach to the intended thread, check T3 and use **Retry** if still needed. Reopening the inbox, undoing a change and restarting the supervisor never submit saved records. |
| Delivery uncertain or disconnected during submission | Check the inbox and T3 before resending. An interrupted CLI may already have sent the message. The host never repeats an uncertain send automatically. |

Only **Send**, **Reply** and **Retry** request delivery. The host accepts up to 256 outstanding submissions and a 1 MiB prompt including annotation context. A queued status alone does not confirm receipt. Undo and Delete cannot recall a turn that reached T3.

## Game routing and inspection

All remaining tools accept optional `process` and `target`. Select a native development client for the [Director dispatcher](../pkg/director/src/dispatch.blood). A [browser process](#browser-director) serves `get_director_focus`, `set_history_recording` and `present_tuners` alongside the host annotation tools. Use a native process for forks, probes, captures and source commits. `target` defaults to `"live"`. **Fork before experiments**, pass the returned `fork_id` as `target` on the same process, then dispose of it. History preview redirects live inspection to the inspected tick and blocks live changes.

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

## Isolated playtests and tapes

| Tool | Arguments |
| --- | --- |
| `fork_world` | `from` defaults to `live`. Also `director`, `tick:120`, `rewind:30`, `clip:@clip_1` (start), `fresh_seed:7`. `name?` is advertised, but use the returned `fork_id`. Default pool limit 8, idle expiry 300 seconds. |
| `dispose_fork` | Required `target` equal to the fork ID. Release it in cleanup even on failure. |
| `step_sim` | `ticks=1` (1–100000), `watchpoints?`. Check `faulted`, `matched_watchpoint`, `ticks_run` and `digest`. |
| `run_sequence` | `steps` array, optional `watchpoints` and `capture_clip=false`. Check `passed`, `message` and `matched_watchpoint`. With `capture_clip:true` the live controller runs once. A worker replays the committed inputs from the starting snapshot for video. |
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

[Input routing](../pkg/client_dev/src/dev_session.blood) · [Editor](../pkg/director/src/editor.blood) · [Selection](../pkg/director/src/state.blood) · [History and captures](../pkg/client_dev/src/interaction.blood)

**Tab** enters Director and pauses standalone play. Multiplayer continues. **Cmd+Tab**, **Ctrl+Tab** and **Alt+Tab** never toggle Director. Switching away releases held actions and pointer capture immediately.

Director takes input while the game HUD and menus remain visible underneath. **Game paused** means the game was already paused or has its own pause active. **Paused** means Director paused a running game. **Space** plays or pauses the simulation. **Esc** backs out one layer at a time. Finish or dismiss an open draft before using **Tab** to return to play with the previous pause state. While typing, use the on-screen buttons for camera and selection actions.

| Action | Controls |
| --- | --- |
| Fly | Hold the right mouse button to look. Use **WASD** to fly, **Q/E** to descend or rise, **Shift** for 4× speed and the wheel to change speed. |
| Select | Click a surface to open Compose. **Shift-click** toggles additional targets. **Inspect** shows the last pin's name, local coordinates and available entity ID. **Focus** glides toward the first pin. **Teleport** moves the local player or active camera to that surface in live standalone play. In Detail, use **F** or **T** for the same actions on a saved pin. |
| Mark an area | Choose **Area** or press **Z**, choose **Box** or **Cylinder**, then drag between two hits. Adjust dimensions in the draft. Pins and zones become persistent on save or send. |
| Display | **?** or **F1** opens help. **Tools** toggles markers, the game HUD and the last agent view (**P**). Open **Diagnostics** for ticks, input ownership, hitches and build errors. **H** hides or restores only Director controls. Hiding the game HUD in **Tools** lasts until you exit Director. |
| Tune | **F2** or **Tools → Live tuning** opens the drawer. Scrub values, toggle switches or select options. **Commit to Source** writes dirty values and **Revert** restores source values. |

### Compose, detail, edit and reply

Use **Ctrl** or **Cmd** for shortcuts. **Shift+Enter** inserts a line break. Drag or use **Shift+arrows** to select text. **Ctrl+A/C/X/V** selects all, copies, cuts or pastes. **Ctrl+Z** undoes up to 32 draft edits. Native [clipboard access](../pkg/host_dev/src/clipboard.blood) uses `pbcopy`/`pbpaste`, `wl-copy`/`wl-paste`, `xclip` or PowerShell. Paste accepts up to 1 MiB of UTF-8.

- **Compose** — **Enter** sends an instruction. **Ctrl+S** saves a note and **Ctrl+Shift+S** saves a rule. Both stay in the project for reference.
- **Detail** — Open a pin badge or choose a record in **Notes** (**N**). **Refresh** reloads the shared inbox. **Copy** includes replies, ID and tick. **Delete** removes the entry. Use **Undo** in Notes or **Ctrl+Z** outside text entry to reverse a local annotation change if its revision still matches.
- **Edit** — Change a note or rule. **Enter** keeps its kind, or choose **Save note** or **Save rule** to change it. Saved anchors stay attached.
- **Reply** — Open an instruction and press **Enter** in the reply field to append and send a follow-up. If another writer changed the record, copy the draft, refresh and reopen before retrying.

### Revisit a view or clip

**View** restores the saved camera in the live world, falling back to the first pin when available. **Compare** alternates a saved PNG and the current scene at that viewpoint using **Show current** and **Show before**.

Native dev sessions report active gameplay frames of 50 ms or longer in **Diagnostics** and `build_status.runtime_diagnostics`, at most once per second. The likely cause uses measured simulation and render time, upload volume and available GPU timings. Unaccounted time includes presentation and host scheduling. Hosts that advance gameplay or hydrate media before stepping can call `DevSession.record_frame_work(sim_ms, hydrate_ms, sim_ticks)` before each frame. Set `DevSession.hitch_threshold_ms` to adjust the threshold.

History starts off. Turn on **Tools → Record history** before the event you want to inspect. Turning it off discards the recorded window. Saved tapes remain available.

Drag the timeline through up to 60 seconds of read-only history. Blue marks show events, gold marks show annotations and green bars show clips. **Left/Right** steps one tick, or one second with **Shift**. **Space** plays or pauses. Cycle replay speed from 0.25× to 2×. **Latest** returns to the live tick and leaves standalone paused.

Choose **Select clip**, then drag a range. **Save clip** creates a session bookmark such as `@clip_1`. **Annotate** attaches the interval to a draft. Save writes the annotation and available tape first. Workers add the view and pin thumbnails under `.mycelium/annotations/<id>/` while play continues. A capture failure leaves the annotation available. For a range crossing a world edit, choose a shorter interval on one side of the edit. **Replay** uses the archived tape when present. Without one, replay requires the original bookmark and retained history.

## Browser Director

Run `myce dev --web` or use `myce dev --web --no-open` and open the exact printed URL directly in a top-level tab. The host supplies the launch proof once in the page. The tab keeps it in session storage for reloads. Keep the URL private. Use **Reconnect** after a socket interruption. If the proof is missing or refused, return to the connected tab or rerun `myce dev --web` once it disconnects.

For [multiplayer](README.md#local-multiplayer), configure the browser role before launch. The match continues while the panel is open. You can fly, inspect and annotate. Pause, local history, live tuning and teleport are unavailable in a connected match.

Press **Tab** or choose **Director** to open the [shared inbox](../pkg/dev/src/browser_shell.blood). Local play pauses and Director takes input. **Cmd+Tab**, **Ctrl+Tab** and **Alt+Tab** leave Director unchanged. **Shift+Tab** moves focus backward in the browser. Use the same send, save and newline shortcuts as native. Select a record to edit or reply. **Copy thread** includes replies, the annotation ID and tick.

- **Fly** moves independently with **WASD**, **Q/E**, **Shift** to boost, right-drag or arrows to look, and the wheel to change speed. **Done** holds that view while you work. **Player view** restores the gameplay camera. **Pause game** keeps a local game paused after closing the panel.
- **Add pin** highlights and picks a visible opaque or masked WebGPU surface. Shift-click to toggle several targets. For keyboard selection, use arrows and **Enter**, holding **Shift** for single-pixel steps. **Zone** accepts a click or a drag between surfaces. Choose a cylinder or box and edit its size in metres.
- **Tools** can show saved pins, inspect an entity, hide the game HUD until you close Director, or teleport the local player to a selected surface in live standalone play. New annotations retain the inspected tick, camera and field of view. **View** restores the saved camera or approaches the first pin.
- Enable **Tools → Record history** before playing. **Timeline** opens read-only local history. Step, scrub or play it at 0.25× to 2×. Choose **Clip start**, move to the other endpoint, then **Save clip** for a session bookmark or **Attach clip** for a draft. **Annotate** starts a note at the inspected tick. **Latest** returns to the live world. Replay requires this tab’s recording and the range to remain in history. A reload ends that recording.
- **F2** or **Tune** shows live standalone controls. A pin can select one component instance. **Revert all** restores mounted resource values and the original instance fields. Browser edits are temporary. Use the native Director for source commits, screenshot comparison and archived tape playback.

**Undo** reverses the last saved change in the connected session. **Cancel** discards the draft. **Close** or **Esc** from the inbox returns to play. A pending build reload waits for draft text and attachments to be saved or cancelled.

## Playbooks

- **Visual defect** — Read focus, capture `rgb` and `annotated`, pick a pixel and inspect lineage. Edit the owning prefab, stamp or generator. After a successful reload, repeat the pose and use `before_after` if the cached frame is still available.
- **Simulation defect** — Fork the inspected tick, reproduce with a sequence, stop on a predicate and read the trace. Save a tape when useful, dispose of the fork, then replay against the fix. Use `sim_batch` for seed-sensitive behavior.
- **Tune a value** — Test `set_tuner` on a fork, dispose of it, then present the live fields for selection. Review `dirty_tuners` before an authorized commit. Regenerate and check the source diff.
