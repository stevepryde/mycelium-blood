# Director and Agent Loop

`mycelium.dev`, `mycelium.protocol`, and `mycelium.director` form the human-and-agent live development loop: an immortal out-of-process MCP supervisor (built on Blood's `http` and `watch` packages), an in-game God-Mode Director HUD for human spatial steering, and multimodal inspection, auditing, forked hyper-time simulation, and autonomous playtesting tools (`D-9`..`D-14`, `D-23`, `D-24`).

## Out-of-Process Dev Host (`mycelium.dev`) & Control Channel

```text
AI Agent(s) ──HTTP MCP──► mycelium.dev ◄──Loopback WS── standalone | server | client | web
   │                           │
   └──edits .blood/.ron/.wgsl─►├── bg `blood build --dev --emit cdylib` -> SwapLogic
                               ├── instant .ron / .wgsl / asset hot-patch notice
                               └── bounded headless `fork_world` worker pool
```

- **DEV-1 — Immortal MCP Endpoint (`D-9`).** `myce dev` starts `mycelium.dev`, serving streamable HTTP MCP (`http` package) on `127.0.0.1:<mcp_port>/mcp` (from `engine.ron`, loopback-only). Multiple concurrent AI agent threads/subagents may attach simultaneously. Reuse the checkout's supervised game on subsequent starts, retain last working logic across failed builds, hot-swap native logic and reload web builds, and recover crashed/hung native processes (suppressing crash loops within 30 s).
- **DEV-2 — Outbound Control Channel.** Supervised native processes (`MYCELIUM_CONTROL_URL`, `MYCELIUM_PROCESS_ID`) and browser tabs (`?control=ws://...&process=<id>`, strictly `Origin`-checked + launch-token-checked) connect *out* to `mycelium.dev` over WebSocket and exchange `Hello` / `Welcome` verifying exact `PROTOCOL_VERSION` and `ENGINE_VERSION`.
- **DEV-3 — Edit-Before-Tool Ordering.** Every MCP tool call flushes `watch` file diffs before dispatching: `.ron`/`.wgsl`/asset changes emit `FilesChanged` ahead of the request; `pkg/game_logic/**/*.blood` changes await the in-flight `--dev --emit cdylib` compile and deliver `SwapLogic` (or return structured compiler refusals immediately) so agents never inspect stale code.
- **DEV-4 — Process Topology & Isolated Save Slots.** `mycelium.dev` manages multiple simultaneous roles (`standalone`, `server`, `client-1..N`, `web`, `web-client`), collecting 2,000-line log rings and assigning each native process a durable `.mycelium/data/<id>/` directory.

## In-Game Director Mode (`mycelium.director`, `mycelium.client_dev` only)

Linked only into `mycelium.client_dev` (`D-11`, `ARCH-7`). Drawn on `sgl.r2d` overlays and **never included in `AgentView` captures or clean `PlayerView` gameplay screenshots**.

- **DIR-1 — Non-Intrusive Co-Play & Status Pill.** During normal play, zero chrome covers the screen except a minimal bottom status pill shown only when paused, rewound, input-locked by an agent test, or holding compile/reload errors.
- **DIR-2 — Entry & God-Mode Camera.** `Tab` pauses local simulation, releases gameplay input, and detaches the flycam (WASD + Q/E, Shift boost, wheel speed, RMB look, `F` focus, `F1` help, `H` hide controls, `Esc` dismiss). Exiting restores prior pause state at the live tick. Multiplayer clients cannot pause remote servers.
- **DIR-3 — Spatial Selection.** Hover previews one hit (ring + outline); click selects and opens a focused composer; dragging/camera movement/cancelling never drops a pin; Shift-click adds targets; Area mode paints a 3D volume; Teleport is an explicit live action.
- **DIR-4 — World Annotations (`D-10`, `D-12`).** Enter submits an explicit human instruction (queued FIFO per bound agent thread); Save note / Save rule store reference material in `world.annotations.json` without dispatching work. Saved anchors carry coordinates, `Lineage`, tick, component, and camera context. Revision-checked atomic writes protect `world.annotations.json`. Exports omit annotations and `.mycelium/`.
- **DIR-5 — Read-Only History Preview.** Timeline scrubbing (last 60 s) reconstructs a separate inspection world; exiting discards the preview. No action rewinds or overwrites live gameplay state; tuning and teleport are disabled in history.
- **DIR-6 — `@tune` Live Scrub Drawer (`D-10`).** `F2` or `present_tuners` opens a compact `sgl.r2d` drawer of sliders/toggles/colors updating live memory immediately (`ephemeral: true`). **Commit to Source** rewrites the owning `.ron` field or Blood literal span on disk; **Revert** restores disk values.
- **DIR-7 — Optional `AgentView` PiP.** Toggleable `240×135` inset showing active `AgentView` inspection without disturbing `PlayerView`/`DirectorView`.

## MCP Capabilities & Agent Tool Suite

Tools accept optional `target` (`"live"` / process ID / `fork_id`), defaulting to the active authoritative process.

- **AGT-1 — Process & export lifecycle:** `list_processes`, `start_process`, `stop_process`, `restart_process`, `read_logs`, `export_game`.
- **AGT-2 — `build_status`:** Latest `dev-hot` build generation, compile duration, `.ron`/`.wgsl`/asset reload summary, structured compiler/content errors (`file:line:col`), and recent runtime traps.
- **AGT-3 — `get_director_focus` & Annotations:** Current mode, camera, tick, active `@pin`/`@zone`/`@clip` bookmarks with resolved `Lineage`, uncommitted `@tune` values, plus `list_annotations`, `add_annotation`, `update_annotation`, `delete_annotation` (with revision checks and per-thread FIFO delivery discipline).
- **AGT-4 — `describe_schemas`, `present_tuners`, & `commit_tuners`:** Introspect registered `Component`, `Event`, `Tune`, `ProcGenStage`, `Prefab`, `Region`, and tactical action schemas; present and commit tuners.
- **AGT-5 — ECS & causal trace queries:** `query_entities`, `inspect_entity`, `read_trace` (`ECS-12`).
- **AGT-6 — `spatial_query` & `patch_world`:** Batch `raycast`, `sweep_capsule`, `ground_under`, `overlap_sphere`, `nav_path`, `line_of_sight`; ephemeral `spawn_prefab`, `despawn`, `set_component`, `teleport`, `set_time_scale`.
- **AGT-7 — `observe_view` & `pick_pixel`:** Offscreen `AgentView` captures (`rgb`, `annotated`, `depth`, `normal`, `segmentation`, presets) without moving `PlayerView`, and exact pixel picking (`REN-11`, `REN-12`).
- **Placement scope.** In `audit_region` and `myce audit`, select and report authoritative entities by their world pose. Use the actual offset collider or the visible static mesh base for a downward probe of up to 25 m, including supports in neighbouring chunks. `AuditPlacement3d` can override a mesh base or exempt intentional suspension or penetration independently. Hidden meshes cannot generate visual overlap warnings.
- **AGT-8 — `audit_region` & `capture_clip`:** Deterministic QA checks for floating geometry (`> 0.02 m`), solid penetration (`> 0.05 m`), coplanar Z-fighting (`< 0.002 m`), NavMesh islands/reachability/choke points, and visual/GPU health (`sgl.r3d` stats + `GpuTiming`), plus deterministic fixed-`dt` MP4 + audio telemetry recording (`CAP-5`, `CAP-6`).
- **AGT-9 — `fork_world`, `dispose_fork`, & `step_sim`:** Temporary isolated simulations on a bounded worker pool (`D-31`, 5-minute idle expiry, no write-back) stepping `1..=100_000` ticks with typed `watchpoints` halting early on predicate or trap.
- **AGT-10 — `run_sequence`:** Zero-compile 60 Hz closed-loop tactical controller (`MoveTo`, `LookAt`, `HoldAction`, `TapAction`, `Interact`, `WaitTicks`, `WaitUntil`, `Assert`).
- **AGT-11 — `run_probe` & `sim_batch`:** Run compiled Blood probe functions in `game_logic` (single or parallel Monte Carlo sweep over `std.tasks`).
- **AGT-12 — `save_tape` & `replay_tape`:** Save and replay deterministic `.tape.ron` regression files (`(world_seed | base_snapshot, tick_inputs, checkpoint_digests)`), integrated with `myce test`.

## Acceptance

- Concurrent human God-Mode flight + agent `fork_world` (`10,000` ticks), `AgentView` `annotated` capture, `audit_region`, and `.blood` edit complete without disturbing the human's camera or dropping the MCP session (`DEV-1`, `DIR-1`, `REN-11`, `ECS-8`).
- Saving an annotation on a procedural prop persists to `world.annotations.json` and resolves exact `ChunkCoord`, world position, and `Lineage` across restarts (`DIR-4`, `WORLD-5`).
- Floating a crate `0.25 m` above the floor produces a `FloatingProp` lint in `audit_region` citing `EntityId`, gap, and source `.ron` (`AGT-8`).
- Saving a clip to `tapes/repro.tape.ron`, editing `game_logic`, and running `replay_tape` deterministically replays inputs against the new code (`DIR-5`, `AGT-12`).
