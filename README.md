# Mycelium Engine for Blood

**Mycelium Engine** ported to [Blood](https://github.com/anomalyco/blood) — an AI-first game engine built on [SGL for Blood](https://github.com/stevepryde/sgl-blood).

AI coding agents author all gameplay Blood, RON data, procedural generators, and Slang shaders while the game runs; the human owner steers visually and spatially from inside the live game window via Director Mode (`@pin` / `@zone` spatial deixis, 60-second read-only rewind preview, and `@tune` feel sliders).

> **Working with an AI coding agent?** Point it to [`AGENTS.md`](AGENTS.md) for the workspace layout, package/spec matrix, capability boundaries, and verification commands.

---

## Core Architecture

- **100% Blood + RON + Slang** — zero embedded scripting language. Authored manifests, prefabs, regions, material kits, tuning tables, and replay tapes keep RON (`.ron`) parity with Rust [mycelium-engine](https://github.com/stevepryde/mycelium-engine) via a pure-Blood parser (`mycelium.ron`).
- **Host-owned CoW ECS & live reload** — 64 KiB Copy-on-Write archetype pages, host-owned arena handles (`SymbolId`, `BlobId`, `SliceId`), canonical `BLAKE3` world digests, `<1 ms` isolated simulation forks, and native `dev-hot` dynamic library hot-swap with tick-boundary trap rollback.
- **Large-world first** — `(ChunkCoord, LocalPos)` chunked coordinates, deterministic `ProcGen ⊕ .region.ron Stamps ⊕ Entities` stack, chunk-local `sgl.physics` worlds (pure Blood, no rigid-body FFI), off-thread tiled NavMesh, and chunk-aligned `sgl.r3d` floating origin.
- **Compile-time target & dev stripping** — distinct Blood facade packages (`mycelium.engine` headless/server, `mycelium.client` release presentation, `mycelium.client_dev` live Director + hot-reload) enforce zero-GPU headless servers and dev-stripped release binaries through Blood's package and capability graph.
- **Built on `sgl-blood`** — pins [github.com/stevepryde/sgl-blood](https://github.com/stevepryde/sgl-blood) at one shared revision in `package.lock`.

---

## Quick Start

Install the Blood toolchain pinned in [workspace.blood](workspace.blood) and ensure `blood` is on your `PATH`, then verify the workspace:

```sh
blood check
blood lint
blood test
```

For a playable first project, follow the [game setup guide](docs/README.md#bootstrap) and use `myce new ../courtyard --showcase --engine "$PWD"` from the engine root. Press **Tab** in a development build to inspect the world and send an [anchored instruction](docs/mcp-and-director.md) to a connected agent.

The [gameplay API](docs/gameplay-api.md) covers components, scene loading and probes. The [content guide](docs/world-and-content.md) covers material kits, media import and export. For an older game, follow the [upgrade steps](docs/README.md#updating-an-existing-game) before loading new hot modules.

See the [specification index](specs/README.md) for the architecture and implementation roadmap.

---

## License

First-party source code is dual-licensed under your choice of the **[MIT License](LICENSE-MIT)** or the **[Apache License, Version 2.0](LICENSE-APACHE)**. See [`LICENSE`](LICENSE).
