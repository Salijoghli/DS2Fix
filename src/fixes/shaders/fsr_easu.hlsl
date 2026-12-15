// FSR 1 EASU (Edge Adaptive Spatial Upsampling) for DS2Fix's [Graphics] RenderScale, shader model 3.
// A port of FsrEasuF from AMD FidelityFX Super Resolution 1.0 (ffx_fsr1.h, MIT licence: fsr/LICENSE.txt) to D3D9:
// the same 12-tap kernel and the same maths in plain float, the four texture gathers replaced by 12 point fetches.
// Compiled offline into fsr_easu_ps.h (tools/shaders.bat); drawn with fullscreen_vs.hlsl.
//   s0     = the picture at the scene size (point sampled)
//   c1     = (1 / input width, 1 / input height, input width, input height)
//
// Tap layout round the texel f that holds the output pixel's position (pp = its offset from f's centre):
//     b c
//   e f g h
//   i j k l
//     n o

sampler2D Frame : register(s0);
float4 Con1 : register(c1);

float3 Tap(float2 base, float2 off) { return tex2Dlod(Frame, float4(base + off * Con1.xy, 0, 0)).rgb; }

// Luma times two, as FSR uses it for the edge direction.
float Luma(float3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }

// One bilinear quadrant's contribution to the edge direction and length (FsrEasuSetF).
//   a = above, b = left, c = centre, d = right, e = below.
void SetF(inout float2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE) {
    float dc = lD - lC;
    float cb = lC - lB;
    float lenX = max(abs(dc), abs(cb));
    lenX = 1.0 / max(lenX, 1.0 / 65536.0);
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = saturate(abs(dirX) * lenX);
    lenX *= lenX;
    len += lenX * w;
    float ec = lE - lC;
    float ca = lC - lA;
    float lenY = max(abs(ec), abs(ca));
    lenY = 1.0 / max(lenY, 1.0 / 65536.0);
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = saturate(abs(dirY) * lenY);
    lenY *= lenY;
    len += lenY * w;
}

// One tap of the filter (FsrEasuTapF): a Lanczos-like lobe stretched along the edge.
void TapF(inout float3 aC, inout float aW, float2 off, float2 dir, float2 len, float lob, float clp, float3 c) {
    float2 v;
    v.x = off.x * dir.x + off.y * dir.y;
    v.y = off.x * (-dir.y) + off.y * dir.x;
    v *= len;
    float d2 = v.x * v.x + v.y * v.y;
    d2 = min(d2, clp);
    float wB = (2.0 / 5.0) * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB;
    wA *= wA;
    wB = (25.0 / 16.0) * wB - (25.0 / 16.0 - 1.0);
    float w = wB * wA;
    aC += c * w;
    aW += w;
}

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float2 pp = uv * Con1.zw - 0.5;
    float2 fp = floor(pp);
    pp -= fp;
    float2 base = (fp + 0.5) * Con1.xy;  // centre of texel f

    float3 bC = Tap(base, float2(0, -1));
    float3 cC = Tap(base, float2(1, -1));
    float3 eC = Tap(base, float2(-1, 0));
    float3 fC = Tap(base, float2(0, 0));
    float3 gC = Tap(base, float2(1, 0));
    float3 hC = Tap(base, float2(2, 0));
    float3 iC = Tap(base, float2(-1, 1));
    float3 jC = Tap(base, float2(0, 1));
    float3 kC = Tap(base, float2(1, 1));
    float3 lC = Tap(base, float2(2, 1));
    float3 nC = Tap(base, float2(0, 2));
    float3 oC = Tap(base, float2(1, 2));

    float bL = Luma(bC), cL = Luma(cC), eL = Luma(eC), fL = Luma(fC), gL = Luma(gC), hL = Luma(hC);
    float iL = Luma(iC), jL = Luma(jC), kL = Luma(kC), lL = Luma(lC), nL = Luma(nC), oL = Luma(oC);

    // Direction and length of the edge, from the four bilinear quadrants round the position.
    float2 dir = 0;
    float len = 0;
    SetF(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    SetF(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    SetF(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    SetF(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);

    float2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = rsqrt(max(dirR, 1.0 / 32768.0));
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) / max(abs(dir.x), abs(dir.y));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = 1.0 / lob;

    float3 aC = 0;
    float aW = 0;
    TapF(aC, aW, float2(0, -1) - pp, dir, len2, lob, clp, bC);
    TapF(aC, aW, float2(1, -1) - pp, dir, len2, lob, clp, cC);
    TapF(aC, aW, float2(-1, 1) - pp, dir, len2, lob, clp, iC);
    TapF(aC, aW, float2(0, 1) - pp, dir, len2, lob, clp, jC);
    TapF(aC, aW, float2(0, 0) - pp, dir, len2, lob, clp, fC);
    TapF(aC, aW, float2(-1, 0) - pp, dir, len2, lob, clp, eC);
    TapF(aC, aW, float2(1, 1) - pp, dir, len2, lob, clp, kC);
    TapF(aC, aW, float2(2, 1) - pp, dir, len2, lob, clp, lC);
    TapF(aC, aW, float2(2, 0) - pp, dir, len2, lob, clp, hC);
    TapF(aC, aW, float2(1, 0) - pp, dir, len2, lob, clp, gC);
    TapF(aC, aW, float2(1, 2) - pp, dir, len2, lob, clp, oC);
    TapF(aC, aW, float2(0, 2) - pp, dir, len2, lob, clp, nC);

    // Deringing: clamp to the 2x2 texels round the position.
    float3 mn = min(min(fC, gC), min(jC, kC));
    float3 mx = max(max(fC, gC), max(jC, kC));
    float3 c = min(mx, max(mn, aC / aW));
    return float4(c, 1.0);
}
