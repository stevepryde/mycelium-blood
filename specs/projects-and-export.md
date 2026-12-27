# Projects and Export

How a Blood game workspace is structured, how the automated asset daemon prepares GPU/physics-ready content, and how `myce` builds standalone distributions (`D-10`, `D-25`, `D-27`, `D-28`).

## Game Repository Layout

One Git repository holds one game (`D-27`). `myce new <name>` scaffolds a self-contained Blood `0.0.22` workspace that compiles, opens a 3D window, and serves MCP with zero manual edits.

```text
my-game/
  workspace.blood             # Pins Blood 0.0.22; members: ["pkg/*", "shells/*"]
  package.lock                # Committed; pins exact mycelium-blood & sgl-blood revisions
  engine.ron                  # Project manifest: title, mcp_port, chunk_size, tick_hz, roles, input actions
  .mcp.json                   # MCP server URL (`http://127.0.0.1:<mcp_port>/mcp`)
  world.annotations.json      # Tracked Director notes, rules & instructions (excluded from exports)
  AGENTS.md                   # Concise agent guide with refreshable Mycelium section
  CLAUDE.md                   # `@AGENTS.md`
  pkg/
    game_logic/               # Pure Blood (caps: [], no ffi): components, systems, procgen, probes
      package.blood           # Depends only on mycelium.api, sgl.core, sgl.physics, math (ARCH-2)
      src/game.blood
    game_logic_hot/           # Auto-managed thin cdylib export wrapper compiled only by `myce dev` (HOT-1)
  shells/
    client/                   # Native release binary using mycelium.host
    client_dev/               # Native Director and hot reload using mycelium.host_dev
    client_web/               # Wasm client, browser exports and state.c
    server/                   # Headless server binary importing mycelium.engine (zero GPU/FFI)
    dev/                      # Thin binary invoking pinned mycelium.dev main()
  world/                      # Instant (0–5 ms) hot-reloaded RON data
    prefabs/                  # `*.prefab.ron` entity templates
    regions/                  # `*.region.ron` spatial stamps, splines, and procgen modifiers
    tuning/                   # `*.ron` balance tables & @tune configs
  shaders/                    # `*.wgsl` validated sgl.r3d surface and HDR effect shaders
  assets/                     # Author/generator drop-zone: *.glb, *.png, *.hdr, *.wav, *.ttf, LICENSES.ron
  tapes/                      # `*.tape.ron` deterministic input + state-digest regression replays
```

## `myce` CLI Commands

- **PROJ-1 — Version-Pinned Dev Host Delegation.** Running `myce dev` (or bare `myce`) inside a game repo builds and executes `shells/dev` so the MCP server, asset compiler, and `LogicVTable` ABI always match the exact `mycelium-blood` revision pinned in `package.lock`.
- **PROJ-2 — Non-Interactive Agent & CI Subcommands.**
  - `myce new <dir> [--engine <url|path>] [--port <n>] [--2d]` scaffolds a complete Blood workspace copying the engine's pinned `sgl-blood` revision.
  - `myce init [dir]` initializes or refreshes the marked Mycelium section in `AGENTS.md`, `.mcp.json`, `CLAUDE.md`, and `.gitignore` idempotently while preserving user files.
  - `myce dev [--web | --host-only] [--headless] [--port <n>] [--no-open]` starts or reuses the checkout's background `mycelium.dev` supervisor and game process. The native game normally opens a resizable window. `--headless` or `MYCELIUM_HEADLESS=1` renders to an offscreen texture on the same GPU. The dev client connects to the control WebSocket, runs the Director tools and hot reload, and services both experiment lanes. `--host-only` runs the supervisor without starting a game.
  - `myce status` and `myce stop` inspect or stop only this checkout's supervised session without invoking a rebuild.
  - `myce check` runs `blood check` + `blood lint`, validates `game_logic` dependency boundaries (`ARCH-2`), parses all `.ron` files against registered schemas, and validates `.wgsl` shaders.
  - `myce test [filter]` runs `blood test` + replays all `tapes/*.tape.ron` digest checks headlessly.
  - `myce audit [--region <slug> | --chunks <min..max>]` runs spatial QA. In headless CI it validates compiled assets, shaders, material references and render budgets without a GPU. With a reachable local dev session it also requests `audit_region` over loopback MCP for live upload status and available GPU timing. `render_health` identifies the source and leaves unavailable telemetry null. Spatial, asset, budget or upload errors exit non-zero.
  - `myce export <native | macos-app | web | server>`.

## Automated Asset Ingestion Daemon (`D-28`)

`mycelium.dev` (and `myce check` / `myce export`) compiles raw assets in `assets/` into content-addressed cached runtime artifacts under `.mycelium/cache/assets/` (Git-ignored) and hot-swaps them into live processes:

- **PROJ-3 — 3D Models (`.glb` / `.gltf`).** Validates `sgl.r3d` budgets, finite transforms/UVs, 4-bone skinning weights, and green-up OpenGL normal maps (warning or auto-flipping when flagged DirectX); generates `mikktspace` tangents where absent; builds LODs and extracts per-chunk `sgl.physics` collision geometry.
- **PROJ-4 — Textures & Environments (`.png`, `.ktx2`, `.hdr`).** Validates sRGB vs. linear Non-Color channels by slot, encodes/validates KTX2 mips, and precomputes PMREM environment maps.
- **PROJ-5 — Audio & Fonts (`.wav`, `.ttf`).** Validates audio sample rates/channels and font glyph tables (`font` package); malformed assets report diagnostics and preserve the last valid cached asset.

## Native GPU host

`mycelium.host` owns the SGL window or headless device, timing queries, input and frame submission. `mycelium.host_dev` adds a `DevSession`, the Director HUD and the control connection. The render thread services worker captures using the same device. GPU timings are sampled at startup, after resize and content changes, and on tool activity. The latest completed sample is reported by `audit_region`.

For native builds, `myce` and the supervisor use `BLOOD_CC` when set. Otherwise they look for `SGL_CC`, `$SGL_BLOOD_DIR/scripts/sgl-cc`, a sibling `sgl-blood/scripts/sgl-cc` up the project tree, then `$HOME/projects/sgl-blood/scripts/sgl-cc`. Use the SGL checkout matching the game lock. SGL selects Metal 3, Vulkan or D3D12 for the platform. Web and server exports read the game manifest from the server shell and do not link the native GPU host.

## Release Bundle & Export Targets

- **PROJ-6 — Packed `game.bundle`.** Export packs compiled runtime assets, validated `world/**/*.ron`, and `shaders/**/*.wgsl` into a single indexed, 64-byte-aligned binary archive `game.bundle` (omitting `tapes/`, raw intermediate sources, `world.annotations.json`, and dev metadata), using validated self-contained glTF and PNG payloads for the SGL client decoders and supporting zero-copy `mmap_ro_os` reads on native and fetch/range reads on `wasm32`.
- **PROJ-7 — Four First-Class Export Targets.** `myce export <target>` builds into `export/<target>/` with `game_logic` statically linked (`D-3`) and zero dev packages (`ARCH-7`):
  - `native`: `export/native/<game>` (`shells/client`, `--release --opt 3 --lto thin`) + `game.bundle` + `THIRD_PARTY_NOTICES.txt`.
  - `macos-app`: `export/macos-app/<Title>.app/` with binary in `Contents/MacOS/`, `game.bundle` and `THIRD_PARTY_NOTICES.txt` in `Contents/Resources/`, `Info.plist`, optional `icon.icns`, clean for `codesign --verify --deep --strict`.
  - `web`: `export/web/` (`shells/client_web`, `index.html`, `_headers`, WebGPU/JS glue from `sgl-blood`, `--target wasm32-unknown-unknown --emit cdylib --opt s --lto thin` `.wasm`, `game.bundle`, `THIRD_PARTY_NOTICES.txt`), supporting `?connect=<host:port|ws-url>` and `?name=<player>`.
  - `server`: `export/server/<game>-server` (`shells/server`, headless `mycelium.engine`, zero GPU/FFI) + server-subset `game.bundle` + `THIRD_PARTY_NOTICES.txt`.
  - The starter verifies the bundle index and payload hashes, registers game systems and loads prefabs and region stamps before ticking. Native clients and servers support `--bundle <path>`, `--ticks <n>` and `--max-ticks <n>`. Without an override they search beside the executable, in the app's Resources directory, then the working directory. The native client uses the title and canvas size in `engine.ron` and accepts `--width`, `--height`, `--connect <host:port|ws-url>` and `--name <player>`. A tick limit selects deterministic headless rendering. Without a limit, `--headless` or `MYCELIUM_HEADLESS=1` also selects offscreen rendering. The server listens on `--port <p>` (default 0), prints its bound port and handles SIGINT and SIGTERM.
  - Browser hosts call the `mycelium_` functions `alloc`, `free`, `init`, `input`, `step`, `render_frame`, `net_recv` and `net_poll`. The client holds one session per Wasm instance. It presents RGBA frames through WebGPU or a 2D canvas. The starter's `mycelium_connect` supplies the player name for the SGL handshake on `/game/ws` with subprotocol `mycelium.v2`. The browser calls `mycelium_shutdown` on teardown.
  - POSIX exports stage in `export/.releases/<target>-<pid>-<nonce>` and replace the public relative symlink with one rename. A legacy directory is moved aside once and restored if installation fails. Retiring the replaced version is best effort after publication.
- **PROJ-8 — Automated Licence Notice Compliance.** Every export generates `THIRD_PARTY_NOTICES.txt` combining `sgl-blood`'s notices, locked package licences, and attributions in `assets/LICENSES.ron`. Export fails when a locked package has no resolvable licence.

## Acceptance

- `myce new demo && cd demo && myce check && myce test` passes out of the box with zero warnings.
- Dropping a `.glb` into `assets/props/` during `myce dev` compiles and hot-swaps live instances without restarting the window (`PROJ-3`).
- `myce export native | macos-app | web | server` each produce self-contained artifacts with zero dev packages, zero open control ports, and complete `THIRD_PARTY_NOTICES.txt` (`PROJ-6`..`PROJ-8`).
