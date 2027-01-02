# Game agent reference · Mycelium for Blood

Use the engine checkout matching the game. Paths below are relative to the **game root** unless labelled engine.

| Task | Read |
| --- | --- |
| Create a project, attach, work through instructions and close a session | [Mycelium skill](../skills/mycelium/SKILL.md) |
| Define rows, tuners, events, systems, probes or generators | [Gameplay API and compiled example](gameplay-api.md) |
| Edit configuration, prefabs, regions, assets, shaders or releases | [World and content](world-and-content.md) |
| Find a pin, inspect a frame, test a fork or save a tape | [MCP and Director Mode](mcp-and-director.md) |
| Change the engine itself | [Engine instructions](../AGENTS.md) and [specifications](../specs/README.md) |

## Bootstrap

From the engine root with Blood 0.0.30, build a CLI you can invoke from a game. `blood run` also works for one-off commands in the engine checkout.

```sh
blood run myce.main -- help
mkdir -p out
blood build myce.main -o out/myce
export PATH="$PWD/out:$PATH"
myce new ../orchard --engine "$PWD"
cd ../orchard
myce gen --check
myce dev
myce status
myce tools
myce call list_processes
```

For native GPU builds (including headless), web builds and custom shaders, point `SGL_BLOOD_DIR` at a Git checkout of `sgl-blood` containing the locked commit, or set `BLOOD_CC` to its `scripts/sgl-cc`. Fetch missing commits there with `git fetch origin main`. Mycelium extracts the pinned tools under `out/game-tools/` in that checkout without switching branches.

Follow the [pinned SGL setup](https://github.com/stevepryde/sgl-blood/blob/699746dc56dba4609f6b9a9ba34836390db88656/docs/getting-started.md#2-slang-shaders) for platform tools and Slang 2026.24.2. Keep the complete SDK at `$SGL_BLOOD_DIR/.local/slang` or set `SGL_SLANG_ROOT` to its absolute path. The asset importer uses the SDK to compile [custom callbacks](gameplay-api.md#water-shaders-and-procedural-models) for both native and web.

Use `myce dev` from the game to attach and launch standalone. Read the reported URL, especially after a port override.

Run `myce new <dir> --showcase` or `myce init --showcase` for the [playable courtyard](../examples/showcase/README.md). Use the engine root or pass `--engine <checkout>`.

## CLI

```text
myce new <dir> [--engine <url|path>] [--port <n>] [--2d | --showcase]
myce init [dir] [--engine <url|path>] [--port <n>] [--2d | --showcase]
myce [dev] [--web | --host-only] [--headless] [--port <n>] [--no-open]
myce status
myce tools [name]
myce call <name> [arguments-json]
myce stop
myce gen [--check]
myce check
myce test [filter]
myce bench [filter] [--samples <n>] [--save <path>] [--compare <ref>]
myce audit [--region <slug> | --chunks <x,y,z..x,y,z>]
myce export <native|macos-app|server> [--pgo <profdata>]
myce export web
myce help
```

- **Create.** `new` requires a missing or empty directory. `init` defaults to the current directory. With an existing `engine.ron` it refreshes integrations only and rejects creation options. `--2d` changes the sample pose. A local engine path copies runtime sources and a filtered lock. A URL resolves `main` once, pins every engine dependency to that commit and writes `package.lock`. Omit `--engine` for the current engine at its root or the default Git URL elsewhere.
- **Run.** Bare `myce` means `dev`. It reuses the project host and a running role when available. `--web` selects the browser role, `--no-open` suppresses browser launch, `--host-only` starts supervision without a game and `--headless` requests a windowless native game. `--port` selects the MCP listener (1–65535, default 7801). `status` prints session PID and endpoint. `stop` requests host shutdown. Inspect `.mycelium/dev.log` for startup failures.
- **Discover.** `myce tools` lists the active host's commands and descriptions. `myce tools observe_view` prints the full live schema. `myce call build_status` or `myce call read_logs '{"process":"standalone","tail":10}'` returns the MCP result as JSON, including any image blocks. Both commands authenticate the session for this checkout, skip generation and fail if the host is absent. Use the [Director guide](mcp-and-director.md) for the tools' behavior.
- **Generate.** `gen` updates bindings. `gen --check` fails on missing or stale generated output without writing it. `dev`, `check`, `test`, `bench`, `audit` and `export` generate first.
- **Verify.** `check` covers configuration, world and tape data, assets, package boundaries, Blood checks and lint, and prefab loading. `test` runs Blood tests and replays matching tapes. A filter passes to Blood `-k` and matches tape filenames or names. `audit` selects affected region chunks or an inclusive box of at most 512 chunks, e.g. `myce audit --chunks -1,0,-1..1,0,1`. Use `audit_region` for a running simulation.
- **Measure.** Run `myce bench` for game benchmarks or `blood bench` in the engine checkout for the engine suite. See [Performance and budgets](gameplay-api.md#performance-and-budgets) for comparisons, profiling and PGO.
- **Export.** Choose one [release target](world-and-content.md). `help`, `-h` and `--help` print the [command grammar](../pkg/myce/src/main.blood).

## Navigate and debug

From the game root, use `blood map --sig 'game_logic.*'` to inspect signatures and `blood show --callers game_logic.tick_actor` to trace calls to the starter system. Substitute the symbol you are editing.

Use `blood --json check` for structured diagnostics, `blood test --skip-tag slow` for a fast test loop, and `blood test --failed` to rerun failures from the last Blood test run. Run `myce check` and `myce test` for project checks and tape replay.

## Generated layout

| Path | Owner and use |
| --- | --- |
| `workspace.blood`, `package.lock` | Workspace members, grants and pinned dependency lock written in both local and Git modes. |
| `engine.ron` | Simulation, input, presentation and role settings. |
| `.agents/skills/mycelium/SKILL.md`, `.mcp.json`, `AGENTS.md`, `CLAUDE.md`, `.gitignore` | Managed integrations. Keep project guidance outside the `myce:begin` / `myce:end` block. |
| `world.annotations.json` | Shared Director notes, rules and instructions. |
| `pkg/game_logic/package.blood`, `pkg/game_logic/src/game.blood` | Game dependencies and authored Blood. Local snapshots also include engine runtime packages under `pkg/`. |
| `pkg/game_logic/src/generated_manifest.blood`, `pkg/game_logic_hot/` | Generated registrations, codecs and hot adapter. |
| `shells/client/`, `shells/client_dev/` | Native release and development clients. |
| `shells/client_web/`, `shells/client_web_dev/` | Browser release and development clients. Only development links the Director. |
| `shells/server/`, `shells/dev/` | Multiplayer server and project-pinned dev host. |
| `world/prefabs/sample.prefab.ron`, `world/regions/start.region.ron`, `world/tuning/` | Entity templates, stamps and tuner overrides. |
| `assets/`, `shaders/`, `tapes/` | Source media, Slang and regression recordings. |

## Game-owned renderers

Choose the renderer once in the game's shared client package. Mycelium can own scene extraction and retained assets while a game composes SGL stages. The default renderer remains available for projects that select it.

1. Share a factory taking the GPU context, config and simulation role. Construct `mycelium.client.Session.with_simulation_custom` and pass the same factory to `mycelium.client_dev.DevSession.with_client`. Use the supplied intermediate format for the Director HUD. Keep the game renderer alive for the lifetime of the GPU. Use `RenderBridge.new_custom` for scene resets and offscreen capture.
2. Give the same drawing callback to `Session.present_frame_with` and `DevSession.step_with_renderer`. Handle all three custom phases. Compile on a disposable encoder for `Plan`, return pipeline counts and discard the plan. For `Draw`, record one frame. For `Discard`, roll back that draw immediately because HUD encoding failed. A rendered frame must settle exactly once with `settle_frame_with`, after the host reports submission or discard. Director and history use the same callback.
3. For picking honor `capture_source_id`, full resolution and the unjittered lens. Supply matching ID, normal and depth attachments via `RenderBridge.set_pick_targets` after a successful draw. Capture with `render_prepared_with` using the same pipeline. Borrow and return host timing with `take_timing`. Verify actual pixels, picking and submission after a reload.
4. For live reflections, honor `CustomRenderFrame.probe` on the primary draw. Encode the requested ID and pace through `sgl.r3d.LiveProbeStage.refresh` using the camera's existing stages. Return the step in `FrameStats.probe_refresh` and the camera work from `sgl.r3d.raster_stages_counters`. Settle the probe stage with the camera before finishing the local shadow pool. On scene replacement reset scene-local lighting and probe state. The bridge schedules the next step after submission and skips history previews.

## Updating an existing game

Use the [Mycelium skill](../skills/mycelium/SKILL.md) to reconcile an existing project's roles, custom shells and guidance. From its root, `myce init` installs or refreshes the project skill and the link in `AGENTS.md`. Keep local guidance outside the marked sections. The game skill is bundled in the CLI so agents also find it in Git-based games with no engine checkout nearby.

This engine uses Blood 0.0.30, logic ABI 6 and gameplay protocol 4. ABI 6 adds system snapshots, lazy column reads and ordered write batches with validation faults. Blood 0.0.30 keeps `blood.hot_state_abi` v15 and `blood.hot_box_tag` v3 (unchanged from 0.0.29), so rebuild `--export-rt` hosts and `--dylib`/`cdylib` plugins together. Static compiler identity is `"Blood 0.0.30/abi-6"`. Regenerate with `myce gen` and update shell callbacks to bind the spatial service. Rebuild clients, server and hot modules together. To update an older scaffold, create a fresh sibling project with the same template and dependency mode. Use its workspace entries, matching engine and SGL revisions, shell packages and hot adapter as the reference. Keep game-specific callbacks and content. For a local snapshot, refresh the engine packages too.

For a Git dependency, grant each shared transitive package once in `workspace.blood` and refresh both web shells. The shells own the raw audio buffer. Run `blood pkg lock` to resolve the new package graph and commit the lock. Migrate fixed gameplay buffers to [typed component access](gameplay-api.md#typed-component-access) so future layout changes need no manual edits. Custom low-level codecs must account for the changed layouts of `Mover3d`, `BonePose3d`, `AnimationState3d` and `Ocean3d`. Update [animation layers](gameplay-api.md#layered-animation) in prefabs and gameplay. Recheck recorded actions before replacing old state digests, since the new rows change them.

Rebuild `myce` from the matching checkout. Run `myce gen` and `myce check` in the game root. `myce gen` refreshes typed helpers, registration and the hot adapter. Rename any hand-written methods that collide with generated names before regenerating. `myce init` refreshes editor and agent integrations. Neither command replaces custom shells.

## Local multiplayer

For a supervised client, start the exported server first, then `myce dev --host-only` and `start_process` with `{"role":"client","name":"client_one"}`. To launch the server role through the host instead, first run `myce export server` and include `"--bundle","export/server/game.bundle"` in the server role’s `args` alongside its port. Select each process explicitly. The process name identifies a supervised instance. Player names go in shell arguments.

For a supervised browser, set the `web` role’s `args` in `engine.ron` to `["--connect","127.0.0.1:8801","--name","Ada"]` before starting the host. Run `myce dev --web`. The supervisor includes the address and the player name in the [Director launch URL](mcp-and-director.md#browser-director). Open it unchanged. An empty argument list starts local play.

For exported builds, run the server executable with `--port 8801` and the native client with `--connect 127.0.0.1:8801 --name Ada`. Append `?connect=127.0.0.1:8801&name=Ada` to the served web URL (merge with existing query parameters). `?name=` alone sets the name parameter without requesting a connection. The web client accepts `ws://` or `wss://` addresses. Game traffic uses a separate port from MCP.

## Working rules

- Read `list_annotations` before editing, or `world.annotations.json` offline. Preserve human text, anchors, revisions and unrelated instructions.
- Use `fork_world` before experiments. Pass its `fork_id` as `target` throughout and call `dispose_fork` even on failure. Save lasting changes in Blood, RON or Slang.
- Keep `pkg/game_logic` pure (`caps: []`, no FFI). Use host-owned Pod rows with `SymbolId`, `AssetId`, `BlobId` or `SliceId` handles. Never retain borrowed host storage across callbacks.
- Keep simulation deterministic and chunk-local. Reuse buffers and pools. Warm ticks and frames must allocate zero heap memory and create zero GPU resources.
