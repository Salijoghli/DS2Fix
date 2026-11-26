// Contrast-adaptive sharpening (after AMD FidelityFX CAS, MIT licence), for DS2Fix's [PostFX] Sharpen.
// Compiled offline into sharpen_ps.h (see tools/shaders.bat); the DLL embeds the bytecode.
//   c0.xy = 1 / texture size, c0.z = sharpness (0..1), c0.w = blend with the original (0..1)

sampler2D Frame : register(s0);
float4 Params : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float2 t = Params.xy;
    float3 a = tex2D(Frame, uv + float2(-t.x, -t.y)).rgb;
    float3 b = tex2D(Frame, uv + float2(0, -t.y)).rgb;
    float3 c = tex2D(Frame, uv + float2(t.x, -t.y)).rgb;
    float3 d = tex2D(Frame, uv + float2(-t.x, 0)).rgb;
    float4 e4 = tex2D(Frame, uv);
    float3 e = e4.rgb;
    float3 f = tex2D(Frame, uv + float2(t.x, 0)).rgb;
    float3 g = tex2D(Frame, uv + float2(-t.x, t.y)).rgb;
    float3 h = tex2D(Frame, uv + float2(0, t.y)).rgb;
    float3 i = tex2D(Frame, uv + float2(t.x, t.y)).rgb;

    // Soft min/max over the cross plus the diagonals.
    float3 mn = min(min(min(d, e), min(f, b)), h);
    float3 mn2 = min(mn, min(min(a, c), min(g, i)));
    mn += mn2;
    float3 mx = max(max(max(d, e), max(f, b)), h);
    float3 mx2 = max(mx, max(max(a, c), max(g, i)));
    mx += mx2;

    // Less sharpening where the local contrast is already high.
    float3 amp = sqrt(saturate(min(mn, 2.0 - mx) / max(mx, 1e-4)));
    float peak = -1.0 / lerp(8.0, 5.0, Params.z);
    float3 w = amp * peak;
    float3 sharp = saturate(((b + d + f + h) * w + e) / (1.0 + 4.0 * w));
    return float4(lerp(e, sharp, Params.w), e4.a);
}
