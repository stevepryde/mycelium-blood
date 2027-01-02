# Isolated playtests and tapes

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

## Sequence steps and watchpoints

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
