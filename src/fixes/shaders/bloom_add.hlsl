// Bloom above 1x with a soft knee (src/bloomlogic.h ExtraGlow), drawn additively (ONE, ONE) right after the game's HDR
// final pass into the target it drew, from the bloom texture it sampled.
//   c0.x  the game's bloom scale this frame (its bloom texture times this = what the game added)
//   c0.y  extra = [PostFX] Bloom - 1
//   c0.z  knee (output units), c0.w = 1 / knee
sampler2D bloomTex : register(s0);
float4 p : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float3 x = max(tex2D(bloomTex, uv).rgb * p.x, 0);
    return float4(p.y * p.z * (1 - exp(-x * p.w)), 0);
}
