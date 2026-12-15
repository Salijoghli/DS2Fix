// FSR 1 RCAS (Robust Contrast Adaptive Sharpening) for DS2Fix's [Graphics] RenderScale, after EASU.
// A port of FsrRcasF from AMD FidelityFX Super Resolution 1.0 (ffx_fsr1.h, MIT licence: fsr/LICENSE.txt) to D3D9
// shader model 3, float maths, without the optional noise removal.
// Compiled offline into fsr_rcas_ps.h (tools/shaders.bat); drawn with fullscreen_vs.hlsl.
//   s0   = the upscaled picture (point sampled)
//   c0.xy = 1 / texture size, c0.z = sharpness as a linear amount (exp2(-stops): 1 = strongest)

sampler2D Frame : register(s0);
float4 Params : register(c0);

#define FSR_RCAS_LIMIT (0.25 - (1.0 / 16.0))

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float2 t = Params.xy;
    //    b
    //  d e f
    //    h
    float3 b = tex2Dlod(Frame, float4(uv + float2(0, -t.y), 0, 0)).rgb;
    float3 d = tex2Dlod(Frame, float4(uv + float2(-t.x, 0), 0, 0)).rgb;
    float4 e4 = tex2Dlod(Frame, float4(uv, 0, 0));
    float3 e = e4.rgb;
    float3 f = tex2Dlod(Frame, float4(uv + float2(t.x, 0), 0, 0)).rgb;
    float3 h = tex2Dlod(Frame, float4(uv + float2(0, t.y), 0, 0)).rgb;

    float3 mn4 = min(min(b, d), min(f, h));
    float3 mx4 = max(max(b, d), max(f, h));
    // The lobe that would just reach 0 or 1 at the neighbourhood's min / max: the strongest sharpening that doesn't clip.
    float3 hitMin = min(mn4, e) / max(4.0 * mx4, 1.0 / 65536.0);
    float3 hitMax = (1.0 - max(mx4, e)) / min(4.0 * mn4 - 4.0, -1.0 / 65536.0);
    float3 lobeRGB = max(-hitMin, hitMax);
    float lobe = max(-FSR_RCAS_LIMIT, min(max(lobeRGB.r, max(lobeRGB.g, lobeRGB.b)), 0.0)) * Params.z;
    float rcpL = 1.0 / (4.0 * lobe + 1.0);
    float3 c = (lobe * (b + d + f + h) + e) * rcpL;
    return float4(saturate(c), e4.a);
}
