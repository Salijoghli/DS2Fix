// Colour-blind filter (daltonization) for DS2Fix's [Vision] ColorBlind, fixes/postfx.cpp ColorFilter. The matrix comes
// from accvisuallogic.h Daltonize (simulation of the deficiency, the lost part moved into channels still seen) and is
// applied in linear light.
// Compiled offline into colorfilter_ps.h (see tools/shaders.bat); the DLL embeds the bytecode.
//   c0..c2  matrix rows (rgb weights)

sampler2D Frame : register(s0);
float4 M0 : register(c0);
float4 M1 : register(c1);
float4 M2 : register(c2);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float4 f = tex2D(Frame, uv);
    float3 c = pow(max(f.rgb, 0.0), 2.2);
    c = float3(dot(c, M0.rgb), dot(c, M1.rgb), dot(c, M2.rgb));
    return float4(pow(saturate(c), 1.0 / 2.2), f.a);
}
