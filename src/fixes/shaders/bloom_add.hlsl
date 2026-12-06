// Bloom above 1x (src/bloomlogic.h ExtraBloom), drawn right after the game's HDR final pass into the target it drew,
// from the bloom texture it sampled, with a screen blend (SRCBLEND INVDESTCOLOR, DESTBLEND ONE: bloomlogic::Screen).
// The knee works on the brightest channel and scales all three alike, so the glow keeps the bloom's colour; the part
// all three channels share (white) then goes through its own knee (bloomlogic::LimitWhite).
//   c0.x  the game's bloom scale this frame (its bloom texture times this = what the game added)
//   c0.y  extra = [PostFX] Bloom - 1
//   c0.z  cap = bloomlogic::Cap(extra), c0.w = extra / cap
//   c1.x  white cap, c1.y = 1 / white cap
sampler2D bloomTex : register(s0);
float4 p : register(c0);
float4 q : register(c1);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float3 x = max(tex2D(bloomTex, uv).rgb * p.x, 0);
    float m = max(max(x.r, x.g), x.b);
    float e = p.z * (1 - exp(-m * p.w));
    float3 c = x * (e / max(m, 1e-5));
    float w = min(min(c.r, c.g), c.b);
    float d = w - q.x * (1 - exp(-w * q.y));
    return float4(c - d, 0);
}
