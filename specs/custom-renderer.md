# Custom renderer

For a game that composes SGL stages and uses Mycelium's retained scene, follow
[Game-owned renderers](../docs/README.md#game-owned-renderers). Use one shared
`mycelium.client.Session` factory and render callback across release, web,
development, Director and captures. That path uses `mycelium.render` and
`sgl.r3d`. The dependency limits below apply to the direct ECS path only.

## Direct ECS rendering

A host can pair `mycelium.client_custom.CustomSession` in `mycelium.client_custom` with a game renderer.
The host owns the GPU, queue, encoder and submission. The session owns simulation, pose history,
input and audio. The renderer borrows the current ECS read view and the target only during the
callback. Typed component and tuner reads see the current tick. Only transforms interpolate.
The session never submits work or keeps a renderer reference.

## Frame lifecycle

- **`CREN-1` (Single in-flight frame):** `advance_frame*`, `present_frame`, `present_preview`, and `encode_frame*` MUST fail immediately with `CustomError.InvalidState` if `pending_settlement` is `true`, leaving simulation, input, audio, and pose history untouched.
- **`CREN-2` (Internal rollback on `render_fn` failure):** When `render_fn` returns `.Err(e)`, the custom renderer MUST have rolled back its own tentative Layer-2 recordings (`defer { if !ok { renderer.settle(false) } }`), `CustomSession` MUST leave `pending_settlement = false` and preserve any unconsumed `cut_pending`, and the caller drops the encoder without calling `settle_frame`.
- **`CREN-3` (Post-encode settlement & camera-cut survival)** Only `Ok(.Rendered)` sets `pending_settlement`. Call `settle_frame(submitted, settle_fn)` once per recording. It invokes `settle_fn(submitted)`, increments the frame count only on submission and consumes a pending live cut only on live submission. Repeated calls return `false` without invoking the callback. Every preview forces a cut for its own frame. Submitting a preview requires a cut on the next live submission. Discarding or failing a preview preserves live pose history and does not itself request a live cut.
- **`CREN-4` (Sub-tick & multi-tick interpolation):** `PoseInterpolator` captures penultimate tick poses right before the final `step_tick_with` whenever `steps_this_frame >= 2`, updates `(prev, curr)` once per newly committed tick (`O(1)` no-op on `steps_this_frame == 0`), snaps `prev = curr` on `EntityFlags.STATIC`, newly spawned/recycled slots, tick gaps `> 1`, or `camera_cut`, and evaluates chunk-relative `lerp` (position, scale) and `slerp` (rotation) at `interp_alpha` (`1.0` when `paused`, `director_paused`, `snap_interpolation`, or `history_preview`). Sampling clamps negative alpha to zero, uses the current pose for non-finite alpha or alpha ≥ 1, and normalizes the result into its owning chunk.
- **`CREN-5` (Zero steady-state allocations):** Once warmed at target resolution and entity high-water mark, `CustomSession.encode_frame*` + `PoseInterpolator` + `AudioWorldExtractor` + `CustomSession.settle_frame` + `CustomSession.mix_offline` MUST perform **0 CPU heap allocations** (`@budget(max_heap_allocs: 0)`) and **0 GPU resource/PSO creations**.
- **`CREN-6` (Zero `sgl.r3d` / `sgl.r2d` closure):** `mycelium.media`, `mycelium.client_custom`, and direct ECS renderer packages using this path MUST have zero direct or transitive dependency on `sgl.r3d`, `sgl.r2d`, `sgl.r3d.asset`, `sgl.post_fx`, `mycelium.render`, or `mycelium.client`.

## Callback types and ownership

`CustomSession.present_frame<E: std.Storable>`, `present_preview<E: std.Storable>`,
`encode_frame<E: std.Storable>` and `encode_frame_with<E: std.Storable>` take an inline
`render_fn: CustomFrame -> Result<(), E>` and return `Result<FrameOutcome, E> fails { CustomError }`.
The error crosses the `World.read_view` / `std.sync.Shared.with` lease. It must own its data
so a renderer cannot return a borrowed view of the ECS. The callback inherits the caller's GPU
service. After successful recording the host calls `settle_frame(submitted, settle_fn)` once.

`GpuContext`, `CustomTarget` and `CustomPresentOptions` derive `Copy, Eq`.
`CustomCameraOverride`, `CustomPresentInput`, `CustomFrame` and `CustomStatus` are borrowed by
default without a Copy derive. `CustomError` derives only `Show`. `KitDiscovery` derives `Eq`.

## Offscreen readback

`mycelium.client_custom.CustomReadback` is a linear owner in `mycelium.client_custom`.
Create it with `CustomReadback.new()`. Call `ensure_target(device, size)` to borrow a
reusable, single-sample `Rgba8Unorm` render attachment with sampling and copy-source usage.
Changing the device or dimensions replaces the texture and view together. A failed allocation
returns `.None` and leaves the previous pair intact.

After rendering, call `encode_copy(device, encoder, target)` on the host encoder.
The target can also be a host-owned RGBA8 or BGRA8 unorm texture, linear or sRGB,
with copy-source usage. Both operations reject empty sizes, dimensions beyond the device
limit, row pitches outside `u32` and copies exceeding the device buffer limit.
A failed copy request returns `false` and preserves the last successful copy description.

The host submits the commands and maps `staging_bytes()` bytes of `staging_buffer()` after
completion. Each row starts on a 256-byte boundary. The buffer grows on demand and can be
larger than the active copy. `unpack_rgba(padded, size, mut rgba)` writes tightly packed RGBA
bytes into caller storage, swapping red and blue for BGRA. It accepts an unpadded final row
and returns `false` for a mismatched size or short slice. It performs no color conversion.

Finish reading and unmap before reusing the buffer. Keep the device alive until its
resources have been released. Call `release(move readback)` to free the view, texture
and staging buffer.

## Native clients using the retained scene

For an SGL r3d pipeline, select the renderer once in `pkg/game_renderer`. Both
native entry points must provide `game_renderer.Native`. New games bind
`mycelium.host.Renderer.Stock` there. Existing native projects upgrading from
the implicit stock host must add this shared package and provide its layer in
both shells. A missing binding is a compile error.

To own the passes, implement `mycelium.host.Renderer` in the shared package.
Return true from `custom`. Open independent state for Live and Capture.
On capture reset, replace the previous state only after successful creation.
Exchange timing with the bridge before and after recording. Publish the
source ID, normal and depth targets after recording and return the render
size. Encode geometry counters from the same camera list. Settle once after
submission or discard, and release before the device closes. The Director,
historical previews and capture worker use the same layer. Initialization
and draw errors must propagate without retrying through the stock renderer.
