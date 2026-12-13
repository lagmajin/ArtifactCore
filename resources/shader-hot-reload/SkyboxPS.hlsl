    struct PSIn
    {
        float4 pos : SV_POSITION;
        float3 dir : TEXCOORD0;
    };
    TextureCube g_envMap : register(t0);
    SamplerState g_sampler : register(s0);
    cbuffer SkyboxCB : register(b0)
    {
        float4x4 g_InvViewProj;
        float4 g_Settings;
    };
    float4 main(PSIn input) : SV_TARGET
    {
        float angle = g_Settings.y;
        float2 rotation = float2(cos(angle), sin(angle));
        float3 direction = normalize(input.dir);
        direction = float3(direction.x * rotation.x - direction.z * rotation.y,
                           direction.y,
                           direction.x * rotation.y + direction.z * rotation.x);
        return float4(g_envMap.SampleLevel(g_sampler, direction, 0.0).rgb *
                      max(g_Settings.x, 0.0), 1.0);
    }
