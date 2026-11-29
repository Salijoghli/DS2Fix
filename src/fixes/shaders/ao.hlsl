// DS2Fix's screen-space ambient occlusion, pass 1: occlusion per pixel from the engine's depth buffer, written to an
// 8-bit target (r = occlusion, 0 = open .. 1 = fully occluded). A normal-oriented hemisphere test: samples on a spiral
// around the pixel, each counted by how steeply it rises above the surface (the cosine between the surface normal,
// rebuilt from the depth neighbours, and the direction to the sample) and how close it is. The result is roughly the
// share of the hemisphere above the pixel that nearby geometry blocks:
//   - flat ground and walls: the samples lie in the surface plane, cosine 0, nothing;
//   - gentle curves (rolling ground, rounded rock): small angles, cut away by the angle bias;
//   - a crease where a wall meets the floor: about half the samples on the other face at a steep angle, ~0.2 before
//     the gain; a corner or the gap under a ledge more; the ground between grass blades and around rocks too;
//   - something far in front (the character against a wall behind it) lies beyond the radius and counts for nothing.
// The radius is a fraction of the pixel's view depth (a fixed size on screen), so the result doesn't depend on the
// absolute scale of the linearised depth. The spiral is rotated per pixel in a 4x4 pattern that ao_blur.hlsl averages
// away. Compiled offline into ao_ps.h (see tools/shaders.bat).
//   c0 = (1 / width, 1 / height, width, height)
//   c1, c2: see ao_common.hlsli
//   c3 = (sky cut: raw depth at or above it is sky / cleared, fade start, fade end (view depth), max radius in pixels)
//   c4 = (radius as a fraction of view depth, gain, angle bias (cosine), most occlusion)

#include "ao_common.hlsli"

sampler2D Depth : register(s0);
float4 Screen : register(c0);
float4 Fade : register(c3);
float4 AoParams : register(c4);

#define NUM_SAMPLES 12
#define SPIRAL_TURNS 7.0

float DepthAt(float2 uv) { return LinearDepth(tex2Dlod(Depth, float4(uv, 0, 0)).r); }

float4 main(float2 uv : TEXCOORD0, float2 vpos : VPOS) : COLOR0 {
    float d = tex2Dlod(Depth, float4(uv, 0, 0)).r;
    if (d >= Fade.x) return float4(0, 0, 0, 1);  // sky / nothing drawn
    float z = LinearDepth(d);
    if (z <= 0.0 || z >= Fade.z) return float4(0, 0, 0, 1);  // too far to matter
    float3 p = ViewPos(uv, z);

    // Normal from the neighbours on the flatter side of each axis (no smearing across silhouettes).
    float2 t = Screen.xy;
    float3 pr = ViewPos(uv + float2(t.x, 0), DepthAt(uv + float2(t.x, 0)));
    float3 pl = ViewPos(uv - float2(t.x, 0), DepthAt(uv - float2(t.x, 0)));
    float3 pd = ViewPos(uv + float2(0, t.y), DepthAt(uv + float2(0, t.y)));
    float3 pu = ViewPos(uv - float2(0, t.y), DepthAt(uv - float2(0, t.y)));
    float3 dx = abs(pr.z - p.z) < abs(p.z - pl.z) ? pr - p : p - pl;
    float3 dy = abs(pd.z - p.z) < abs(p.z - pu.z) ? pd - p : p - pu;
    float3 n = normalize(cross(dx, dy));
    if (dot(n, p) > 0) n = -n;  // facing the camera

    float radius = AoParams.x * z;
    float rPix = min(radius * Screen.w / (2.0 * Proj.y * z), Fade.w);  // radius on screen
    if (rPix < 2.0) return float4(0, 0, 0, 1);
    radius = rPix * 2.0 * Proj.y * z / Screen.w;  // after the cap, back in view units

    float2 cell = fmod(floor(vpos), 4.0);
    float idx = cell.x + cell.y * 4.0;
    float rot = frac(idx * 0.618034) * 6.2831853;
    float jitter = frac(idx * 0.3819660 + 0.25);

    float invR2 = 1.0 / (radius * radius);
    float soft2 = 0.01 * radius * radius;  // keeps the cosine steady for samples right next to the pixel (depth noise)
    float bias = AoParams.z, biasScale = 1.0 / (1.0 - AoParams.z);
    float sum = 0;
    const float step = SPIRAL_TURNS * 6.2831853 / NUM_SAMPLES;
    const float2 rotStep = float2(cos(step), sin(step));
    float2 dir;
    sincos(jitter * step + rot, dir.y, dir.x);
    [unroll] for (int i = 0; i < NUM_SAMPLES; ++i) {
        float a = (i + jitter) / NUM_SAMPLES;
        float2 suv = uv + dir * (a * rPix) * t;
        dir = float2(dir.x * rotStep.x - dir.y * rotStep.y, dir.x * rotStep.y + dir.y * rotStep.x);
        float sd = tex2Dlod(Depth, float4(suv, 0, 0)).r;
        if (sd >= Fade.x) continue;  // sky never occludes
        float3 v = ViewPos(suv, LinearDepth(sd)) - p;
        float vv = dot(v, v);
        float cosA = dot(v, n) * rsqrt(vv + soft2);
        float falloff = saturate(1.0 - vv * invR2);
        sum += falloff * saturate((cosA - bias) * biasScale);
    }
    float occ = min(saturate(sum * (AoParams.y / NUM_SAMPLES)), AoParams.w);
    occ *= 1.0 - saturate((z - Fade.y) / max(Fade.z - Fade.y, 1e-3));
    return float4(occ, occ, occ, 1);
}
