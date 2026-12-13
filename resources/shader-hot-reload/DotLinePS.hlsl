cbuffer DotLineCB : register(b1)
{
    float thickness;
    float spacing;
    float2 padding;
};

struct PSInput
{
    float4 pos   : SV_POSITION;
    float4 color : COLOR0;
    float  dist  : DISTANCE0;
};

float4 main(PSInput input) : SV_TARGET
{
    float pattern = thickness + spacing;
    if (fmod(input.dist, pattern) > thickness)
        discard;
    return input.color;
}
