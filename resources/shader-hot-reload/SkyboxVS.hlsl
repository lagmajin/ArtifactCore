    struct VSOut
    {
        float4 pos : SV_POSITION;
        float3 dir : TEXCOORD0;
    };
    cbuffer SkyboxCB : register(b0)
    {
        float4x4 g_InvViewProj;
        float4 g_Settings;
    };
    VSOut main(uint vI : SV_VERTEXID)
    {
        VSOut Out;
        float2 pos = float2((vI == 2) ? 3.0 : -1.0, (vI == 1) ? 3.0 : -1.0);
        Out.pos = float4(pos, 0.0, 1.0);
        float4 unprojected = mul(g_InvViewProj, float4(pos, 0.0, 1.0));
        Out.dir = normalize(unprojected.xyz / unprojected.w);
        return Out;
    }
