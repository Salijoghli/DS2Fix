// Shared by ao.hlsl and ao_blur.hlsl: the engine's depth buffer to view space.
//   c1.xy = (tan(fovX / 2), tan(fovY / 2))
//   c2 = (A, B, C, D): view depth = (A * d + B) / (C * d + D) for a depth buffer value d; set by the DLL for the
//        buffer's encoding: view depth itself (1, 0, 0, 1), view depth / far (far, 0, 0, 1), or post-projection
//        z / w (0, near * Q, -1, Q) with Q = far / (far - near)

float4 Proj : register(c1);
float4 Linearize : register(c2);

float LinearDepth(float d) { return (Linearize.x * d + Linearize.y) / max(Linearize.z * d + Linearize.w, 1e-6); }

float3 ViewPos(float2 uv, float z) {
    return float3((uv.x * 2.0 - 1.0) * Proj.x * z, (1.0 - uv.y * 2.0) * Proj.y * z, z);
}
