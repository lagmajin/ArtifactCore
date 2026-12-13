Texture2D<float4> SrcTex : register(t0);
Texture2D<float4> DstTex : register(t1);
RWTexture2D<float4> OutTex : register(u0);

cbuffer BlendParams : register(b0)
{
    float opacity;
    uint blendMode;
    float2 _pad;
    uint displayMode;
    uint displayComponentY;
    uint displayComponentZ;
    uint _displayPad;
    uint2 dispatchOrigin;
    uint2 dispatchExtent;
};

#define CHECK_BOUNDS \
    uint outWidth, outHeight; \
    OutTex.GetDimensions(outWidth, outHeight); \
    uint2 pixelCoord = id.xy + dispatchOrigin; \
    if (id.x >= dispatchExtent.x || id.y >= dispatchExtent.y || \
        pixelCoord.x >= outWidth || pixelCoord.y >= outHeight) return;

#define LOAD_BLEND_PIXELS \
    CHECK_BOUNDS \
    float4 src = (SrcTex[pixelCoord]).bgra; \
    float4 dst = (DstTex[pixelCoord]).bgra; \
    float srcA = saturate(src.a * opacity); \
    float3 srcRGB = src.rgb * srcA; \
    float3 srcColor = src.rgb; \
    float3 dstColor = dst.rgb / max(dst.a, 1e-6); \
    if (srcA <= 0.0001) { OutTex[pixelCoord] = (dst).bgra; return; } \
    if (dst.a <= 0.0001) { OutTex[pixelCoord] = (float4(srcRGB, srcA)).bgra; return; }

#define LOAD_NORMAL_BLEND_PIXELS \
    uint outWidth, outHeight; \
    OutTex.GetDimensions(outWidth, outHeight); \
    uint2 pixelCoord = id.xy + dispatchOrigin; \
    if (id.x >= dispatchExtent.x || id.y >= dispatchExtent.y || \
        pixelCoord.x >= outWidth || pixelCoord.y >= outHeight) return; \
    float4 src = (SrcTex[pixelCoord]).bgra; \
    float4 dst = (DstTex[pixelCoord]).bgra; \
    float srcA = saturate(src.a * opacity); \
    float3 srcRGB = src.rgb * srcA; \
    if (srcA <= 0.0001) { OutTex[pixelCoord] = (dst).bgra; return; } \
    if (dst.a <= 0.0001) { OutTex[pixelCoord] = (float4(srcRGB, srcA)).bgra; return; }

float OutAlpha(float srcAlpha, float dstAlpha)
{
    return srcAlpha + dstAlpha * (1.0 - srcAlpha);
}

float3 ComposeBlend(float3 srcStraight, float srcAlpha, float3 dstPremul, float dstAlpha, float3 blendedStraight)
{
    return dstPremul * (1.0 - srcAlpha) +
           (blendedStraight * dstAlpha + srcStraight * (1.0 - dstAlpha)) * srcAlpha;
}

[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID)
{
    LOAD_NORMAL_BLEND_PIXELS
    float3 blended = srcRGB + dst.rgb * (1.0 - srcA);
    float outA = srcA + dst.a * (1.0 - srcA);
    OutTex[pixelCoord] = (float4(blended, outA)).bgra;
}
