// Centre dot ([Vision] CenterDot, fixes/postfx.cpp CenterDot): a white dot with a thin dark rim, anti-aliased, drawn
// on a small quad whose texture coordinates are the pixel offsets from the dot's centre. Output is premultiplied
// (blend ONE, INVSRCALPHA).
// Compiled offline into dot_ps.h (see tools/shaders.bat).
//   c0.x radius (pixels), c0.y rim width (pixels), c0.z opacity (0..1)

float4 Params : register(c0);

float4 main(float2 p : TEXCOORD0) : COLOR0 {
    float d = length(p);
    float disc = saturate(Params.x + 0.5 - d);
    float outer = saturate(Params.x + Params.y + 0.5 - d);
    float a = (disc + (outer - disc) * 0.6) * Params.z;
    return float4(disc * Params.z, disc * Params.z, disc * Params.z, a);
}
