// DS2Fix's screen-space ambient occlusion, pass 1: occlusion per pixel from the engine's depth buffer, written to an
// 8-bit target (r = 1 unoccluded .. 0 fully occluded). Alchemy / Scalable AO style (McGuire et al.): samples on a spiral
// around the pixel, each counted by how far it lies in front of the surface (normal from the depth neighbours) and how
// close it is, inside a world-space radius. The spiral is rotated per pixel in a 4x4 pattern that ao_blur.hlsl
// averages away. Compiled offline into ao_ps.h (see tools/shaders.bat).
//   c0 = (1 / width, 1 / height, width, height)
//   c1, c2: see ao_common.hlsli
//   c3 = (fade start, fade end (view depth), bias (world units), max radius in pixels)
//   c4 = (radius (world units), strength (0..1), 0, 0)

#include "ao_common.hlsli"

sampler2D Depth : register(s0);
float4 Screen : register(c0);
float4 Fade : register(c3);
float4 AoParams : register(c4);

#define NUM_SAMPLES 12
#define SPIRAL_TURNS 7.0

float DepthAt(float2 uv) { return LinearDepth(tex2Dlod(Depth, float4(uv, 0, 0)).r); }

float4 main(float2 uv : TEXCOORD0, float2 vpos : VPOS) : COLOR0 {
    float z = DepthAt(uv);
    if (z <= 0.0 || z >= Fade.y) return float4(1, 1, 1, 1);  // sky, or too far to matter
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

    float radius = AoParams.x;
    // Radius on screen: pixels per world unit at this depth.
    float rPix = radius * Screen.w / (2.0 * Proj.y * z);
    if (rPix < 1.0) return float4(1, 1, 1, 1);
    rPix = min(rPix, Fade.w);

    float2 cell = fmod(floor(vpos), 4.0);
    float idx = cell.x + cell.y * 4.0;
    float rot = frac(idx * 0.618034) * 6.2831853;
    float jitter = frac(idx * 0.3819660 + 0.25);

    float invR2 = 1.0 / (radius * radius);
    float bias = Fade.z;
    float sum = 0;
    // Direction of sample i: rotated by a fixed step from the previous one (one sincos per pixel, not per sample).
    const float step = SPIRAL_TURNS * 6.2831853 / NUM_SAMPLES;
    const float2 rotStep = float2(cos(step), sin(step));
    float2 dir;
    sincos(jitter * step + rot, dir.y, dir.x);
    [unroll] for (int i = 0; i < NUM_SAMPLES; ++i) {
        float a = (i + jitter) / NUM_SAMPLES;
        float2 suv = uv + dir * (a * rPix) * t;
        dir = float2(dir.x * rotStep.x - dir.y * rotStep.y, dir.x * rotStep.y + dir.y * rotStep.x);
        float3 q = ViewPos(suv, DepthAt(suv));
        float3 v = q - p;
        float vv = dot(v, v) * invR2;  // distance in radii, squared
        float vn = (dot(v, n) - bias) / radius;
        float f = max(1.0 - vv, 0.0);
        sum += f * f * f * max(vn / (0.01 + vv), 0.0);
    }
    float ao = saturate(1.0 - sum * (2.0 / NUM_SAMPLES));
    ao = pow(ao, 1.0 + AoParams.y);
    ao = lerp(1.0, ao, AoParams.y);
    ao = lerp(ao, 1.0, saturate((z - Fade.x) / max(Fade.y - Fade.x, 1.0)));
    return float4(ao, ao, ao, 1);
}
