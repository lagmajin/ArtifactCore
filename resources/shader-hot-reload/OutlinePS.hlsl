struct PSInput
{
    float4 pos : SV_POSITION;
    float4 color : COLOR0;
    float2 uv  : TEXCOORD0;
};

cbuffer OutlineParams : register(b1)
{
    float outlineThickness; // アウトラインの太さ (0.0-1.0 のUV空間)
};

float4 main(PSInput input) : SV_TARGET
{
    // UV座標の端からの距離を計算
    float dx = min(input.uv.x, 1.0 - input.uv.x);
    float dy = min(input.uv.y, 1.0 - input.uv.y);
    float distToEdge = min(dx, dy);

    // エッジ幅を計算（アンチエイリアス用）
    float2 fw = fwidth(input.uv);
    float edgeWidth = max(fw.x, fw.y) * 2.0;

    // アウトライン内かどうかを判定
    float innerEdge = outlineThickness - edgeWidth;
    float outerEdge = outlineThickness + edgeWidth;

    float outlineAlpha = 1.0 - smoothstep(innerEdge, outerEdge, distToEdge);

    // アウトラインの外側は透明に
    if (distToEdge > outlineThickness + edgeWidth * 2.0) {
        discard;
    }

    float4 result = input.color;
    result.a *= outlineAlpha;
    return result;
}
