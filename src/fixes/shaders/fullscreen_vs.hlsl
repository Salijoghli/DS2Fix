// Full-screen quad vertex shader for DS2Fix's ps_3_0 passes (D3D9 doesn't allow ps_3_0 with pre-transformed vertices).
// Compiled offline into fullscreen_vs.h (see tools/shaders.bat).
//   Input: clip-space corners (-1..1) with texture coordinates.
//   c0.xy = (-1 / width, 1 / height): D3D9's half-pixel shift, so pixel centres sample texel centres.

float4 Offset : register(c0);

struct VsOut {
    float4 pos : POSITION;
    float2 uv : TEXCOORD0;
};

VsOut main(float4 pos : POSITION, float2 uv : TEXCOORD0) {
    VsOut o;
    o.pos = float4(pos.xy + Offset.xy, 0.0, 1.0);
    o.uv = uv;
    return o;
}
