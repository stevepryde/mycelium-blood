# Projects and Export

How a Blood game workspace is structured, how the automated asset daemon prepares GPU/physics-ready content, and how `myce` builds standalone distributions (`D-10`, `D-25`, `D-27`, `D-28`).

## Game Repository Layout

One Git repository holds one game (`D-27`). `myce new <name>` scaffolds a self-contained Blood `0.0.30` workspace that compiles, opens a 3D window, and serves MCP with zero manual edits.

```text
my-game/
  workspace.blood             # Pins Blood 0.0.30; members: ["pkg/*", "shells/*"]
  package.lock                # Committed; pins exact mycelium-blood & sgl-blood revisions
  engine.ron                  # Project manifest: title, mcp_port, chunk_size, tick_hz, roles, input actions
  .mcp.json                   # MCP server URL (`http://127.0.0.1:<mcp_port>/mcp`)
  world.annotations.json      # Tracked Director notes, rules & instructions (excluded from exports)
  .agents/skills/mycelium/SKILL.md  # Project development and upgrade workflow
  AGENTS.md                   # Concise agent guide with refreshable Mycelium section
  CLAUDE.md                   # `@AGENTS.md`
  pkg/
    game_logic/               # Pure Blood (caps: [], no ffi): components, systems, procgen, probes
      package.blood           # Depends only on mycelium.api, mycelium.schema, sgl.core, sgl.physics, math (ARCH-2)
      src/game.blood          # Annotated declarations and pure gameplay
      src/generated_manifest.blood  # Produced by myce gen
    game_logic_hot/           # Auto-managed thin cdylib export wrapper compiled only by `myce dev` (HOT-1)
  shells/
    client/                   # Native release binary using mycelium.host
    client_dev/               # Native Director and hot reload using mycelium.host_dev
    client_web/               # Release Wasm client and state.c
    client_web_dev/           # Development Wasm client, Director and state.c
    server/                   # Headless server binary importing mycelium.engine (zero GPU/FFI)
    dev/                      # Thin binary invoking pinned mycelium.dev.run_dev_shell()
  world/                      # Instant (0–5 ms) hot-reloaded RON data
    prefabs/                  # `*.prefab.ron` entity templates
    regions/                  # `*.region.ron` spatial stamps, splines, and procgen modifiers
    tuning/                   # `*.ron` balance tables & @tune configs
  shaders/                    # `*.slang` Slang callbacks compiled for native and web
  assets/                     # Author/generator drop-zone: models, material kits, textures, audio, fonts and LICENSES.ron
  tapes/                      # `*.tape.ron` deterministic input + state-digest regression replays
```

## `myce` CLI Commands

- **PROJ-1 — Version-Pinned Dev Host Delegation.** Running `myce dev` (or bare `myce`) inside a game repo builds and executes `shells/dev` so the MCP server, asset compiler, and `LogicVTable` ABI always match the exact `mycelium-blood` revision pinned in `package.lock`.
- **PROJ-2 — Non-Interactive Agent & CI Subcommands.**
  - `myce new <dir> [--engine <url|path>] [--port <n>] [--2d | --showcase]` scaffolds a complete Blood workspace copying the engine's pinned `sgl-blood` revision. Git projects resolve the engine’s `main` once at creation, pin every engine package to that commit and run `blood pkg lock` before reporting success. They grant each transitive target once and declare direct permissions on package edges. Local projects copy the filtered runtime lock. `myce check` checks the full workspace and omits engine snapshots from game lint targets. Keep raw browser audio output in the game’s local Wasm shells. The installed `mycelium.web` package mixes into a borrowed stereo slice.
  - `myce init [dir] [--2d | --showcase]` initializes or refreshes the marked workflow in `.agents/skills/mycelium/SKILL.md`, the project link in `AGENTS.md`, `.mcp.json`, `CLAUDE.md`, and `.gitignore` idempotently while preserving user files.
  - `myce dev [--web | --host-only] [--headless] [--port <n>] [--no-open]` starts or reuses the checkout's background `mycelium.dev` supervisor and game process. The native game normally opens a resizable window. `--headless` or `MYCELIUM_HEADLESS=1` renders to an offscreen texture on the same GPU. The dev client connects to the control WebSocket, runs the Director tools and hot reload, and services both experiment lanes. `--host-only` runs the supervisor without starting a game.
  - `myce status` and `myce stop` inspect or stop only this checkout's supervised session without invoking a rebuild.
  - `myce gen` uses `mycelium.codegen` (`D-58`) to scan [game declarations](ecs-and-hot-reload.md#game-declarations-and-generated-registration) and updates the manifest, typed component access, tuner reads, event emitters, row codecs, static dispatch and native hot bridge. It replaces only changed files by atomic rename. `myce gen --check` exits nonzero for missing or stale output without writing. With no directives, manual projects keep their registration and bridge. If either the manifest or the hot adapter still carries the generator header, removing the final directive generates an empty registration.
  - `--showcase` installs the authored Lantern Court content from `examples/showcase/` and generates its GLB and WAV assets at creation time.
  - `myce new` includes generated files. Generation runs before `dev`, `check`, `test`, `bench`, `audit` and `export`, and before live native and browser builds. Generation errors appear in build diagnostics and preserve the active generation. The hot package alone uses the task scheduler and native shim for these callbacks. Release targets use the pure `game_logic` package.
  - `myce check` runs `blood check` + `blood lint`, validates `game_logic` dependency boundaries (`ARCH-2`), parses all `.ron` files against registered schemas, and validates `.slang` shaders.
  - `myce test [filter]` runs `blood test` + replays matching `tapes/*.tape.ron` digest checks through `server.main --replay-tapes` without GPU tooling. The server shell mounts the headless bundle and restores any project-relative JSON checkpoint before the recorded inputs.
  - `myce bench [filter] [--samples <n>] [--save <path>] [--compare <ref>]` creates a missing lock and runs `blood bench` in the game root. The optional filter maps to `-k`. Samples must be positive. Local engine snapshots exclude both `*_tests.blood` and `*_bench.blood`.
  - `myce audit [--region <slug> | --chunks <min..max>]` runs spatial QA. In headless CI it validates compiled assets, shaders, material references and render budgets without a GPU. With a reachable local dev session it also requests `audit_region` over loopback MCP for live upload status and available GPU timing. `render_health` identifies the source and leaves unavailable telemetry null. Spatial, asset, budget or upload errors exit non-zero.
  - `myce export <native | macos-app | server> [--pgo <profdata>]` or `myce export web`.

## Automated Asset Ingestion Daemon (`D-28`)

`mycelium.build` (`D-58`) compiles raw assets in `assets/` into content-addressed cached runtime artifacts under `.mycelium/cache/assets/` (Git-ignored) for checks, exports and live reload by `mycelium.dev`.

- **PROJ-3 — 3D models.** Import GLB and glTF with local or embedded buffers and images. Check geometry and skinning budgets, finite values and indices. Track external dependencies and publish a self-contained runtime model. Convert DirectX normal slots to green-up without changing the image seen by color slots. Preserve the previous runtime payload when an input is incomplete or invalid.
- **PROJ-4 — Textures and environments.** Compile PNG and JPEG to mipmapped KTX2. Infer color space from the slot, keep data maps linear, and validate authored KTX2 and Radiance HDR payloads. Keep the authored path as the runtime key. See [material kits](../docs/world-and-content.md#material-kits) for map discovery, channel conventions, overrides and fallbacks.
- **PROJ-5 — Audio and fonts.** Validate mono and stereo WAV samples and TTF or OTF font tables. Decode MP3 and Ogg with FFmpeg at import time. Store validated PCM WAV in the cache and bundle so desktop and web use the same SGL playback path. Import errors preserve the previous published asset and appear in the build diagnostics.

## Native GPU host

`mycelium.host` owns the SGL window or headless device, timing queries, input and frame submission. `mycelium.host_dev` adds a `DevSession`, the Director HUD and the control connection. The render thread services worker captures using the same device. GPU timings are sampled at startup, after resize and content changes, and on tool activity. The latest completed sample is reported by `audit_region`.

For native builds, `myce` and the supervisor use `BLOOD_CC` when set. Otherwise they look for `SGL_CC`, `$SGL_BLOOD_DIR/scripts/sgl-cc`, a sibling `sgl-blood/scripts/sgl-cc` up the project tree, then `$HOME/projects/sgl-blood/scripts/sgl-cc`. The SGL checkout must contain the locked commit. Use its Git archive under `out/game-tools/<revision>` to run the matching compiler and host tools without changing branches. Set `SGL_SLANG_ROOT` to select an SDK outside the checkout’s `.local/slang` directory. SGL selects Metal 3, Vulkan or D3D12 for the platform. Web and server exports read the game manifest from the server shell and do not link the native GPU host.

## Browser host and development builds

Development and release builds use the locked SGL tools to stage `r2d.shaders.gz`, `r3d.shaders.gz`, `display.shaders.gz`, `ao.shaders.gz`, `sky.shaders.gz`, `shadows.shaders.gz`, `vfx.shaders.gz`, `fidelity.shaders.gz` and `post_fx.shaders.gz` beside the browser module. Serve the compressed bytes without `Content-Encoding: gzip`. The adapter decompresses each pack before GPU initialization. Custom shaders come from `game.bundle` with reflection and generated WGSL (`D-48`). Publication requires exported memory and the browser functions, and permits only imports provided by the locked adapter and shell.

The generated `shells/client_web` (release) and `shells/client_web_dev` (development) share the Wasm game callbacks. Only the development shell links the Director, keeps standalone history and exposes the camera, selection, replay, tuning and scene diagnostics. Each instance owns a `mycelium.web.Session`. `mycelium_init` verifies the `MYCEBNDL` archive, installs the manifest, admits region stamps and prefabs, and mounts assets, tuning and shaders. The client reads simulation settings and action bindings from `engine.ron`. Camera, environment and lights use the same ECS extraction and defaults as the native client.

`mycelium-web.mjs` bundles the locked SGL GPU, input and network adapters. It lends the WebGPU device and queue to `mycelium_init_gpu`. A `mycelium.client.GpuPresenter` borrows the active simulation and the same `ClientMedia` used by Canvas 2D (`D-57`). It encodes the 3D scene and 2D overlay into a borrowed encoder and canvas view. The host submits a rendered frame (0) and calls `mycelium_settle_gpu`, reporting whether submission succeeded. Discard loading (1) and occluded (2) encoders without settlement. When `mycelium_is_loading` is set, run the scene plan inside SGL’s `compilePipelines` callback. Present the progress overlay with a fresh encoder through `mycelium_draw_loading`. Wait for pipeline completion before requesting the next frame. Standalone play excludes compile time from its clock. Online clients keep elapsed time so prediction and polling continue through preparation. A negative result signals an error. The module loads generated WGSL for WebGPU, samples standard browser gamepads, handles keyboard, pointer, focus and pixel-size changes, and mixes 48 kHz stereo PCM for Web Audio after a gesture. If WebGPU setup fails, Canvas 2D presents the software frames from `mycelium_step` and `mycelium_render_frame`. Both modes use `mycelium_connect`, `mycelium_net_recv` and `mycelium_net_poll` for `mycelium.v2` on `/game/ws`. Page teardown calls `mycelium_shutdown` and releases host loans.

The starter uses the same movement function on the server and during client prediction and replay. In the absence of an authored camera, mesh or sprite, WebGPU shows the starter actor or replicated player as a screen-space sprite. Both renderers clear held input on focus or visibility loss, pause at zero canvas size and stop on connection rejection or disconnection. A terminal network error returns -1 from `mycelium_step` in JavaScript or -2 from `mycelium_render_gpu`. A WebGPU device error ends the session. Throwing driver calls are reported after returning the Wasm owner and discarding any encoded frame.

`myce dev --web` builds `blood build client_web_dev --dev --target wasm32-unknown-unknown --emit cdylib`, packs the game and publishes a complete generation under `.mycelium/web/<role>/` by atomic link replacement. The loopback server serves the page, module, Wasm, shader packs and bundle with COOP `same-origin`, COEP `require-corp` and caching disabled. `--no-open` prints the launch URL without opening a tab. Keep the URL private. A browser role can supply `--connect` and `--name` in its `engine.ron` argument list. The supervisor encodes each value in the launch URL as a separate query parameter. An empty argument list starts local play. Only the dev launch page receives a one-time proof on top-level navigation. The module keeps it in tab-scoped session storage for the launch URL, authenticates `browser_hello` with the process ID and proof, and answers heartbeat pings with the current tick. The [Director protocol](director-and-agent.md) governs the browser inbox and thread binding. Code and content changes rebuild active previews. Successful publication asks connected tabs to reload. A failed build leaves the previous generation available. Shutdown stops the browser session.

## Release Bundle & Export Targets

- **PROJ-6 — Packed `game.bundle`.** Pack validated world RON, compiled runtime assets and shader artifacts into a 64-byte-aligned indexed archive. Omit tapes, annotations, authoring intermediates and dev metadata. Native and browser clients use the same self-contained models, KTX2 raster payloads and decoded audio under their original asset keys. The server omits presentation data and skips shader compilation, including when the asset cache is empty. On native, browser and server mounts, resolve direct `world/tuning/*.ron` fields after world symbols. Reject ambiguous or invalid values before committing new baselines. Fresh network replicas inherit the mounted baselines and corresponding symbol IDs. Live edits stay with the edited world.
- **PROJ-7 — Four First-Class Export Targets.** `myce export <target>` builds into `export/<target>/` with `game_logic` statically linked (`D-3`) and zero dev packages (`ARCH-7`):
  - `native`: `export/native/<game>` (`shells/client`, `--release --opt 3`) + `game.bundle` + `THIRD_PARTY_NOTICES.txt`. Ship the Slang runtime and any required D3D12 compiler libraries beside the executable, with notices. Native and macOS app builds select `--lto thin` for Clang and `--lto off` for other drivers including `sgl-cc` (`D-39`).
  - `macos-app`: `export/macos-app/<Title>.app/` with binary in `Contents/MacOS/`, Slang runtime in `Contents/Frameworks/`, `game.bundle` and `THIRD_PARTY_NOTICES.txt` in `Contents/Resources/`, `Info.plist`, optional `icon.icns`, clean for `codesign --verify --deep --strict`.
  - `web`: `export/web/` (`shells/client_web`, `index.html`, `_headers`, WebGPU/JS glue and four shader packs from `sgl-blood`, `--target wasm32-unknown-unknown --emit cdylib --opt s --lto thin` `.wasm`, `game.bundle`, `THIRD_PARTY_NOTICES.txt`), supporting `?connect=<host:port|ws-url>` and `?name=<player>`.
  - `server`: `export/server/<game>-server` (`shells/server`, headless `mycelium.engine`, zero GPU/FFI) + server-subset `game.bundle` + `THIRD_PARTY_NOTICES.txt`.
  - Optional `--pgo` requires a regular LLVM profile file. Resolve relative paths from the game root and pass `--pgo use=<absolute-path>` to the release build without changing the driver or LTO selection (`D-39`). Web exports reject this flag.
  - The starter verifies the bundle index and payload hashes, registers game systems and loads prefabs and region stamps before ticking. Native clients and servers support `--bundle <path>`, `--ticks <n>` and `--max-ticks <n>`. Without an override they search beside the executable, in the app's Resources directory, then the working directory. The native client uses the title and canvas size in `engine.ron` and accepts `--width`, `--height`, `--connect <host:port|ws-url>` and `--name <player>`. A tick limit selects deterministic headless rendering. Without a limit, `--headless` or `MYCELIUM_HEADLESS=1` also selects offscreen rendering. The server listens on `--port <p>` (default 0), prints its bound port and handles SIGINT and SIGTERM.
  - POSIX exports stage in `export/.releases/<target>-<pid>-<nonce>` and replace the public relative symlink with one rename. Publication refuses any non-symlink or unmanaged link at `export/<target>` and leaves it untouched. Retiring the replaced version is best effort after publication.
- **PROJ-8 — Automated Licence Notice Compliance.** `mycelium.build` reads SGL notices from the pinned Git commit (`SGL_REV`) in the local SGL checkout, including SPIRV-Cross for Windows D3D12. It caches them with the matching tools and aborts publication if required notices are unavailable or invalid. Every export generates `THIRD_PARTY_NOTICES.txt` combining `sgl-blood`'s notices, locked package licences, and attributions in `assets/LICENSES.ron`. Export fails when a locked package has no resolvable licence.

## Acceptance

- `myce new demo && cd demo && myce check && myce test` passes out of the box with zero warnings.
- Dropping a `.glb` into `assets/props/` during `myce dev` compiles and hot-swaps live instances without restarting the window (`PROJ-3`).
- `myce export native | macos-app | web | server` each produce self-contained artifacts with zero dev packages, zero open control ports, and complete `THIRD_PARTY_NOTICES.txt` (`PROJ-6`..`PROJ-8`).
