struct VSInput
{
    float2 pos : ATTRIB0;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

cbuffer TransformCB : register(b0)
{
    float2 offset; // x, y 位置
    float2 scale;  // 幅・高さ
    float2 screenSize;
};

PSInput main(VSInput input)
{
    PSInput output;

    // Composition -> View: viewPos = input.pos * scale + offset
    float2 pos = input.pos * scale + offset;
    float2 ndc = pos / screenSize * 2.0f - float2(1.0f, 1.0f);
    ndc.y = -ndc.y; // Y軸反転

    output.pos = float4(ndc, 0.0f, 1.0f);
    output.uv = input.pos;
    return output;
}
