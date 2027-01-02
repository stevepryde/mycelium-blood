# Built-in registry

Use the exact slugs in RON maps, MCP and lookups. [Registration](../pkg/api/src/api.blood) lists the built-in components, independent tuner slots and events. Use `describe_schemas` to see the active fields, offsets and defaults.

| `mycelium.api` component | Slug | Authoring convention |
| --- | --- | --- |
| `Transform2d` | `transform2d` | `position`, `scale`, `rotation`, `z_order`. |
| `Transform3d` | `transform3d` | Local `position`, quaternion `rotation` and `scale`. Use for parent-relative poses. |
| `WorldTransform3d` | `world_transform3d` | Chunked root pose. Set `chunk` and `local` (a `Transform3d`), then `normalize(frame.chunk_size)`. |
| `Mover3d` | `mover3d` | Capsule motion via `velocity`, `radius`, `half_height`, `step_height`, `snap_distance`, `collision_mask`. Read `grounded`, `floor_entity` and the supporting `floor_normal` (world up when airborne). On a jump, set upward velocity and leave support intact for physics to impart platform motion. Use `clear_floor()` when warping independently. |
| `Mover2d` | `mover2d` | 2D `velocity`, `half_extents`, `radius` and `bounce`. |
| `Collider2d` | `collider2d` | Use `Collider2d.ROWS` with `Transform2d`. Positive `radius` selects a circle, otherwise use `half_extents`. Set `layers` and `active` for collision filtering. |
| `Collider3d` | `collider3d` | Dynamic `shape_kind` 0 box, 1 ball, 2 capsule. Set `layers`, `offset`, `is_sensor` and `active`. Static entities can select compiled model triangles with `mesh_asset`. |
| `AuditPlacement3d` | `audit_placement3d` | Use `mode:Mounted` or `mode:Floating` to exempt intentionally suspended geometry from the floor check. The default is `Grounded`. A mesh without a solid collider may set `use_local_min_y:true,local_min_y:-0.4` for its scaled base. `skip_penetration:true` exempts deliberate intersections independently. |
| `NavAgent3d` | `nav_agent3d` | Set `goal_chunk`, `goal_local`, `has_goal`, `max_speed` and `arrival_radius`. Inspect `reached_goal` and `path_blocked`. |
| `NavLink3d` | `nav_link3d` | `start_chunk` / `start_local` to `end_chunk` / `end_local`, `bidirectional` and `cost_multiplier`. |
| `Camera3d` | `camera3d` | Pose plus `active`, `priority`, `fov_y_degrees`, `near`, `far` or `orthographic` and `ortho_height`. Mark discontinuities with `camera_cut`. |
| `Mesh3d` | `mesh3d` | `asset` and `shader` are `AssetId` values. Update `shader_data` (Vec4) for per-instance shader values. `primitive_kind` is a u32 defaulting to 0. The [renderer](../pkg/render/src/instances.blood) selects registered or loaded geometry by `asset` and has no numeric primitive dispatch. |
| `PreloadAsset3d` | `preload_asset3d` | Keep one [asset declaration](presentation.md#scene-loading) per entity. Set `kind`, `asset` and optionally a model `shader`. |
| `WaterField3d` | `water_field3d` | Center the square field on the entity. Set positive `extent`, `depth`, `displacement_bound` and a grid `resolution` of at least 2. Set `active: false` to release the field. Toggle `foam` independently. Increment `reset_revision` to reset waves. |
| `WaterObstacle3d` | `water_obstacle3d` | World-axis `half_extents` around the entity. Only active boxes intersecting the basin block cells. |
| `PlanarReflector3d` | `planar_reflector3d` | Local `normal` defaults to +Y. Use a negative `clip_margin` (the default) for automatic clipping. Set `target_asset`, `target_shader` or both. Empty targets select reflective shaders. The lowest matching reflector entity ID wins. |
| `WaterCaustics3d` | `water_caustics3d` | Set `target_material` to the floor kit or receiver mesh, match field extent, set the depth interval, IOR and attenuation, and select a directional light with `light_slot` (default 0). |
| `WaterMedium3d` | `water_medium3d` | Identify a transmitting surface by `surface_asset`, `surface_shader` or both. Ties use the lowest asset and shader IDs. With `use_ocean` and no asset selector, the ocean patch can supply the surface. The volume extends down by `depth`. Set `half_extents_xz`, `extinction`, `in_scattering`, `use_water_field` and `use_ocean`. Set `active: false` to disable the medium. |
| `Ocean3d` | `ocean3d` | Set `shader` for the centered patch. A patch needing `water_field` waits until its field is active. Drive `seconds` in simulation time. Set height, wind, extent and foam for the waves. Set `base_color`, `roughness`, `ior` and `transmission` for the surface. Disable via `active` or `GraphicsSettings3d.ocean = .Off`. |
| `Decal3d` | `decal3d` | Set `base_color_map`, optional `normal_map` and `metallic_roughness_map`, projection size, tint, mix and fades. |
| `Glow3d` | `glow3d` | Use `GlowShape3d.Billboard.tag()`, `.TaperedPlume` or `.Line`. The first two use width and height in `extent_or_tail.xy`. Lines use a local tail vector. |
| `ParticlePool3d` | `particle_pool3d` | Set `pool_tag`, `capacity` and world-axis `half_extents`. Increment `reset_revision` to clear the pool. |
| `ParticleBurst3d` | `particle_burst3d` | Set `pool_tag`, positive `count`, `velocity` and nonnegative `spread`. Change `serial` for each burst. |
| `FogField3d` | `fog_field3d` | Local box with full `size`, `density`, `albedo`, linear `emission`, `edge_fade`, `pattern`, `seed` and `phase`. |
| `AnimationState3d` | `animation_state3d` | Four `AnimationLayer3d` slots per rigged mesh. Use `play_clip_name(mut commands,"idle",true)` or `play_clip(symbol,true)`, then `state.step(dt)` each tick. See [layered animation](presentation.md#layered-animation). |
| `BonePose3d` | `bone_pose3d` | Bit i in `mask` selects local GLB node i in `rotations` (0–31). Independently, set `translation_node` to any source node index and `translation` to its absolute position in parent space. The default −1 disables translation. `weight` blends both overrides after the clips. |
| `BoneAttachment3d` | `bone_attachment3d` | Place on a child mesh. Set `parent_entity` with `mycelium.schema.PodEntityId.some(parent)`, plus an interned `bone_name` or zero-based `bone_index`. |
| `DirectionalLight3d` | `directional_light3d` | Orient via pose. The two lowest visible entity IDs with positive `illuminance` fill slots 0 and 1 for lighting and water caustics. Set `color`, `fog_energy`, `shadow_distance` and `shadow_cascades`. Set distance or cascades to zero to disable shadows. |
| `PointSpotLight3d` | `light3d` | `shape` 0 point, 1 spot, 2 rectangle. Use `intensity`, `range`, `inner_angle_deg` / `outer_angle_deg` or `rect_size`. |
| `LiveSpecularProbe3d` | `live_specular_probe3d` | Local reflection capture. Set `capture_offset`, `influence_min`, `influence_max`, `blend` and optional `proxy_min` / `proxy_max`. |
| `SkyLayer3d` | `sky_layer3d` | One procedural sky overlay. Set `shader`, `enabled` and `params` (six Vec4s). |
| `RayEmission3d` | `ray_emission3d` | Drive emission for GI and reflection hits by `target_asset` or `target_shader`. Set a pattern or a custom `shader`. |
| `HdrEffect3d` | `hdr_effect3d` | One primary-view effect. Set `shader` and `enabled`. Blocks of at least 16 bytes receive `params` (Vec4) at offset zero. |
| `AudioEmitter3d` | `audio_emitter3d` | Persistent spatial `clip` with `bus`, `volume`, `range`, `looping` and `playing`. |
| `AudioSettings` | `audio_settings` | Local mixer override. Global tuner uses `audio_settings_tuner`. |
| `GameplayPause` | `gameplay_pause` | `active` flag. |
| `HudAnchor2d` | `hud_anchor2d` | Optional screen-space position for sprites and text. See [HUD layout](presentation.md#hud-layout). |
| `Sprite2d` | `sprite2d` | `texture` asset, `size`, `color` and `screen_space` (default false). |
| `Text2d` | `text2d` | Pair with `Transform2d`. Set interned `text`, `font_size`, `color` and `align` (0 left, 1 center, 2 right). Text wraps at the viewport edge and honors newlines. `screen_space` defaults to true. Leave `font` unset (`AssetId.NONE`) to use `RenderBridge.set_default_font` if configured (skipping text when that asset is missing), or embedded IBM Plex Sans Regular otherwise. An explicit TrueType `font` overrides both. |
| `Environment3d` | `environment3d` | Environment override. Global tuner uses `environment3d_tuner`. |
| `GraphicsSettings3d` | `graphics_settings3d` | Graphics override. Global tuner uses `graphics_settings3d_tuner`. |

| Event type | Slug | Payload |
| --- | --- | --- |
| `CollisionEvent3d` | `collision3d` | `entity_a`, `entity_b`, `normal`, `is_sensor` |
| `CrushEvent3d` | `crush3d` | `victim`, `crusher`, `support_entity`, `press_translation`, `from_carrier` |
| `PlaySoundEvent` | `play_sound` | One-shot `clip`, `bus`, `chunk`, `local_position`, `volume`, `range`, `spatial` and `replicated` |

Field definitions live in [spatial components](../pkg/api/src/builtins.blood), [rendering](../pkg/api/src/builtins_render.blood), [media and events](../pkg/api/src/builtins_media.blood), [particle pools and fog fields](../pkg/api/src/particle_pool.blood), [environment](../pkg/api/src/environment.blood) and [graphics](../pkg/api/src/graphics.blood).
