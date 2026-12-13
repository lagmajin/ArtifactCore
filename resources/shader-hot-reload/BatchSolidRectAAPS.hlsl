struct PSInput {
    float4 pos   : SV_POSITION;
    float4 color : COLOR0;
    float2 uv    : TEXCOORD0;
};
float4 main(PSInput input) : SV_TARGET
{
    float dx = min(input.uv.x, 1.0 - input.uv.x);
    float dy = min(input.uv.y, 1.0 - input.uv.y);
    float d  = min(dx, dy);
    float2 fw = fwidth(input.uv);
    float edgeWidth = max(fw.x, fw.y);
    if (d < edgeWidth) {
        float alpha = d / edgeWidth;
        return float4(input.color.rgb * alpha, input.color.a * alpha);
    }
    return input.color;
}
