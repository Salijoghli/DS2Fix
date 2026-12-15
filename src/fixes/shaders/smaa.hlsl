// SMAA 1x for DS2Fix's [PostFX] Antialiasing = SMAA (fixes/postfx.cpp Smaa): the three passes of the reference
// implementation (smaa/SMAA.hlsl, Jimenez et al., MIT licence, see smaa/LICENSE.txt), on the 3D picture after the
// game's tonemap and before the HUD. Luma edge detection on the gamma-space picture, preset High.
// Compiled offline into smaa_*_vs.h / smaa_*_ps.h (tools/shaders.bat; one entry point each, /E):
//   EdgeVS / EdgePS        colour copy -> edges (rg)
//   WeightVS / WeightPS    edges + area / search textures -> blending weights (rgba)
//   BlendVS / BlendPS      colour copy + weights -> the picture
// Vertex shaders take DS2Fix's clip-space quad (postfx DrawClipQuad):
//   VS c0.xy = (-1 / width, 1 / height): D3D9's half-pixel shift. VS and PS c1 = (1 / width, 1 / height, width, height).
// Samplers: s0 colour (or edges) linear, s1 area / weights linear, s2 search point; all clamped, no sRGB.

float4 HalfPixel : register(c0);
float4 RtMetrics : register(c1);
#define SMAA_RT_METRICS RtMetrics
#define SMAA_HLSL_3
#define SMAA_PRESET_HIGH
#include "smaa/SMAA.hlsl"

sampler2D Tex0 : register(s0);
sampler2D Tex1 : register(s1);
sampler2D Tex2 : register(s2);

struct EdgeOut {
    float4 pos : POSITION;
    float2 uv : TEXCOORD0;
    float4 o0 : TEXCOORD1;
    float4 o1 : TEXCOORD2;
    float4 o2 : TEXCOORD3;
};
EdgeOut EdgeVS(float4 pos : POSITION, float2 uv : TEXCOORD0) {
    EdgeOut o;
    o.pos = float4(pos.xy + HalfPixel.xy, 0.0, 1.0);
    o.uv = uv;
    float4 off[3];
    SMAAEdgeDetectionVS(uv, off);
    o.o0 = off[0];
    o.o1 = off[1];
    o.o2 = off[2];
    return o;
}
float4 EdgePS(float2 uv : TEXCOORD0, float4 o0 : TEXCOORD1, float4 o1 : TEXCOORD2, float4 o2 : TEXCOORD3) : COLOR0 {
    float4 off[3] = {o0, o1, o2};
    return float4(SMAALumaEdgeDetectionPS(uv, off, Tex0), 0.0, 0.0);
}

struct WeightOut {
    float4 pos : POSITION;
    float2 uv : TEXCOORD0;
    float2 pix : TEXCOORD1;
    float4 o0 : TEXCOORD2;
    float4 o1 : TEXCOORD3;
    float4 o2 : TEXCOORD4;
};
WeightOut WeightVS(float4 pos : POSITION, float2 uv : TEXCOORD0) {
    WeightOut o;
    o.pos = float4(pos.xy + HalfPixel.xy, 0.0, 1.0);
    o.uv = uv;
    float4 off[3];
    SMAABlendingWeightCalculationVS(uv, o.pix, off);
    o.o0 = off[0];
    o.o1 = off[1];
    o.o2 = off[2];
    return o;
}
float4 WeightPS(float2 uv : TEXCOORD0, float2 pix : TEXCOORD1, float4 o0 : TEXCOORD2, float4 o1 : TEXCOORD3,
                float4 o2 : TEXCOORD4) : COLOR0 {
    float4 off[3] = {o0, o1, o2};
    return SMAABlendingWeightCalculationPS(uv, pix, off, Tex0, Tex1, Tex2, float4(0.0, 0.0, 0.0, 0.0));
}

struct BlendOut {
    float4 pos : POSITION;
    float2 uv : TEXCOORD0;
    float4 o0 : TEXCOORD1;
};
BlendOut BlendVS(float4 pos : POSITION, float2 uv : TEXCOORD0) {
    BlendOut o;
    o.pos = float4(pos.xy + HalfPixel.xy, 0.0, 1.0);
    o.uv = uv;
    SMAANeighborhoodBlendingVS(uv, o.o0);
    return o;
}
float4 BlendPS(float2 uv : TEXCOORD0, float4 o0 : TEXCOORD1) : COLOR0 {
    return SMAANeighborhoodBlendingPS(uv, o0, Tex0, Tex1);
}
