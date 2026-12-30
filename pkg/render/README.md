# mycelium.render

The client owns the device, queue, target textures, encoder, submission, native
gamepad polling and audio device. The bridge never opens a window or submits
an encoder.

## Frame order

1. Create `mycelium.render.gpu.RenderBridge` with the host upload context,
   non-sRGB output format, size and graphics settings. Keep a
   `mycelium.render.gpu.Presentation` and `mycelium.render.AssetSource` across
   frames. Admit GLB bytes by asset ID or register a procedural mesh before
   its first appearance.
2. Call `InputBridge.begin_frame` before dispatching host events. Feed lock
   acknowledgments through `capture`, and pass a borrowed polled gamepad to
   `gamepad`. Apply the state to the world before fixed ticks.
3. Call `Presentation.extract` after simulation. Pass true when paused or
   stepping. Supply the current listener transform to `AudioBridge.sync`
   with the presentation's emitters and fresh sounds. `AudioBridge.offline`
   and `mix` need no device. The native host can opt into `open_output`
   and retain the output returned by `pump`.
4. Call `render_frame` with the complete desired chunk mesh set, one
   target and the active camera. Change the chunk generation when
   geometry or its material changes. The loading gate can reuse a frozen
   presentation and call `prepare` to compile without submitting a frame.
   The primary pass composites sprites through the retained 2D renderer.
5. Encode any diagnostic copies before submission. Commit with
   `finish_frame` after submitting, or call `discard_frame` when abandoning
   the encoder. Keep target handles alive until settlement.
6. Drain and unmap readbacks. Release the bridge and any independently
   owned rings before releasing the host device.

## Live edits

Edit the game’s [Slang callback](../../docs/gameplay-api.md#water-shaders-and-procedural-models).
The daemon compiles it for desktop and WebGPU before publishing. Custom hosts
pass the compiled artifact to `AssetSource.put` under the authored path.
After preparation, inspect
`shader_diagnostics()` for the asset ID and SGL error. Failed replacements
keep the previous instance. Call `invalidate_probes()` for room edits.
Sky and sun edits automatically schedule a refresh.

`bind_emission` selects a separate material variant at the next preparation.
Unbind with `.None` and prepare before calling `remove_ray_emission`.

The engine’s [built-in emission patterns](shaders/emission_patterns.slang) ship
as a generated Blood factory. Regenerate it from the engine root with the pinned
SGL checkout and SDK after changing the callback or compiler.

```sh
engine=$PWD
(cd "$SGL_BLOOD_DIR/tools/shader_tool" &&
 unset BLOOD_CC BLOOD_DB &&
 blood run shaders.main --release -- r3d --kind emission \
   --namespace mycelium.render.gpu --name emission_patterns \
   "$engine/pkg/render/shaders/emission_patterns.slang" \
   -o "$engine/pkg/render/src/emission_patterns.blood")
```

## Capture

Each bridge drives one view. Native Director hover uses a three-slot
`mycelium.render.gpu.HoverRing`. Encode a changed cursor or scene on the
active frame encoder and call `settle` with the submission result. Before
dispatching the next frame’s input, call `drain_latest` with the current
epoch. It skips stale slots and reads one pixel from the latest valid frame.
The ID and normal copies are 1×1. The full depth plane stays on the GPU,
which copies one depth word into the readback slot.

Persistent headless capture workers own separate bridges. Call
`capture_readback_ring()` for stills so all four attachments remain alive
through submission. Set `Frame.camera_cut` for each still angle, even at the
same tick. Clips reuse one slot and preserve temporal history. Apply
`mycelium.render.gpu.annotate_rgba` to a copy of the clean worker image.

For picking, save `snapshot_sources` alongside each pending readback.
Resolve the first Rg32Uint word against that snapshot, so later slot reuse
cannot change the result. The pinned raster shader writes the stable object
index plus one in the first word and zero in the second. Primitive IDs are
unavailable. The bridge tracks SGL's lowest-vacant-slot order for every
insertion and removal.
The mock records commands but does not rasterize pixels.

## Allocation boundary

The guarded test suite measures extraction/preparation and complete submitted
frames (including `sgl.r3d`, `sgl.r2d`, `sgl.audio`, `sgl.input`, and
`ReadbackRing` and `HoverRing` readback) under `@budget(max_heap_allocs: 0)` and
`sgl.gpu_mock.Record.resources()`, requiring zero CPU heap allocations and zero
GPU resource creations once warmed, plus zero leaked GPU handles on release.
Extraction visits the borrowed ECS sound ring and reuses the event batch,
including on ticks with fresh one-shots.
