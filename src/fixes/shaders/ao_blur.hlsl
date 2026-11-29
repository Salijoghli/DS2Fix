// DS2Fix's screen-space ambient occlusion, pass 2: averages the occlusion over the 4x4 block the rotation pattern in
// ao.hlsl repeats over (so the pattern cancels out), weighting each sample by how close its depth is to the pixel's
// (no bleeding across edges), and darkens a copy of the frame with it. Bright pixels are left alone: flames, lamps,
// glowing magic and bloom are light sources, which ambient occlusion must not dim.
// Compiled offline into ao_blur_ps.h (see tools/shaders.bat).
//   c0 = (1 / width, 1 / height, width, height); c1, c2: see ao_common.hlsli
//   c3 = (strength 0..1, brightness where the occlusion starts to fade, brightness where it is gone, 0)

#include "ao_common.hlsli"

sampler2D Occlusion : register(s0);
sampler2D Depth : register(s1);
sampler2D Frame : register(s2);
float4 Screen : register(c0);
float4 Params : register(c3);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float4 color = tex2Dlod(Frame, float4(uv, 0, 0));
    float zc = LinearDepth(tex2Dlod(Depth, float4(uv, 0, 0)).r);
    float tolerance = 0.04 * zc + 1e-4;
    float sum = 0, weight = 0;
    [unroll] for (int y = -2; y < 2; ++y) {
        [unroll] for (int x = -2; x < 2; ++x) {
            float2 suv = uv + float2(x, y) * Screen.xy;
            float a = tex2Dlod(Occlusion, float4(suv, 0, 0)).r;
            float z = LinearDepth(tex2Dlod(Depth, float4(suv, 0, 0)).r);
            float w = saturate(1.0 - abs(z - zc) / tolerance) + 1e-3;
            sum += a * w;
            weight += w;
        }
    }
    float occ = sum / weight;
    // Brightness: luminance, or the strongest channel for saturated light (orange flames have a low luminance).
    float lum = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
    float bright = max(lum, 0.8 * max(color.r, max(color.g, color.b)));
    occ *= 1.0 - smoothstep(Params.y, Params.z, bright);
    return float4(color.rgb * (1.0 - occ * Params.x), color.a);
}
