// SPDX-License-Identifier: MIT OR Apache-2.0
struct RayEmissionParams {
    float4 a; // first color and quantized phase
    float4 b; // second color and intensity
    float pattern;
};

float3 ray_emission(float2 uv, RayEmissionContext ctx, RayEmissionParams p) {
    float t = p.a.w;
    float pulse = 0.5 + 0.5 * cos(t * 4.0);
    float blend = pulse;
    if (p.pattern == 1.0) {
        float band = frac(uv.y - t * 0.4) - 0.5;
        blend = exp(-90.0 * band * band) * (0.75 + 0.25 * sin(uv.y * 100.0));
    } else if (p.pattern == 2.0) {
        float d = uv.x - 0.5 + 0.016 * sin(10.0 * uv.y + 3.0 * t);
        blend = exp(-abs(d) * 28.0) * (0.75 + 0.25 * pulse);
    } else if (p.pattern == 3.0) {
        float stripe = (uv.x + uv.y) * 5.0 + t;
        if (stripe - trunc(stripe) >= 0.5) { blend = 1.0 - pulse; }
    }
    return lerp(p.b.rgb, p.a.rgb, blend) * p.b.w;
}
