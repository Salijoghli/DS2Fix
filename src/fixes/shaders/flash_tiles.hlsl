// Flash reduction, step 1 (fixes/postfx.cpp FlashLimit, accvisuallogic.h): the luma of one tile of the frame, from a
// quarter-size copy, as the average of a 4 x 4 grid of bilinear taps spread over the tile.
// Compiled offline into flash_tiles_ps.h (see tools/shaders.bat).
//   c0.xy  one tile in texture coordinates (1 / tiles across, 1 / tiles down)

sampler2D Frame : register(s0);
float4 Tile : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float3 sum = 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            sum += tex2D(Frame, uv + (float2(x, y) - 1.5) * 0.25 * Tile.xy).rgb;
    float l = dot(sum / 16.0, float3(0.2126, 0.7152, 0.0722));
    return float4(l, l, l, 1);
}
