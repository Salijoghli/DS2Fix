// Flash reduction, step 3 (accvisuallogic.h Adapt): each tile's adapted level drops to the tile's luma at once and
// rises toward it by `rate` of the way per frame.
// Compiled offline into flash_adapt_ps.h (see tools/shaders.bat).
//   s0 the tiles' luma this frame, s1 the adapted levels so far (same size, point sampled)
//   c0.x  rate (0..1; 1 = start over from this frame, whatever the old level was)

sampler2D Luma : register(s0);
sampler2D Adapted : register(s1);
float4 Params : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float l = tex2D(Luma, uv).r;
    float a = tex2D(Adapted, uv).r;
    float n = (l <= a || Params.x >= 1.0) ? l : a + (l - a) * Params.x;
    return float4(n, n, n, 1);
}
