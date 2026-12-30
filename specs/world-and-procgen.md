# World and Procedural Generation

`mycelium.world` owns large-world spatial partitioning, the deterministic `ProcGen ⊕ Stamps ⊕ Entities` chunk stack, `.prefab.ron` composition and `Lineage` tracking, partitioned pure-Blood `sgl.physics` collision worlds, and off-thread tiled NavMesh pathfinding (`D-15`..`D-19`).

## Spatial Coordinates & Chunk Streaming

- **WORLD-1 — Chunked coordinate space (`D-15`).** World space is right-handed with `+Y` up and units in metres (3D) or logical world units (2D). Every spatial 3D entity carries:
  - `WorldTransform3d`: `chunk: ChunkCoord` (`math.IVec3`, default `CHUNK_SIZE = 32.0 m`, configurable in `engine.ron` as a power of two `16..=128`) and `local: Transform3d` (`position: math.Vec3` normalized into `[0.0, CHUNK_SIZE)` for root entities, `rotation: math.Quat`, `scale: math.Vec3`).
  - Relative offsets between `WorldTransform3d`s use exact chunk-difference + local float arithmetic (or `f64` world-offset helpers) avoiding cancellation across `±2^20` chunks (`±33,554 km`).
  - Parented children store local `Transform3d` relative to their parent; `mycelium.world` maintains a dirty-flagged hierarchical world transform cache with zero steady-state allocation (`ARCH-4`).
- **WORLD-2 — Chunk Streaming Lifecycle.** Simulation and presentation maintain independent queues. Both transition deterministically through these states.
  `Unloaded -> Queued -> Generating -> MeshingAndNavBaking -> Admitting -> Resident -> Evicting -> Unloaded`.
  - The project chooses `0 <= sim_radius <= render_radius <= 127` and retains one extra chunk of hysteresis. The default radii are three and five. Limit each visual anchor to 65,536 desired cells before enumeration, including any vertical extent.
  - At the start of each fixed tick (`ECS-10`), take the union of `sim_radius` windows around resolved player avatars and explicit simulation anchors. Standalone play falls back to the highest priority active gameplay camera. With no anchor use the origin. At mount, only stamps inside the initial simulation window can spawn for tick-zero checkpoints.
  - Drain simulation jobs before systems run. Use the same seeded stage dispatch on native, WebGPU and headless hosts. Install the height field, walkable triangle set and primitive colliders together, then synchronize ECS colliders and dirty navigation tiles. Generation failure stops the tick and leaves the job queued for retry. Synchronize spatial queries with any completed admissions and evictions before reporting the fault. Primitive IDs must be unique across the chunk’s procedural collision sources.
  - Standalone and server simulations own stamped prefabs, scatter and dynamic deltas. Scatter resolves a prefab slug or a static mesh asset. Normalize each root pose and retire the root with the generating chunk even when it crosses a seam. Clear the persistent flag on scatter roots at spawn and prefab reload. Children retain their own flags. A predicting client regenerates collision and navigation locally. Reliable AOI delivery owns its ECS replicas, so streaming cannot spawn a duplicate or remove a replica.
  - Visual streaming orders jobs by distance with a coordinate tie-break. Share one queue across the camera and its optional subject. Budget 16 jobs per live frame. Isolated stills and video frames drain their queue before rendering. Keep the previous geometry when a generator fails and retry when the anchor, logic or affected region changes.
  - A region reload invalidates the union of old and new stamp extents. Removing a region also retires its stamped instances and frees its slug. Recompute visual lineage independently of persistent gameplay lineage.
  - Eviction follows normalized root poses. Relative and nonspatial children stay with their parent. Absolute children in another chunk detach. Persist dirty dynamic entities and their dynamic descendants together in `ChunkDeltaStore`. Bake the resolved pose when a saved child's parent is discarded. Persistent entities remain global. Before evicting a parent, detach persistent children and replace any active relative transform with their resolved world pose. On re-entry regenerate authored content and restore the delta once, remapping entity references. On logic swaps migrate saved rows and clean baselines by slug with the same schema migration plan as live rows. Drop removed component types.
  - Record each committed ECS keyframe before the next tick changes residency. Pair it with the same tick’s streaming queues, deltas, anchors, registries, lineage, physics and navigation. Rewind and replay dispatch the same module generators as live play. Simulation tape snapshots include the ECS checkpoint, avatar bindings, resident and hysteresis chunks, scatter ownership and dynamic deltas. Rebuild collision on admission without respawning recorded content. Existing world-only checkpoint files remain readable.

## Deterministic Three-Layer Chunk Stack (`ProcGen ⊕ Stamps ⊕ Entities`)

- **PG-1 — Layer 0: Base Procedural Generators (`game_logic`).** Registered `ProcGenStage` functions take `(ChunkGenCtx, ChunkCoord)` — seeded exclusively via `sgl.core` stream-seed derivation — and produce deterministic chunk buffers. Live cameras use bounded passes on the presentation owner. Frozen experiments use their own snapshots and generation on `std.tasks` workers. Outputs include
  - `TerrainField`: heightmap grid (`HeightSample { y: f32, material_id: u16 }`) and/or 3D SDF/voxel density block.
  - `BiomeScatter`: deterministic Poisson/grid instance placements with seeded transforms and LOD group IDs.
  - `ProcMeshes`: procedural geometry buffers with per-submesh `material_key` PBR kits (`.mat.ron` or texture-stem kits with packed ORM and OpenGL green-up normals), automatic `mikktspace` tangent generation, and multi-submesh batching by `MaterialId`. Number procedural mesh parts after clipping. The single height grid uses the reserved `TERRAIN_PART_INDEX` even when the stamp that last edited it changes. Keep its prior surface until replacement upload succeeds. A host-only surface revision distinguishes different edits in forks that share the same local generation number. Terrain material IDs stay separate from vertex colors.
  - `StaticColliders`: chunk-local authored solids registered with generator lineage for physics and navmesh baking.
- **PG-2 — Layer 1: Spatial Region Modifiers & Splines (`world/regions/*.region.ron`).** Localized edits live in feature-named `.region.ron` files spatially indexed by world AABB (`ChunkRange`):
  - **Shapes:** `Box3d`, `Sphere`, `Cylinder`, `Polygon2dExtruded`, `CatmullRomSpline3d`.
  - **Terrain Ops (ordered by `priority: i32`):** `Flatten`, `AddHeight`, `Ramp`, `SdfCarve`, `SdfUnion`, `PaintMaterial`.
  - All terrain operations also index and invalidate the ground grid at `chunk.y == 0` across their closed horizontal sample bounds, including shapes wholly above or below the ground layer.
  - **Scatter Ops:** `ClearScatter`, `OverrideDensity`.
  - **Structure / Kit Stamps:** `SpawnPrefab` and `RunGenerator`.
- **PG-3 — Layer 2: Persistent Dynamic Entities.** Stateful runtime entities moving across chunks or persisting in save slots.
- **PG-4 — Incremental Chunk Invalidation on Hot Reload.** Editing a `.region.ron` stamp diffs old vs. new stamp AABBs and invalidates only overlapping `ChunkCoord`s. Editing a `ProcGenStage` or tuning `.ron` re-queues subscribing resident chunks nearest-to-camera first. When replacing scatter in place, spawn the new generation before retiring the old roots and their nonpersistent prefab descendants. Detach runtime entities, persistent children and other independently owned roots at their resolved world poses.

## Prefabs and Source Lineage

- **WORLD-3 — `.prefab.ron` Format.** Supports optional `inherit`, `flags` (`static` default `true` unless `Mover3d`/`Mover2d` attached), `components` validated against `SchemaDescriptor` with exact RON `(line, col)` diagnostics, and `children` with unique sibling `key`s.
- **WORLD-4 — Stable Key Matching & 3-Way Live Patching (`D-8`).** On `.prefab.ron` or `.region.ron` reload, live entities match by `(root_origin, key_path)` and patch in place via the 3-way field rule (`HOT-3`).
- **WORLD-5 — Mandatory `Lineage` Registry (`D-12`).** Maps every `LineageId` to `OriginKind.Prefab`, `OriginKind.RegionStamp`, or `OriginKind.ProcGen`, attached to both entities and static GPU/collision instances.

## Partitioned Pure-Blood Physics (`sgl.physics`)

- **PHYS-1 — Bit-Exact Cross-Target Kinematic Physics (`D-17`, `D-18`).** All gameplay movement, raycasts, sweeps, and triggers use pure-Blood `sgl.physics` in 2D and 3D so standalone, server, predicted client, and `wasm32` produce bit-equal results (`ARCH-5`). Rigid-body FFI (`rapier3d`) is omitted (`D-18`).
- **PHYS-2 — Per-Chunk Collision Partitioning.** Each `Resident` chunk owns:
  - `static_mesh: Option<sgl.physics.TriangleSet>` (5° active-edge floor seam classification, strictly below `MAX_TRIANGLES` per chunk),
  - `terrain_field: Option<sgl.physics.HeightField>` (regular terrain grids),
  - `static_primitives: sgl.physics.ColliderSet` in chunk-local coordinates.
  - Dynamic movers and triggers live in a chunk-bucketed spatial grid updated incrementally when an AABB crosses a `4 m` cell or `32 m` chunk boundary.
- **PHYS-3 — Chunk-Local Composite Queries (`Unanswered` Prevention) & Zero-Alloc `SystemCtx`.** Every `move_and_slide`, `cast`, `ray`, `ground_under`, and `overlaps` query spans only overlapped `ChunkCoord`s translated relative to the query's base chunk, preserving sub-millimetre skin precision across `30,000 km`, streaming mesh triangles and terrain cells through `visit_along` without the `4,096` cap on SGL’s standard `World` queries, enforcing standard collision layers (`LAYER_WORLD_SOLID`, `LAYER_ACTOR`, `LAYER_WINDOW_BLOCK_SHOT`, `LAYER_SENSOR`, `LAYER_ALL`), and writing overlap results into caller-owned slices with zero heap allocation.
- **PHYS-4 — Built-in 3D & 2D `Mover` Systems, Platform Carry, & Crush Detection.** `Mover3d` and `Mover2d` wrap `sgl.physics` `MoverState`, `MoverSettings`, `MoverOptions`, body shape, and `Push` mode. `mycelium.sim` steps movers in ascending `EntityId` order during `Physics`, synthesizes per-tick kinematic collider velocities for non-static `Collider3d` entities (with teleport clamping and rotational turntable carry), and emits typed `CollisionEvent3d` and `CrushEvent3d` records.
  - Sweep 3D soft separation against solid obstacles before carry and movement. Resolve support at the final pose, including any pose retained after a crush. Store the current support normal in the predicted and replicated `Mover3d.floor_normal` row so gameplay, rewind and remote players observe the same contact. Use world up when airborne.
  - A rider's velocity is relative to its platform. On an unobstructed departure, add the platform's linear and tangential velocity once.
- **PHYS-5 — Hybrid 3D Picking.** `SpatialQuery.pick_ray` combines `sgl.physics` triangle/heightfield/hull ray tests with primitive/hitbox/trigger span tests, returning the nearest hit ordered by `t` and `EntityId`.

- **PHYS-6 — In-logic queries (D-49).** Systems and probes borrow the current partition and tiled navigation mesh through `mycelium.api.Spatial`. Raycasts include matching sensors. Ground and visibility use solids. Ignore filters take full entity IDs. Overlap and path calls return the length of the deterministic prefix written, capped at the smaller of the slice length and `MAX_SPATIAL_QUERY_RESULTS` (4,096). Empty slices return zero. Non-finite coordinates, zero ray directions and negative or non-finite ranges yield no hit, false visibility or zero results. Each simulation owns reusable query scratch, independent of snapshots and forks. No query streams a chunk or mutates gameplay state.

## Tiled NavMesh & Spatial AI Queries

- **NAV-1 — Automatic Off-Thread Tiled NavMesh (`D-19`).** During chunk `MeshingAndNavBaking`, `mycelium.world` extracts walkable polygons from chunk `TriangleSet`, `HeightField`, and static `ColliderSet` (with 1-voxel border overlap) parameterized by project `NavAgentProfile`s matching `Mover3d` metrics. For runtime ECS colliders the simulation synchronizes affected tiles at static admission, replacement and eviction. It includes floors ending on the lower boundary of a resident tile. Restored and predicted ticks refresh hierarchy, static geometry and dynamic bodies before gameplay dispatch.
- **NAV-2 — Dynamic Obstacle Cutting & Tile Stitching.** Resident chunks and dynamic blockers (`Door`, barricade) stitch portal edges to cardinal neighbors in `<0.5 ms` without rebuilding neighbor tiles.
- **NAV-3 — Hierarchical Pathfinding & Crowd Steering.** `NavQuery` exposes zero-steady-state-alloc `nav_find_path` (chunk-portal HPA\* + funnel string-pulling into caller slices), `nav_closest_point`, `nav_is_reachable`, `connected_islands` (for `audit_region`), and `NavAgent3d` steering with soft crowd separation.

## Acceptance

- Movers colliding at chunk `(30_000, 0, -30_000)` produce bit-identical local `MoverState` and contacts to chunk `(0, 0, 0)` on native and `wasm32` (`WORLD-1`, `PHYS-1`, `PHYS-3`).
- Editing a `.region.ron` stamp covering `2×2` chunks remeshes and re-bakes NavMesh for only those 4 chunks plus border stitch without exceeding frame budgets (`PG-2`, `PG-4`, `NAV-2`).
- Every rendered prop and terrain chunk resolves a valid `Lineage` entry (`WORLD-5`).
- `NavQuery.find_path` routes across chunk boundaries, stairs, and dynamic door state changes within 1 tick (`NAV-1`..`NAV-3`).
