// Flash reduction, step 2 (accvisuallogic.h Gain): the scale for each pixel of the frame, from the tiles' luma and
// adapted levels (bilinear between tiles). Drawn with a multiplying blend (frame * output), so the frame needs no copy.
// Compiled offline into flash_apply_ps.h (see tools/shaders.bat).
//   s0 the tiles' luma this frame, s1 their adapted levels (both linear filtered)
//   c0.x  rise: how much brighter than its adapted level a tile may be

sampler2D Luma : register(s0);
sampler2D Adapted : register(s1);
float4 Params : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float l = tex2D(Luma, uv).r;
    float allowed = saturate(tex2D(Adapted, uv).r) + Params.x;
    float g = (l > allowed && l > 0.001) ? allowed / l : 1.0;
    return float4(g, g, g, 1);
}
