cbuffer TransformCB : register(b0)
{
    float2 offset;
    float2 scale;
    float2 screenSize;
};

struct VSInput
{
    float2 pos   : ATTRIB0;
    float4 color : ATTRIB1;
    float  dist  : ATTRIB2;
};

struct PSInput
{
    float4 pos   : SV_POSITION;
    float4 color : COLOR0;
    float  dist  : DISTANCE0;
};

PSInput main(VSInput input)
{
    PSInput output;
    float2 pos = input.pos + offset;
    float2 ndc = (pos / screenSize) * 2.0f - float2(1.0f, 1.0f);
    ndc.y = -ndc.y;
    output.pos   = float4(ndc, 0.0f, 1.0f);
    output.color = input.color;
    output.dist  = input.dist;
    return output;
}
