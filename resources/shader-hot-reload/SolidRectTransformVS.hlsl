cbuffer TransformCB : register(b0)
{
    float4 row0;
    float4 row1;
    float4 row2;
    float4 row3;
};

struct VSInput
{
    float2 pos : ATTRIB0;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

PSInput main(VSInput input)
{
    PSInput output;
    float4 localPos = float4(input.pos.xy, 0.0f, 1.0f);
    output.pos = float4(
        dot(localPos, row0),
        dot(localPos, row1),
        dot(localPos, row2),
        dot(localPos, row3));
    output.uv = input.pos.xy;
    return output;
}
