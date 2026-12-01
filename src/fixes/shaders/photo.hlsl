// Photo mode looks (menu/photomode.cpp, fixes/postfx.cpp PhotoFilter): one generic grade whose constants each filter
// sets (black and white, sepia, warm, cold, noir, vivid, faded film, teal and orange, cel, clarity), plus the
// brightness / contrast / saturation adjustments and the vignette.
// Compiled offline into photo_ps.h (see tools/shaders.bat); the DLL embeds the bytecode.
//   c0..c2  colour matrix rows (rgb weights, w = offset)
//   c3      x contrast, y contrast pivot, z lifted blacks (0..1), w brightness
//   c4      rgb shadow tint, w split toning amount
//   c5      rgb highlight tint, w posterize levels (0 = off)
//   c6      x clarity amount, y vignette strength, zw one pixel (1 / width, 1 / height)
//   c7      x posterize blend (0..1)

sampler2D Frame : register(s0);
float4 M0 : register(c0);
float4 M1 : register(c1);
float4 M2 : register(c2);
float4 Tone : register(c3);
float4 Shadow : register(c4);
float4 High : register(c5);
float4 Misc : register(c6);
float4 Post : register(c7);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float3 c = tex2D(Frame, uv).rgb;
    // Clarity: local contrast against a small cross blur (2 pixels out).
    float2 o = Misc.zw * 2.0;
    float3 blur = (tex2D(Frame, uv + float2(o.x, 0)).rgb + tex2D(Frame, uv - float2(o.x, 0)).rgb +
                   tex2D(Frame, uv + float2(0, o.y)).rgb + tex2D(Frame, uv - float2(0, o.y)).rgb) * 0.25;
    c = c + (c - blur) * Misc.x;
    c = float3(dot(c, M0.rgb) + M0.w, dot(c, M1.rgb) + M1.w, dot(c, M2.rgb) + M2.w);
    float l = saturate(dot(c, float3(0.2126, 0.7152, 0.0722)));
    c += lerp(Shadow.rgb, High.rgb, l) * Shadow.w;
    c = (c - Tone.y) * Tone.x + Tone.y;
    c = c * (1.0 - Tone.z) + Tone.z;
    c = saturate(c * Tone.w);
    float3 p = c * High.w + 0.5;
    p = (p - frac(p)) / max(High.w, 1.0);
    c = lerp(c, p, Post.x);
    float2 d = (uv - 0.5) * 2.0;
    c *= 1.0 - Misc.y * smoothstep(0.45, 1.45, length(d));
    return float4(c, 1.0);
}
