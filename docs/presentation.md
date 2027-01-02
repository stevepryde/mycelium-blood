# HUD, loading, animation and audio

## HUD layout

Keep `Transform2d` for rotation, scale and draw order. For a screen-space row, `HudAnchor2d` replaces its position with a normalized viewport anchor plus a pixel offset. Positive Y points down. Choose a `math.Vec2` preset on `HudAnchor2d` for either the anchor or sprite pivot.

| Left | Middle | Right |
| --- | --- | --- |
| `TOP_LEFT` | `TOP_CENTER` | `TOP_RIGHT` |
| `CENTER_LEFT` | `CENTER` | `CENTER_RIGHT` |
| `BOTTOM_LEFT` | `BOTTOM_CENTER` | `BOTTOM_RIGHT` |

For a sprite inset 12 pixels from the lower right, use `"hud_anchor2d": (anchor: (1,1), offset: (-12,-12), pivot: (1,1))`. The default anchor is top left and the default sprite pivot is the center. Text uses its own `align` at the anchor and ignores the pivot. World-space rows and rows without an anchor keep their transform position.

## Scene loading

The standalone native and WebGPU shells run tick 1 before preparing the scene when the game has systems. Create the initial camera, preloads and any first sound there. The first live frame plays the queued sound once. A failed setup tick rolls back and retries with the pending input.

Set the destination camera, scene rows and [preloads](../pkg/api/src/preload.blood) in the same tick as `q.request_scene_load()`. The committed tick ends standalone catch-up. The client shows the requesting tick's 2D HUD before admitting chunks. It uses a progress bar if there is no loading HUD. Ticks resume after uploads, audio preloads and pipeline preparation finish. Network prediction and simulation-only runs continue on their own clocks.

If a supervised game holds at the loading screen, check `build_status.asset_diagnostics` and `build_status.runtime_diagnostics` for the blocking file or asset ID. Repair it in place. The game processes content changes while paused. Runtime diagnostics keep recent history, so check `list_processes` for a moving tick after the repair.

Keep declarations alive while the asset can spawn. Even disabled or hidden owners preload. Remove the row to release the declaration. Use [project-relative asset paths](media.md#ingest-media-and-shaders) and the exact shader variant you will spawn.

| RON `kind` | `PreloadAsset3d` constructor | What loads |
| --- | --- | --- |
| 0 | `model(asset)` or `model_with_shader(asset, shader)` | One model variant. Declare any water or ocean resources its shader needs. |
| 1, 2, 3 | `decal_color(asset)`, `decal_data(asset)`, `decal_color_and_data(asset)` | Color, linear data or both atlas channels. |
| 4 | `audio(clip)` | Imported clip. Clients attempt up to 24 new audio preloads per native frame or 8 on web. |
| 5 | `material(key)` | A kit and its maps. An invalid explicit preload blocks completion even if a live mesh could use a fallback. |
| 6 | `blended_model(asset)` or `blended_model_with_shader(asset, shader)` | Both opaque and fading draws. |
| 7 | `sprite2d(asset)` | HUD or world sprite. The gate always warms the white texture. |
| 8 | `font(asset)` | Printable ASCII at 14, 16, 18, 22, 24, 28, 36 and 48 px. Use `AssetId.NONE` for the embedded face. |
| 9 | `light_cookie(asset)` | Spot cookie in the color decal atlas. |
| 10 | `particle_texture(asset)` | Particle sprite and both additive and blended draw variants. |
| 11 | `ray_emission_pattern()` | Shared built-in ray emission program. Declare the target model too. |

Hidden scene meshes participate in pipeline planning. After loading, inspect `RenderStatus.mid_game_uploads` for frames with nonzero asset uploads, `mid_game_decodes` for audio, image, GLB and font decode attempts, and `mid_game_pso_compiles` for newly compiled 3D pipelines. The next loading gate resets all three.

## Presentation controls

For each of `environment3d`, `graphics_settings3d`, `sky_layer3d` and `hdr_effect3d`, the enabled, visible entity with the lowest raw ID supplies the whole row. A winning layer or effect with `enabled:false` switches it off and still permits shader warm-up during loading. Audio settings require only an enabled entity. Without an eligible component, the three settings with tuners use a live tuner override, then the host graphics configuration or the API defaults.

Use `GraphicsSettings3d.low()`, `.medium()`, `.high()` or `.ultra()` to initialize a full quality profile in Blood. RON `preset` accepts `Low`, `Medium` or `High`. Omitted fields retain inherited or high defaults. The ultra constructor combines High with individual overrides. See [graphics settings](../pkg/api/src/graphics.blood) and [quality values](../pkg/api/src/quality.blood) for resolution, upscaling, AA, filtering, lighting, reflections, water and post-processing options. Actual ray tracing and upscaling support depends on SGL and the device.

This prefab `components` map preloads a wind clip and selects a binaural mix.

```ron
{
    "preload_asset3d": (kind: 4, asset: "assets/wind.ogg"),
    "audio_settings": (ambience_volume: 0.6, spatialization: Binaural),
    "environment3d": (atmosphere: true, auto_exposure: true),
    "graphics_settings3d": (tone_mapping: Agx, water_caustics: High, fog_fields: true),
}
```

Use `Environment3d` for exposure, grading, sky, hemisphere light, fog and mist. `dynamic_gi:false` disables voxel GI regardless of graphics quality. With `sky_requires_gi:true`, unavailable GI zeros the diffuse and reflection environment intensities while preserving the backdrop.

### Audio

Route emitters and one-shots to `Sfx` (default), `Ambience`, `Music` or `Ui`. The [mixer](../pkg/api/src/audio_settings.blood) uses linear `master_volume` and per-bus gains. Muting advances voices silently. Pausing holds their positions. Use `muted` / `paused` globally or fields such as `music_muted` and `music_paused`. Host mute and pause still apply, and host gain multiplies master gain. Choose `Stereo` or `Binaural`, set `reverb_wet` and `reverb_damping` from 0 to 1, and give `reverb_decay` and `reverb_predelay` in seconds. Offline clips follow the same mix.

## Layered animation

Add `animation_state3d` to the entity with the rigged `mesh3d`. Author all four layer records. Set `weight` on every layer you want to see. An unused slot defaults to zero weight. With `playing: false` a weighted layer holds its pose.

```ron
"animation_state3d": (
    layers: [
        (clip: "idle", playing: true, weight: 1),
        (playing: false),
        (clip: "look", mask_root: "Spine", time: 0.3, weight: 0.5),
        (clip_index: 7, additive: true, playing: true, weight: 0.2),
    ],
    playback_rate: 1,
    spring_bones_enabled: true,
),
```

Use `AnimationState3d.play_clip_name(mut commands,"idle",true)` to start from gameplay. When a transition begins, call `state.crossfade_to(1,mycelium.api.AnimationLayer3d.from_clip_name("walk"),0.25)` once. Choose a free slot so the outgoing clip stays available during the fade. Call `state.step(frame.fixed_dt)` each simulation tick and write the row back. This keeps playback reproducible for forks and recordings. Speed and `playback_rate` scale clip time. Fades use unscaled seconds. Set `paused` to hold both.

An interned clip name takes priority over `clip_hash` and then `clip_index`. Base layers share their combined weight, leaving unused weight at the rest pose. A full-body crossfade leaves masked and additive layers running. A named `mask_root` includes its descendants. The `bone_mask` bits select rig node indices within that subtree, with bit 63 covering indices 63 and higher. Masked layers override the base in slot order, then additive layers apply changes from their first frame. The mesh and attached children use the same pose after spring motion and bone overrides.

## Attachments, particles, fog and reflections

- **Attachments.** The renderer composes the parent mesh pose, sampled rig node and attachment `local_position`, `local_rotation`, `local_scale`. This leaves simulation transforms unchanged. A nonempty name takes precedence over the index. An unresolved node falls back to the parent origin. Missing parents and attachment cycles suppress the child mesh.
- **Particles.** Enabled pools and bursts can be hidden. Use a unique `pool_tag` per active pool. The lowest eligible owner ID wins a duplicate tag. Place bursts inside that pool and keep each count within capacity. The pool supplies lifetime, gravity, drag, seed, color, size, fades, jitter, optional sprite `image` and `blend` (0 additive, 1 blended). Moving or reconfiguring the pool resets its particles. With no tag-zero pool declared, tag-zero bursts use their own size, color, gravity and lifetime. Unmatched nonzero tags emit nothing.
- **Fog.** Enable atmosphere in the environment and allow atmosphere and fog fields in graphics. The lowest five valid visible field IDs win. Rotation and absolute scale apply. Set `pattern` to 0 plume, 1 fireball, 2 drifting mist, 3 threshold haze or 4 rising steam. Advance `phase` in seconds. Mist and steam scroll continuously through a fixed density texture. Other patterns update at 30 Hz.
- **Live probes.** Up to 16 share one face size. Host probes reserve slots first, then the lowest active visible entity IDs win. The first ECS probe in an empty array rounds `face_size` up to a power of two within 64–1024. Boxes follow translation and rotation, ignoring scale. Disable the box proxy with `use_box_proxy:false`. Set `refresh_pace` to 0 for one face per call, 1 for faces then filtering, or 2 for a whole capture. `warmup_refreshes` defaults to 2. Increment `refresh_revision` after room edits or set `refresh_interval_frames` for periodic captures (0 disables them).
