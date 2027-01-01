# World, content and release builds

## Coordinates and configuration

Use `mycelium.schema.ChunkCoord` (signed i32 `x`, `y`, `z`) and `mycelium.api.WorldPos3d` (`chunk` plus `local: math.Vec3`). `WorldTransform3d.local` is a complete pose, so its position is `local.position`. Keep local axes in `[0,chunk_size)`. At size 32 a local X of −1 in chunk 0 normalizes to X 31 in chunk −1.

Use `WorldPos3d.from_chunk_and_local_normalized(chunk,local,size)` or `p.normalize(size)`. Move with `p.add_offset(delta,size)`. Use `p.delta_to(other,size)`, `p.distance_squared_to(other,size)` and `p.relative_to(reference_chunk,size)` to preserve precision. Take `size` from `frame.chunk_size` or the generation context. See [spatial API](../pkg/api/src/spatial.blood).

### engine.ron

The [scaffold](../pkg/myce/src/scaffold.blood) writes one RON record. These are generated values. The [config parser](../pkg/schema/src/config.blood) rejects unknown fields and uses its own defaults for omitted entries.

| Field | Generated value and constraints |
| --- | --- |
| `title`, `mcp_port` | Game directory name and 7801 (or creation port). |
| `chunk_size`, `tick_hz`, `world_seed` | 32 (16, 32, 64 or 128), 60 (positive u32), 1 (u64). |
| `sim_radius`, `render_radius` | 3 and 5 chunks. Require `0 <= sim_radius <= render_radius <= 127`. Each horizontal ring covers up to 65,025 chunks before hysteresis. |
| `watchdog_ms` | 5000 in generated games. Parser fallback 500. |
| `canvas`, `clear_color` | Positive `(1280,720)` and RGB `(0.06,0.08,0.12)`. |
| `input` | `(mouse_sensitivity:0.0022, gamepad_look_speed:2.6, stick_deadzone:0.15, trigger_threshold:0.35, invert_y:false, capture_cursor_on_start:false)` |
| `actions` | Map from action names to lists of binding strings. |
| `roles` | Map from role names to `(package:"...",browser:false,args:[])` records. |

Providing `actions` or `roles` replaces the corresponding map. Keep needed entries.

| Action | Default bindings |
| --- | --- |
| `move_forward` | `KeyW`, `ArrowUp`, `Gamepad:LeftStickY+`, `Gamepad:DPadUp` |
| `move_back` | `KeyS`, `ArrowDown`, `Gamepad:LeftStickY-`, `Gamepad:DPadDown` |
| `move_left` | `KeyA`, `ArrowLeft`, `Gamepad:LeftStickX-`, `Gamepad:DPadLeft` |
| `move_right` | `KeyD`, `ArrowRight`, `Gamepad:LeftStickX+`, `Gamepad:DPadRight` |
| `jump` | `Space`, `Gamepad:South` |
| `interact` | `KeyE`, `Gamepad:West` |
| `sprint` | `ShiftLeft`, `Gamepad:LeftThumb` |
| `primary` | `MouseLeft`, `Gamepad:RightTrigger2`, `Gamepad:RightTriggerAxis` |
| `secondary` | `MouseRight`, `Gamepad:LeftTrigger2`, `Gamepad:LeftTriggerAxis` |

| Role | `package` | `browser` | `args` |
| --- | --- | --- | --- |
| `standalone` | `client_dev.main` | false | `[]` |
| `client` | `client_dev.main` | false | `["--connect","127.0.0.1:8801"]` |
| `server` | `server.main` | false | `["--port","8801"]` |
| `web` | `client_dev.main` | true | `[]` |

The browser flag selects the web build. See [CLI and multiplayer](README.md) for server bundle placement and client flags.

## Author prefabs and regions

World evaluation layers procedural output, authored stamps and entities. Use [Director inspection](mcp-and-director.md) to follow lineage to the source before editing. Use unique lowercase snake-case slugs starting with a letter. Keep child and stamp keys stable.

### world/prefabs/*.prefab.ron

Add `world/prefabs/beacon.prefab.ron`. This example uses built-in types only.

```ron
(
    slug: "beacon",
    flags: (static: true),
    components: {
        "world_transform3d": {},
        "light3d": (intensity: 500.0, range: 12.0),
    },
    children: [
        (key: "marker", name: "Marker", components: {"transform3d": {}}),
    ],
)
```

The [prefab parser](../pkg/world/src/prefab.blood) requires `slug`. Optional `inherit` names a base prefab. `components` maps [component slugs](gameplay-api.md) to field patches on inherited or default rows. `{}` leaves the row unchanged. `flags` accepts booleans `visible` and `enabled` (default true), `persistent` and `local_only` (false), and `static` (defaults to true without a mover). A child requires a nonempty sibling-unique `key` without `/` and can specify `prefab`, `name`, `flags`, `components` and recursive `children`. Avoid reference cycles.

### world/regions/*.region.ron

Add `world/regions/plaza.region.ron` alongside the prefab above. Run `myce check` and `myce audit --region plaza`.

```ron
(
    slug: "plaza",
    stamps: [
        (key: "lamp", priority: 10,
         shape: Sphere(center: (chunk: (0,0,0), local: (8,3,8)), radius: 1),
         op: SpawnPrefab(prefab: "beacon")),
    ],
)
```

Each [region](../pkg/world/src/region.blood) requires `slug` and `stamps`. Each stamp requires a unique nonempty `key`, `shape` and `op`. Order is ascending `priority` (i32, default 0), region slug, then key. Positions accept global triples or `(chunk:(cx,cy,cz),local:(x,y,z))`. Vectors accept tuples or lists. Use named RON fields as above.

| `StampShape` | Fields |
| --- | --- |
| `Box3d` | `center`, `half_extents` (three positive numbers) |
| `Sphere` | `center`, positive `radius` |
| `Cylinder` | `center`, positive `radius` and `half_height` |
| `Polygon2dExtruded` | `points` (at least three global XZ pairs), `min_y` below `max_y` |
| `CatmullRomSpline3d` | `control_points` (at least two positions), positive `width`, optional nonnegative `falloff` (default 0) |

| `StampOp` | Fields |
| --- | --- |
| `Flatten` | `target_y`, optional `blend` from 0 to 1 (default 1) |
| `AddHeight` | `delta_y`, same optional `blend` |
| `Ramp` | `start`, `end` with distinct XZ positions, positive `width` |
| `SdfCarve`, `SdfUnion` | Positive `strength` |
| `PaintMaterial` | `material_id` (u16) |
| `ClearScatter` | Optional `tag_filter` string to restrict removal |
| `OverrideDensity` | `tag` string and `multiplier` in [0,1] |
| `SpawnPrefab` | `prefab` slug, optional nonzero XYZW `rotation` (normalized, default identity). Spawn once in the chunk containing the shape center or bounding box midpoint. |
| `RunGenerator` | `stage_slug` to invoke a stage again within the stamp |

## Generate a chunk

Use the [compilable example](gameplay-api.md) in `pkg/game_logic/src/game.blood`. Register `// @procgen(priority=10)` immediately above `pub fn plateau(ctx: mycelium.api.ChunkGenCtx, mut out: mycelium.api.ChunkGenOutput)`. Run `myce gen`. The [world evaluator](../pkg/world/src/procgen.blood) runs stages in ascending priority then slug order. `ctx` provides `world_seed: u64`, `chunk: mycelium.schema.ChunkCoord`, `chunk_size: f32` and `rng: sgl.core.Rng`. The stream depends on seed, chunk and stage, with additional region and key information for stamped runs.

Fill [ChunkGenOutput](../pkg/api/src/procgen.blood) in chunk-local space.

- For terrain set `height_grid_resolution` to N ≥ 2 and push exactly N² `TerrainSample { height: f32, material_id: u16 }` values into `height_samples`, X varying fastest across Z rows. Share border samples between neighbors. Terrain material IDs stay in the terrain grid. Use `ChunkVisualMesh.colors` for authored vertex tint. Leave resolution zero and samples empty for no terrain.
- `meshes` holds `ProcMeshData` with `tag`, `mesh: mycelium.api.ChunkVisualMesh`, `walkable_collider=false` and `nav_walkable=true`. Supply finite `positions` and valid triangle `indices`. The evaluator assigns chunk, generation, part index and lineage, regenerates tangents and adds walkable colliders to the chunk triangle set.
- `scatter` holds `ScatterPlacement` with `tag`, `prefab_or_asset`, `local_position` and deterministic `instance_seed`. Optional `rotation`, `scale` and `lod_group` default to identity, one and 0. Stable tags let stamps filter placements.
- `static_colliders` holds `sgl.physics.Collider<math.Vec3>` values. `nav_from_meshes` defaults false. Keep collision data partitioned by chunk.

`Simulation.stream_visuals` evaluates the nearest queued chunks first. A directed view can include both the eye and a distant subject. The two rings share one queue. The visual stream keeps its own generated meshes and origins, so moving a camera cannot move gameplay entities or change the simulation digest. When providing meshes directly to the renderer, assign each sibling a distinct `part_index` within its chunk generation. Reserve `mycelium.api.TERRAIN_PART_INDEX` for the single height grid. Its slot remains stable when a stamp or a sibling mesh disappears.

## Ingest media and shaders

Edit source files under `assets/` and `shaders/`. Use the exact project-relative source path in RON or call `mycelium.schema.AssetId.from_path("assets/beacon.glb")` in gameplay code outside scanned literal defaults. [Native development](../pkg/client_dev/src/live_assets.blood) and [client bundles](../pkg/build/src/export_bundle.blood) keep those names even when the payload changes format.

For example, a beacon prefab can use this `components` map. The imported model uses its own materials. The looping emitter plays the converted recording at the beacon.

```ron
{
    "world_transform3d": {},
    "mesh3d": (asset: "assets/beacon.glb"),
    "audio_emitter3d": (clip: "assets/audio/hum.ogg", volume: 0.35, range: 8, looping: true),
}
```

The [asset daemon](../pkg/build/src/assets.blood) watches dependencies and caches successful imports by hash under `.mycelium/cache/assets/`. Keep files inside the project and avoid symlinks. Run `myce check` or inspect `asset_diagnostics` in MCP `build_status`. A failed import leaves the last good cached version available. Fix the source before export, which stops on import errors. A missing optional kit map can still pass import.

| Source | Guidance |
| --- | --- |
| `*.glb`, `*.gltf` | Use triangles and at most four skin influences per vertex. The [importer](../pkg/build/src/assets_model.blood) checks geometry, skin and material data, generates missing tangents from normals and UV0, and prepares LOD and chunk collision data. |
| `*.png`, `*.jpg`, `*.jpeg`, `*.ktx2` | Standalone 2D textures up to 8192 pixels per axis. See [texture import](#texture-import). |
| `*.mat.ron` | A [material kit](#material-kits) for a procedural mesh or streamed chunk. |
| `*.hdr` | Radiance RGBE with `-Y height +X width` orientation. The daemon prepares environment mip levels. |
| `*.wav` | Mono or stereo, 8000–192000 Hz. Use PCM 8/16/24/32-bit or 32-bit float with finite samples in [−1, 1]. |
| `*.mp3`, `*.ogg` | Put `ffmpeg` on the import host’s PATH. The [decoder](../pkg/build/src/assets_audio.blood) converts the first audio stream to 16-bit PCM WAV at its original rate and channel count. The WAV limits apply. Playback uses the cached or bundled WAV. |
| `*.ttf`, `*.otf` | Leave `Text2d.font` unset (`AssetId.NONE`) to render immediately with embedded IBM Plex Sans Regular unless the bridge overrides the default. For custom fonts, use supported outlines and character maps and check font warnings. |
| `shaders/*.slang` | Use UTF-8 and one shader contract per file. Set `shader` on `Mesh3d`, `HdrEffect3d`, `SkyLayer3d` or `RayEmission3d`. Put the [shader header](gameplay-api.md#water-shaders-and-procedural-models) on line 1. Sky and ray emission shaders take no resource inputs. |

Record actual credits in `assets/LICENSES.ron` as a RON list for the [attribution parser](../pkg/build/src/notices.blood). Each record requires nonempty string `asset` and `license`. Optional strings are `author`, `source` and `notice`. Export folds these into `THIRD_PARTY_NOTICES.txt`.

### Material kits

Set `ChunkVisualMesh.material_key` to `mycelium.schema.AssetId.from_path("assets/materials/slate.mat.ron")` for a generated chunk or registered mesh part. Use the same key for `PreloadAsset3d.material(key)`. Leave it at `AssetId.NONE` for scalar mesh fields alone.

Write a named-field RON record in `assets/materials/slate.mat.ron`. Map paths start at the game root. Keep the `assets/` prefix so the daemon can track dependencies and choose the right color space. Omit unused options or use `None`.

```ron
(
    name: "Rain-dark slate",
    albedo_texture: Some("assets/textures/slate_albedo.jpg"),
    normal_texture: Some("assets/textures/slate_normal.png"),
    orm_texture: Some("assets/textures/slate_orm.png"),
    detail_normal_texture: Some("assets/textures/grain_normal.ktx2"),
    uv_scale: (2, 2),
    wetness: Some((level: 0.6, porosity: 0.3)),
    micro_detail: Some((projection: triplanar, scale: 4, strength: 0.3, fade_start: 3, fade_end: 12)),
    procedural_fallback: flat_pbr,
)
```

Choose at least one of these [kit fields](../pkg/render/src/material_kit.blood). Use finite numbers, tuples for vectors and unquoted identifiers for enum values. Import checks the record and map references. The renderer interprets the remaining fields and ignores unknown names.

| Fields | Defaults and behavior |
| --- | --- |
| `name`, `base_color`, `albedo_texture` | Optional label, white RGBA `(1,1,1,1)` and optional sRGB albedo. A resolved kit supplies its own base color. |
| `normal_texture`, `normal_scale`, `flip_normal_green` | Optional linear tangent-space normal, scale 1. The flip defaults to false and affects both normal maps. |
| `orm_texture`, `occlusion_strength`, `roughness_factor`, `metallic_factor` | Pack occlusion, roughness and metallic in linear R, G and B. All three factors default to 1 with ORM. Without ORM, roughness defaults to 0.8 and metallic to 0. Use values in [0, 1]. Mesh roughness other than 0.85 and metallic other than 0 override their respective factors. |
| `emissive_texture`, `emissive_color`, `emissive_strength`, `emits_into_gi` | Optional sRGB map. The renderer multiplies the RGB color (default black) by strength (default 1) and adds mesh emission. Use a nonzero result to light the map. Both mesh and kit must allow GI (default true). |
| `uv_scale`, `uv_offset`, `uv_rotation` | Defaults `(1,1)`, `(0,0)` and 0 radians. Kit and mesh scales multiply. Supply UVs for textured geometry. |
| `double_sided`, `alpha_masked`, `alpha_cutoff`, `ray_alpha_cutoff` | Both flags default to false. The mesh or kit can enable them. Mask cutoff defaults to 0.5. A masked mesh with a nondefault cutoff takes precedence. Use `Some(0.25)` for a separate ray cutoff of 0.25. |
| `wetness` | Optional record with `level` and `porosity`, both in [0, 1]. |
| `detail_normal_texture`, `micro_detail` | Supply both to enable detail. The record requires `scale`, `strength`, `fade_start` and `fade_end`. Use `projection: uv` (default) or `triplanar`. |
| `procedural_fallback` | `checkerboard` (default), `flat_pbr` or `none`. |

**Discovery.** The [resolver](../pkg/render/src/assets.blood) accepts `materials/slate.mat.ron`, `materials/slate` and `slate` for this descriptor. Exact paths win over aliases. A missing PNG or JPEG path can resolve to a same-stem `.ktx2`. Descriptors bind only the maps they name.

Without a descriptor, use the stem `assets/textures/slate`, its short form `textures/slate` or a member image path. The renderer groups sibling files by stem, preferring `_albedo` over `_basecolor`, `_normal` over `_nrm`, `_orm` over `_arm`, and accepting `_emissive`. Within each suffix the order is KTX2, PNG, JPG, JPEG. A lone unsuffixed image key supplies albedo. Use a descriptor to set emission color or detail.

**Repairs.** A missing or invalid kit produces a checkerboard with mesh factors. Within a valid kit, [fallbacks](../pkg/render/src/material_maps.blood) affect only missing or undecodable requested maps. `checkerboard` and `flat_pbr` substitute checked or solid albedo respectively, a flat normal and ORM from the effective factors. `none` leaves failed slots unbound. Missing emission and detail maps stay unbound in every mode.

Check `RenderStatus.material_fallbacks` for newly rejected revisions. An explicit material preload reports failure until repaired. Adding or fixing a map refreshes dependent materials.

### Texture import

- **Standalone files.** The [compiler](../pkg/build/src/assets_texture.blood) converts PNG and JPEG to RGBA8 KTX2 down to 1×1, filtering sRGB in linear light and averaging alpha linearly. Explicit kit slots take priority over filename hints such as `_albedo`, `_emissive`, `_normal` and `_orm`. Color wins when one file serves both roles. Check `texture.color_space` warnings for conflicting tags.
- **Authored KTX2.** The daemon checks each supplied mip and preserves the file. Use single-layer 2D R8, RG8, RGBA8, BGRA8, R/RG/RGBA 16- or 32-bit float, or BC1–BC7. The [renderer](../pkg/render/src/texture_decode.blood) decodes level zero to RGBA8 and rebuilds sampling mips. On devices with ray data enabled and a storage limit of 128 MiB or less, kit and model uploads use the first mip fitting 512 pixels per axis, preserving masked, blended and reflective base maps.
- **Standalone normals.** Prefer OpenGL (+Y). For DirectX, use a filename token `dx`, `normaldx` or `directx`. The daemon flips green on linear raster import. The kit loader handles tagged KTX2 and shared color maps, and reconstructs Z for normals with an all-zero blue channel. Reserve `flip_normal_green: true` for unmarked sources to avoid flipping a converted raster twice.
- **Model textures.** Use PNG or JPEG in GLB buffer views, data URIs or local URIs relative to the model. Keep external images and buffers under `assets/`. The [runtime model](../pkg/build/src/assets_model_runtime.blood) embeds them, and editing an external dependency rebuilds the model. For DirectX normals set `extras.invertNormalY` to true or `extras.normalMapConvention` or `extras.normal_convention` to `"directx"` on the document, material, texture or image. The [importer](../pkg/build/src/assets_model_normals.blood) also recognizes `directx`, `dx_normal` or `_dx` in the image URI or image, texture or material name. It redirects flagged normal slots to corrected copies so shared color uses retain the original pixels.

## Tuning and regression tapes

- For a Blood default, declare a `// @tune` struct and a ranged field with a literal. For a RON source, use a top-level record such as `(exposure_stops: 0.5)` in `world/tuning/lighting.ron`. [Discovery](../pkg/director/src/tuners.blood) matches root field names across tuner descriptors in direct `*.ron` files. Keep each `slug.field` source unique, including generated Blood spans. The browser, native client and server apply these values when mounting a bundle. New network clients start from the same saved settings.
- Use `// @tune(min=1, max=120)` immediately above a component field with a literal default. Pin an entity and select the field in the Director to try an instance override. Revert restores the previous instance value if gameplay has left it alone. Committing changes the declaration default for future instances. Existing instances keep their own values.
- Experiment on a native fork. To persist approved live standalone changes, inspect `dirty_tuners`, use `commit_tuners` in the native Director and review the RON or Blood changes. Run `myce gen` again. Commits refuse conflicting values for the same declaration and source edits made after a scrub. Browser tuning stays in memory. History preview is read-only.
- Use `save_tape` under `tapes/*.tape.ron`. A [tape](../pkg/schema/src/tape.blood) records seed, tick rate, interval, input edges, aim, presentation and BLAKE3 checkpoints. Keep the referenced `base_snapshot` JSON alongside it when present. Replay with `replay_tape` or `myce test <filter>`. Both use the same simulation, authored world and collision data. The CLI runs the server shell without a GPU compiler. External edits can move the recording start to the post-edit snapshot.

## Run and export

Use `myce dev --web --no-open` to serve the browser build and print its URL. `myce dev --headless` runs native without a window and still opens a GPU. `myce dev --host-only` starts just the host.

[Export](../pkg/build/src/export.blood) publishes under `export/<target>/`. Keep `game.bundle` and `THIRD_PARTY_NOTICES.txt` with the build. The [bundle](../pkg/build/src/export_bundle.blood) includes `engine.ron`, world RON and target-specific runtime data. Agent notes, source workspaces and regression tapes stay out.

| Command | Output |
| --- | --- |
| `myce export native` | Release `client.main` executable named from the title with adjacent bundle, shader runtime libraries and notices. |
| `myce export macos-app` | App with executable in `Contents/MacOS/` with the Slang library in `Contents/Frameworks/` and resources in `Contents/Resources/`. Uses `assets/icon.icns` if present. Ad hoc signed on macOS. |
| `myce export web` | `client_web` Wasm, `index.html`, `mycelium-web.mjs`, nine `*.shaders.gz` packs and `_headers`. Serve the whole directory. Send shader packs as binary files without `Content-Encoding: gzip`. The [browser adapter](../pkg/build/src/export_web.blood) tries WebGPU and falls back to Canvas 2D during initialization. |
| `myce export server` | `server.main` as `<slug>-server`. Headless simulation with collision data instead of presentation assets. Use `--port 8801` for the default client endpoint. |
