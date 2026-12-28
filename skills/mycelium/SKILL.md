---
name: mycelium
description: Create, edit, run and playtest Mycelium games in Blood 0.0.25 using myce, the Director MCP server, world annotations and regression tapes. Use for Blood game workspaces with engine.ron and pkg/game_logic.
---

# Mycelium for Blood

Use the matching mycelium-blood checkout. The links here resolve from its `skills/mycelium/` directory. If installed separately, open the same `docs/` paths in that checkout.

## Start or attach

1. Read the game’s `AGENTS.md` and `world.annotations.json` if present. For a new game, follow the [CLI guide](../../docs/README.md). Build `myce` in the engine with `blood build myce.main -o out/myce` after creating `out/`. Put that directory on PATH. Run `myce new <dir> --engine <checkout>` or `myce init` in the intended directory. Use `myce new <dir> --showcase` from the engine root for the lit courtyard, movement probe and replay. For an existing project, `init` refreshes integrations. When upgrading a game, follow the [upgrade notes](../../docs/README.md#updating-an-existing-game). Update both web shells and rebuild the server and clients together.
2. Run `myce status` at the game root. Reuse the reported host. Choose `myce dev` for native, `myce dev --headless` for offscreen GPU work, `myce dev --web --no-open` for a browser URL or `myce dev --host-only` to supervise roles explicitly. Match the endpoint to `.mcp.json`.
3. Call `list_annotations`, `list_processes` and `build_status`. Select the intended `process`. Work on the instruction delivered to this thread or explicitly selected by the user. A queued record may already be going to another thread. Report `working` with `update_annotation` and its current revision. Re-read after a conflict. Preserve human wording and anchors. Use `reply` and `needs_input` for a material blocker.

## Inspect and change

- Read [Director tools](../../docs/mcp-and-director.md). On web, use `get_director_focus` and `present_tuners` with the host annotation tools. Use native for forks, captures and source commits. Start with `get_director_focus`, `describe_schemas` and `inspect_entity` or `query_entities`. Follow lineage to the owning file. Use `observe_view` and `pick_pixel` without moving the player.
- Use the [gameplay API](../../docs/gameplay-api.md) for pure `pkg/game_logic` systems, probes and generators. Keep `caps: []` and zero FFI. Run `myce gen` after directive or layout edits. Leave generated files to the CLI. Prefer [typed component access](../../docs/gameplay-api.md#typed-component-access) over byte buffers. Use `T.get`, `T.each`, `T.each_mut`, `value.insert` and `T.remove` for game components and `T.ROWS` for built-ins. Read tuners with `T.get(world)` and emit game events with `event.emit(mut q)`.
- Follow [world and content](../../docs/world-and-content.md) for chunk coordinates, authored RON, media and export. Check `build_status` after reload and use `read_logs` for failures.

## Prove and finish

1. Call `fork_world` with `{"from":"director"}` for the inspected tick or `{"from":"live"}` for current state. Keep the same `process` and use the returned `fork_id` as `target` for patches, steps, sequences, probes and inspection. Omitting it selects live state.
2. Reproduce the behavior, check the result against the request and compare the same view or seed after edits. For a requested regression recording, `save_tape` under `tapes/` and `replay_tape` with verification. Always `dispose_fork` with that target, including on errors.
3. Persist accepted edits in source. Review all dirty values before any authorized live `commit_tuners`. Run `myce check` and `myce test`. Report evidence in a reply and mark completed instructions `ready` at the latest revision. Leave resolution to the owner.
4. Stop only processes you launched. Use `myce stop` for a host you started when the user does not need it left running. Preserve an attached session.
