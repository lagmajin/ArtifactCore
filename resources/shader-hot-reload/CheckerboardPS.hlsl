    cbuffer ViewerHelperCB : register(b1)
    {
        float tileSize;
        float thickness;
        float2 padding;
        float4 color1;
        float4 color2;
    };

    struct PSInput
    {
        float4 pos : SV_POSITION;
    };

    float4 main(PSInput input) : SV_TARGET
    {
        // Using SV_POSITION which is in pixels
        float2 tile = floor(input.pos.xy / tileSize);
        float checker = fmod(tile.x + tile.y, 2.0);
        return lerp(color1, color2, checker);
    }
