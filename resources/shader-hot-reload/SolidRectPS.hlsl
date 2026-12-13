
cbuffer ColorBuffer : register(b0)
{
    float4 uColor; // 外部から指定するRGBAカラー
};

struct PS_INPUT
{
    float4 Position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

float4 main(PS_INPUT input) : SV_TARGET
{
    // Local UV is 0.0 to 1.0 from VSInput pos in drawSolidRectTransformVSSource.
    // However, drawSolidRectVSSource does not output uv.
    // To be safe and compatible with both, we check if fwidth works well.
    // If uv is 0, derivatives are 0, alpha is 1.0.
    float dx = min(input.uv.x, 1.0 - input.uv.x);
    float dy = min(input.uv.y, 1.0 - input.uv.y);
    float d = min(dx, dy);

    float2 fw = fwidth(input.uv);
    float edgeWidth = max(fw.x, fw.y);

    if (d < edgeWidth) {
        float alpha = d / edgeWidth;
        return float4(uColor.rgb, uColor.a * alpha);
    }

    return uColor;
}
