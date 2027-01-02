# Water, shaders and procedural models

Use one active field, ocean, caustics receiver and optical volume per presentation. For each wave event write up to eight `impulses` as `(x, z, radius, height)` in metres from the field’s minimum X/Z corner, set `impulse_count` and increment `impulse_serial`. Pausing preserves the pending event. Ocean wind speed must be 1–100 and extent 16–4096 metres.

Author one Slang callback per `shaders/*.slang` file. Start line 1 with a `// mycelium:` RON record. The importer checks the selected SGL contract, reflects parameter offsets and builds both targets together. When migrating a `.wgsl` file, port its callback and parameter types, change the asset path in RON or Blood, and remove the old source. Run `myce check` before publishing.

For `HdrEffect3d`, save this as `shaders/tint.slang` and use `params` for the tint.

```slang
// mycelium: (kind: "hdr")
struct EffectParams { float4 tint; };
float3 hdr_effect(float3 color, EffectContext ctx, EffectParams p) {
    return color * p.tint.rgb;
}
```

For `Mesh3d` and `Ocean3d`, declare `ShaderParams` and use `material_vertex` and `material_surface`. Resource order determines shader input order. Use `resources: ["ocean"]` for a shader that samples the ocean spectrum. Set `displacement_bound` to a nonnegative distance, `transmission` from 0 to 1 and `ior` to at least 1. This water example reads a field in the vertex stage and the shore texture in the surface stage.

```slang
// mycelium: (kind: "material", displacement_bound: 0.45, reflective_blend: true, transmission: 0.92, ior: 1.333, resources: ["water_field", "water_shore"])
struct ShaderParams { float4 tint; };
MaterialVertex material_vertex(MaterialVertex v, VertexContext ctx, ShaderParams p) {
    v.position.y += shader_vertex_0(ctx, 0u).x;
    return v;
}
MaterialSurface material_surface(MaterialSurface s, SurfaceContext ctx, ShaderParams p) {
    s.base_color *= shader_input_1(uint2(0, 0));
    return s;
}
```

With `procedural_sky:true`, a [sky layer](../pkg/api/src/sky_emission.blood) uses `kind: "sky"` and `float3 sky_layer(float3 base, SkyLayerContext ctx, SkyLayerParams p)`. Declare `SkyLayerParams` to read up to 96 bytes of `params`.

For ray emission select a model asset, a surface shader or both to narrow the match. To target a material kit use its path as `target_asset` alone. The lowest active visible entity ID with a usable program wins per material.

- Built-in patterns use `color_a`, `color_b`, `intensity` and `phase` in seconds at 30 Hz. Set `pattern` to 0 solid pulse, 1 scanline projection, 2 portal slit or 3 alert board.
- A custom `shader` uses `kind: "emission"` and `float3 ray_emission(float2 uv, RayEmissionContext ctx, RayEmissionParams p)`. Declare `RayEmissionParams` to read up to 64 bytes of `shader_params` (four Vec4s). `shader_width` and `shader_height` clamp to 1–512. Sky and emission shaders take no resource inputs.

Check MCP `build_status.asset_diagnostics` for import failures, including Slang source locations. Native dev sessions report rejected shader revisions in `build_status.runtime_diagnostics` with the asset path and any supplied source location. Custom hosts can inspect `bridge.shader_diagnostics()` after preparation for the asset ID and SGL error on a failed activation.

In a custom host use `bridge.register_model(key, parts)?` for multiple `ChunkVisualMesh` parts in one local coordinate space, or `register_mesh(key, mesh)?` for one. Use `unregister_mesh(key)?` before reusing the key. Each part or streamed chunk can point `material_key` at a bundled [material kit](media.md#material-kits) via `AssetId.from_path`. UV scales multiply and both mesh and kit must permit GI emission. A broken kit uses mesh factors and a checker pattern. Bad texture slots fall back independently. Check `RenderStatus.material_fallbacks` for newly rejected revisions.
