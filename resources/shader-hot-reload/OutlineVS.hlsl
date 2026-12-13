cbuffer TransformCB : register(b0)
{
    float2 offset;     // 矩形の位置オフセット
    float2 scale;      // 幅・高さ
    float2 screenSize; // 画面サイズ
};

struct VSInput
{
    float2 pos : ATTRIB0;
    float4 color : ATTRIB1;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float4 color : COLOR0;
    float2 uv  : TEXCOORD0;
};

PSInput main(VSInput input)
{
    PSInput output;
    // offset + pos * scale でワールド座標に変換
    float2 worldPos = offset + input.pos * scale;
    float2 ndc = worldPos / screenSize * 2.0f - float2(1.0f, 1.0f);
    ndc.y = -ndc.y;
    output.pos = float4(ndc, 0, 1);
    output.color = input.color;
    output.uv = input.pos;
    return output;
}
