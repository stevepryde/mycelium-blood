# Mycelium game guide

[Project setup](../skills/mycelium/SKILL.md) · [Gameplay](gameplay-api.md) · [World and content](world-and-content.md) · [Director](mcp-and-director.md) · [Performance](performance.md) · [Engine](../AGENTS.md)

## Bootstrap

Build in the matching engine checkout. Run game commands from the game root.

```sh
mkdir -p out
blood build myce.main -o out/myce
export PATH="$PWD/out:$PATH"
myce new ../orchard --engine "$PWD"
cd ../orchard
myce dev
```

An engine path copies a snapshot. Use a Git URL for published pins. Add `--showcase` for the [courtyard](../examples/showcase/README.md).

For GPU, web and shader builds, point `SGL_BLOOD_DIR` at a checkout containing the locked commit or set `BLOOD_CC` to its `scripts/sgl-cc`. Follow SGL’s `docs/getting-started.md`. Install Slang in `$SGL_BLOOD_DIR/.local/slang` or set `SGL_SLANG_ROOT`.

## CLI

Use `myce help` for flags. Check `.mycelium/dev.log` for startup errors.

- Attach with `myce status`. Launch with `myce dev` (optional `--web` or `--host-only`). Inspect schemas with `myce tools [name]`. Try `myce call build_status`.
- `myce gen --check` reports stale bindings. Development, checks, tests, benchmarks, audits and exports regenerate automatically.
- Run `myce check`, `myce test [filter]` (includes tapes), `myce audit --region <slug>` and `myce bench [filter]` as needed.
- Use `myce export <native|macos-app|server|web>` for [releases](world-and-content.md).

## Navigate and debug

Inspect signatures with `blood map --sig 'game_logic.*'`, callers with `blood show --callers <symbol>` and failures with `blood test --failed`.

## Generated layout

Edit `pkg/game_logic`, `world/`, `assets/` and `shaders/`. Keep generated registrations and hot adapters separate. Configure `shells/` roles in `engine.ron`. Only dev clients link Director.

## Game-owned renderers

1. Share one factory across `Session.with_simulation_custom` and `DevSession.with_client`. Respect the Director HUD format. Keep the renderer for the GPU lifetime. Use `RenderBridge.new_custom` on reset and capture.
2. Share the callback across `Session.present_frame_with` and `DevSession.step_with_renderer`. For `Plan`, compile on a disposable encoder, return counts and discard. Record once for `Draw`. Roll back immediately on `Discard` after HUD failure. Call `settle_frame_with` exactly once per rendered frame after submission or discard.
3. Honor `capture_source_id`, full resolution and the unjittered lens. Supply ID, normal and depth via `RenderBridge.set_pick_targets` after drawing. Capture with `render_prepared_with`. Return borrowed timing via `take_timing`.
4. On primary draws pass `CustomRenderFrame.probe` ID and pace to `sgl.r3d.LiveProbeStage.refresh`. Report `FrameStats.probe_refresh` and `sgl.r3d.raster_stages_counters`. Settle probes with the camera before finishing local shadows. Reset lighting and probes on scene replacement.

Compare pixels, picking and [frame costs](performance.md) across dev, capture and release after reload and reset.

## Updating an existing game

Run the rebuilt CLI’s `myce init` to refresh managed blocks. Keep local guidance outside markers. Compare a matching starter before adapting custom shells. Refresh snapshots or update Git pins and grants with `blood pkg lock`. Rebuild hosts and plugins together after ABI changes. Run `myce gen`, `myce check` and `myce test`. Verify actions before replacing tape digests.

## Local multiplayer

- Export with `myce export server`. Start with `--port 8801`. For a supervised server include `--bundle export/server/game.bundle` in role arguments.
- Use `myce dev --host-only` then `start_process` with `{"role":"client","name":"client_one"}`. Select processes explicitly.
- Pass `--connect 127.0.0.1:8801 --name Ada` to native clients or the web role before `myce dev --web`. Preserve the [Director URL](director.md#browser-director). For exported web append `?connect=127.0.0.1:8801&name=Ada`.

## Working rules

Read annotations before editing. Preserve human submissions. Experiment on forks and dispose them. Keep logic deterministic, chunk-local and capability-free. Store values and host handles. Never retain borrows across callbacks.
