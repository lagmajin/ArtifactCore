module;
#include <utility>
#include <cstring>
#include <string>
#include <algorithm>
#include <cmath>
#include <DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h>
#include <DiligentCore/Common/interface/RefCntAutoPtr.hpp>
#include <QDebug>

module Graphics.LayerBlendPipeline;

import Core.ArtifactString;
import Graphics.Shader.Compute.HLSL.MatteTrack;

namespace ArtifactCore {

namespace {

float sanitizeBlendOpacity(const float opacity)
{
    return std::isfinite(opacity) ? std::clamp(opacity, 0.0f, 1.0f) : 1.0f;
}

void sanitizeMatteOpacities(MatteTrackParams& params)
{
    params.matteOpacity0 = sanitizeBlendOpacity(params.matteOpacity0);
    params.matteOpacity1 = sanitizeBlendOpacity(params.matteOpacity1);
    params.matteOpacity2 = sanitizeBlendOpacity(params.matteOpacity2);
}

// Hot-reload override file names are Blend_<Mode>.hlsl, indexed by the
// BlendMode enum order (Layer.Blend); keep in sync with that enum.
const char* blendModeHotReloadName(BlendMode mode)
{
    static const char* const kBlendModeNames[] = {
        "Normal", "Add", "Subtract", "Multiply", "Screen", "Overlay", "Darken",
        "Lighten", "ColorDodge", "ColorBurn", "HardLight", "SoftLight",
        "Difference", "Exclusion", "Hue", "Saturation", "Color", "Luminosity",
        "LinearBurn", "Divide", "PinLight", "VividLight", "LinearLight",
        "HardMix", "Dissolve", "DancingDissolve", "ClassicColorBurn",
        "LinearDodge", "ClassicColorDodge", "ClassicDifference",
        "StencilAlpha", "StencilLuma", "SilhouetteAlpha", "SilhouetteLuma",
    };
    const int index = static_cast<int>(mode);
    return (index >= 0 && index < static_cast<int>(std::size(kBlendModeNames)))
        ? kBlendModeNames[index]
        : "Unknown";
}

}

struct LayerBlendPipeline::Impl
{
    Diligent::RefCntAutoPtr<Diligent::IBuffer> pBlendCB_;
    Diligent::RefCntAutoPtr<Diligent::IBuffer> pMatteTrackCB_;
    Diligent::RefCntAutoPtr<Diligent::IBuffer> pPointwiseParamsCB_;
};

LayerBlendPipeline::LayerBlendPipeline(SharedPtr<GpuContext> context)
    : context_(std::move(context)), pImpl_(new Impl())
{
}

LayerBlendPipeline::~LayerBlendPipeline()
{
    delete pImpl_;
}

bool LayerBlendPipeline::initialize()
{
 if (!createConstantBuffer()) return false;
 if (!createExecutors()) return false;
 const bool matteTrackReady = createMatteTrackExecutor();
 if (!matteTrackReady) {
  qWarning() << "[LayerBlendPipeline] standard blend ready without track matte capability";
 }
 qDebug() << "[LayerBlendPipeline] Initialized with" << executors_.size()
          << "blend modes; matteTrackReady=" << matteTrackReady;
 return ready();
}

bool LayerBlendPipeline::createConstantBuffer()
{
 if (!context_) return false;
 auto pDevice = context_->RenderDevice();
 if (!pDevice) return false;

 BufferDesc buffDesc;
 buffDesc.Name           = "BlendParams CB";
 buffDesc.Usage          = USAGE_DYNAMIC;
 buffDesc.Size           = sizeof(BlendParams);
 buffDesc.BindFlags      = BIND_UNIFORM_BUFFER;
 // [Fix 1] USAGE_DYNAMIC には CPU_ACCESS_WRITE が必須
 buffDesc.CPUAccessFlags = CPU_ACCESS_WRITE;

  pDevice->CreateBuffer(buffDesc, nullptr, &pImpl_->pBlendCB_);
  if (!pImpl_->pBlendCB_) {
   qWarning() << "[LayerBlendPipeline] Failed to create constant buffer";
   return false;
  }

  BufferDesc mtDesc;
  mtDesc.Name           = "MatteTrackParams CB";
  mtDesc.Usage          = USAGE_DYNAMIC;
  mtDesc.Size           = sizeof(MatteTrackParams);
  mtDesc.BindFlags      = BIND_UNIFORM_BUFFER;
  mtDesc.CPUAccessFlags = CPU_ACCESS_WRITE;
  pDevice->CreateBuffer(mtDesc, nullptr, &pImpl_->pMatteTrackCB_);
  if (!pImpl_->pMatteTrackCB_) {
   qWarning() << "[LayerBlendPipeline] Failed to create optional matte track constant buffer";
  }

  return true;
}

bool LayerBlendPipeline::createExecutors()
{
 static ShaderResourceVariableDesc crossfadeVars[] = {
  {SHADER_TYPE_COMPUTE, "BlendParams", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "SrcTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "DstTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "OutTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}
 };
 crossfadeExecutor_ = std::make_unique<ComputeExecutor>(*context_);
 ComputePipelineDesc crossfadeDesc;
 crossfadeDesc.name = "Virtual Transition Crossfade PSO";
 crossfadeDesc.shaderSource = crossfadeShaderText.constData();
 crossfadeDesc.entryPoint = "main";
 crossfadeDesc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
 crossfadeDesc.variables = crossfadeVars;
 crossfadeDesc.variableCount = 4;
 crossfadeDesc.hotReloadFileName = "BlendCrossfade.hlsl";
 crossfadeDesc.defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
 if (!crossfadeExecutor_->build(crossfadeDesc) ||
     !crossfadeExecutor_->createShaderResourceBinding(true)) {
  qWarning() << "[LayerBlendPipeline] virtual transition crossfade PSO build failed";
  crossfadeExecutor_.reset();
 }

 static ShaderResourceVariableDesc layerToFloatVars[] = {
  {SHADER_TYPE_COMPUTE, "BlendParams", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "SrcTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "OutTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}
 };
 layerToFloatExecutor_ = std::make_unique<ComputeExecutor>(*context_);
 ComputePipelineDesc layerToFloatDesc;
 layerToFloatDesc.name = "LayerToFloat PSO";
 layerToFloatDesc.shaderSource = layerToFloatShaderText.constData();
 layerToFloatDesc.entryPoint = "main";
 layerToFloatDesc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
 layerToFloatDesc.variables = layerToFloatVars;
 layerToFloatDesc.variableCount = 3;
 layerToFloatDesc.hotReloadFileName = "BlendLayerToFloat.hlsl";
 layerToFloatDesc.defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
 if (!layerToFloatExecutor_->build(layerToFloatDesc) ||
     !layerToFloatExecutor_->createShaderResourceBinding(true)) {
  qWarning() << "[LayerBlendPipeline] layer-to-float conversion PSO build failed";
  layerToFloatExecutor_.reset();
 }

 static ShaderResourceVariableDesc bgraAccumulatorToStraightRgbaVars[] = {
  {SHADER_TYPE_COMPUTE, "SrcTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "OutTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}
 };
 bgraAccumulatorToStraightRgbaExecutor_ =
     std::make_unique<ComputeExecutor>(*context_);
 ComputePipelineDesc bgraAccumulatorToStraightRgbaDesc;
 bgraAccumulatorToStraightRgbaDesc.name = "BGRA Accumulator Presentation PSO";
 bgraAccumulatorToStraightRgbaDesc.shaderSource =
     bgraAccumulatorToStraightRgbaShaderText.constData();
 bgraAccumulatorToStraightRgbaDesc.entryPoint = "main";
 bgraAccumulatorToStraightRgbaDesc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
 bgraAccumulatorToStraightRgbaDesc.variables = bgraAccumulatorToStraightRgbaVars;
 bgraAccumulatorToStraightRgbaDesc.variableCount = 2;
 bgraAccumulatorToStraightRgbaDesc.hotReloadFileName = "BlendBgraToStraight.hlsl";
 bgraAccumulatorToStraightRgbaDesc.defaultVariableType =
     SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
 if (!bgraAccumulatorToStraightRgbaExecutor_->build(
         bgraAccumulatorToStraightRgbaDesc) ||
     !bgraAccumulatorToStraightRgbaExecutor_->createShaderResourceBinding(true)) {
  qWarning() << "[LayerBlendPipeline] BGRA accumulator presentation PSO build failed";
  bgraAccumulatorToStraightRgbaExecutor_.reset();
 }

 static ShaderResourceVariableDesc clearRegionVars[] = {
  {SHADER_TYPE_COMPUTE, "BlendParams", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "OutTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}
 };
 clearRegionExecutor_ = std::make_unique<ComputeExecutor>(*context_);
 ComputePipelineDesc clearRegionDesc;
 clearRegionDesc.name = "Clear Compute Region PSO";
 clearRegionDesc.shaderSource = clearRegionShaderText.constData();
 clearRegionDesc.entryPoint = "main";
 clearRegionDesc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
 clearRegionDesc.variables = clearRegionVars;
 clearRegionDesc.variableCount = 2;
 clearRegionDesc.hotReloadFileName = "BlendClearRegion.hlsl";
 clearRegionDesc.defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
 if (!clearRegionExecutor_->build(clearRegionDesc) ||
     !clearRegionExecutor_->createShaderResourceBinding(true)) {
  qWarning() << "[LayerBlendPipeline] clear-region PSO build failed";
  clearRegionExecutor_.reset();
 }

 static ShaderResourceVariableDesc channelComponentDisplayVars[] = {
  {SHADER_TYPE_COMPUTE, "BlendParams", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "SrcTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "OutTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}
 };
 channelComponentDisplayExecutor_ = std::make_unique<ComputeExecutor>(*context_);
 ComputePipelineDesc channelComponentDisplayDesc;
 channelComponentDisplayDesc.name = "Channel Component Display PSO";
 channelComponentDisplayDesc.shaderSource =
     channelComponentDisplayShaderText.constData();
 channelComponentDisplayDesc.entryPoint = "main";
 channelComponentDisplayDesc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
 channelComponentDisplayDesc.variables = channelComponentDisplayVars;
 channelComponentDisplayDesc.variableCount = 3;
 channelComponentDisplayDesc.hotReloadFileName = "BlendChannelDisplay.hlsl";
 channelComponentDisplayDesc.defaultVariableType =
     SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
 if (!channelComponentDisplayExecutor_->build(channelComponentDisplayDesc) ||
     !channelComponentDisplayExecutor_->createShaderResourceBinding(true)) {
  qWarning() << "[LayerBlendPipeline] channel component display PSO build failed";
  channelComponentDisplayExecutor_.reset();
 }

 // [Fix A] Vars[] の変数名はシェーダに合わせて "OutTex" を宣言
 static ShaderResourceVariableDesc Vars[] = {
  {SHADER_TYPE_COMPUTE, "BlendParams", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "SrcTex",      SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "DstTex",      SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
  {SHADER_TYPE_COMPUTE, "OutTex",      SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}
 };

 int successCount = 0;
 int failCount    = 0;

 for (const auto& [mode, shaderCode] : BlendShaders) {
  BlendExecutor entry;
  entry.executor = std::make_unique<ComputeExecutor>(*context_);

  ComputePipelineDesc desc;
  desc.name               = "Blend PSO";
  desc.shaderSource       = shaderCode.constData();
  desc.entryPoint         = "main";
  desc.sourceLanguage     = SHADER_SOURCE_LANGUAGE_HLSL;
  desc.variables          = Vars;
  desc.variableCount      = 4;
  desc.defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
  // Per-mode hot-reload file (Blend_<Mode>.hlsl); the executor copies the
  // name at build() time, so the loop-local string is safe.
  const std::string hotReloadFile =
      std::string("Blend_") + blendModeHotReloadName(mode) + ".hlsl";
  desc.hotReloadFileName = hotReloadFile.c_str();

  if (!entry.executor->build(desc)) {
   qWarning() << "[LayerBlendPipeline] PSO build FAILED for blend mode" << static_cast<int>(mode);
   ++failCount;
   continue;
  }

  if (!pImpl_->pBlendCB_) {
   qWarning() << "[LayerBlendPipeline] pBlendCB_ is null for blend mode" << static_cast<int>(mode);
   ++failCount;
   continue;
  }

  if (!entry.executor->createShaderResourceBinding(true)) {
   qWarning() << "[LayerBlendPipeline] SRB creation FAILED for blend mode" << static_cast<int>(mode);
   ++failCount;
   continue;
  }

  executors_.emplace(mode, std::move(entry));
  ++successCount;
 }

 qDebug() << "[LayerBlendPipeline] createExecutors done:"
          << successCount << "succeeded," << failCount << "failed"
          << "out of" << static_cast<int>(BlendShaders.size()) << "modes";
 return !executors_.empty();
}

bool LayerBlendPipeline::createMatteTrackExecutor()
{
    if (!pImpl_->pMatteTrackCB_) {
        return false;
    }
    static ShaderResourceVariableDesc vars[] = {
        {SHADER_TYPE_COMPUTE, "MatteTrackParams", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, "g_LayerTex",  SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, "g_MatteSrc0", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, "g_MatteSrc1", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, "g_MatteSrc2", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, "g_PriorMask", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, "g_OutTex",    SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
    };
    matteTrackExecutor_ = std::make_unique<ComputeExecutor>(*context_);
    ComputePipelineDesc desc;
    desc.name = "MatteTrack PSO";
    desc.shaderSource = Shaders::MatteTrack::MatteTrackSource;
    desc.entryPoint = Shaders::MatteTrack::MatteTrackEntryPoint;
    desc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
    desc.variables = vars;
    desc.variableCount = 7;
    desc.hotReloadFileName = "MatteTrack.hlsl";
    desc.defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
    if (!matteTrackExecutor_->build(desc)) {
        qWarning() << "[LayerBlendPipeline] MatteTrack PSO build failed";
        matteTrackExecutor_.reset();
        return false;
    }
    if (!pImpl_->pMatteTrackCB_) {
        qWarning() << "[LayerBlendPipeline] MatteTrackParams buffer missing";
        matteTrackExecutor_.reset();
        return false;
    }
    if (!matteTrackExecutor_->createShaderResourceBinding(true)) {
        qWarning() << "[LayerBlendPipeline] MatteTrack SRB creation failed";
        matteTrackExecutor_.reset();
        return false;
    }
    return true;
}

bool LayerBlendPipeline::applyTrackMatte(
    IDeviceContext* ctx,
    ITextureView* layerSRV,
    ITextureView* matteSrc0SRV,
    ITextureView* matteSrc1SRV,
    ITextureView* matteSrc2SRV,
    ITextureView* outUAV,
    const MatteTrackParams& params,
    Uint32 width,
    Uint32 height,
    ITextureView* priorMaskSRV,
    bool outputMaskOnly)
{
    if (!ctx || !layerSRV || !outUAV ||
        width == 0 || height == 0 ||
        (params.matteCount == 0 && !priorMaskSRV) ||
        (params.matteCount > 0 && !matteSrc0SRV) ||
        params.matteCount > 3 ||
        (params.matteCount > 1 && !matteSrc1SRV) ||
        (params.matteCount > 2 && !matteSrc2SRV)) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] invalid input";
        return false;
    }
    const auto* layerTexture = layerSRV->GetTexture();
    const auto* matteTexture0 = matteSrc0SRV->GetTexture();
    const auto* matteTexture1 = matteSrc1SRV ? matteSrc1SRV->GetTexture() : nullptr;
    const auto* matteTexture2 = matteSrc2SRV ? matteSrc2SRV->GetTexture() : nullptr;
    const auto* priorMaskTexture = priorMaskSRV ? priorMaskSRV->GetTexture() : nullptr;
    const auto* outTexture = outUAV->GetTexture();
    if (!layerTexture || !outTexture ||
        (params.matteCount > 0 && !matteTexture0) ||
        layerTexture == outTexture ||
        (matteTexture0 && matteTexture0 == outTexture) ||
        (matteTexture1 && matteTexture1 == outTexture) ||
        (matteTexture2 && matteTexture2 == outTexture) ||
        (priorMaskTexture && priorMaskTexture == outTexture)) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] invalid resource alias";
        return false;
    }
    const auto dimensionsMatch = [width, height](const ITexture* texture) {
        if (!texture) {
            return true;
        }
        const auto& desc = texture->GetDesc();
        return desc.Width == width && desc.Height == height;
    };
    if (!dimensionsMatch(layerTexture) || !dimensionsMatch(matteTexture0) ||
        !dimensionsMatch(matteTexture1) || !dimensionsMatch(matteTexture2) ||
        !dimensionsMatch(priorMaskTexture) ||
        !dimensionsMatch(outTexture)) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] texture contract mismatch"
                   << "requested=" << width << "x" << height;
        return false;
    }
    if (!matteTrackExecutor_ || !matteTrackExecutor_->ready()) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] executor not ready";
        return false;
    }
    if (!pImpl_->pMatteTrackCB_) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] constant buffer not initialized";
        return false;
    }

    // Write constant buffer
    void* pData = nullptr;
    ctx->MapBuffer(pImpl_->pMatteTrackCB_, MAP_WRITE, MAP_FLAG_DISCARD, pData);
    if (!pData) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] failed to map constant buffer";
        return false;
    }
    MatteTrackParams sanitizedParams = params;
    sanitizeMatteOpacities(sanitizedParams);
    sanitizedParams.lumaMode = (sanitizedParams.lumaMode & 1u) |
        (priorMaskSRV ? 2u : 0u);
    sanitizedParams._pad0 = outputMaskOnly ? 1u : 0u;
    memcpy(pData, &sanitizedParams, sizeof(sanitizedParams));
    ctx->UnmapBuffer(pImpl_->pMatteTrackCB_, MAP_WRITE);

    // Keep all declared SRV slots bound. Unused slots reuse source 0, while
    // the count checks above still require every actually sampled source.
    auto* safeMatteSrc0 = matteSrc0SRV ? matteSrc0SRV : layerSRV;
    auto* safeMatteSrc1 = matteSrc1SRV ? matteSrc1SRV : safeMatteSrc0;
    auto* safeMatteSrc2 = matteSrc2SRV ? matteSrc2SRV : safeMatteSrc0;
    auto* safePriorMask = priorMaskSRV ? priorMaskSRV : safeMatteSrc0;
    if (!matteTrackExecutor_->setTextureView("g_LayerTex", layerSRV) ||
        !matteTrackExecutor_->setBuffer("MatteTrackParams", pImpl_->pMatteTrackCB_) ||
        !matteTrackExecutor_->setTextureView("g_MatteSrc0", safeMatteSrc0) ||
        !matteTrackExecutor_->setTextureView("g_MatteSrc1", safeMatteSrc1) ||
        !matteTrackExecutor_->setTextureView("g_MatteSrc2", safeMatteSrc2) ||
        !matteTrackExecutor_->setTextureView("g_PriorMask", safePriorMask) ||
        !matteTrackExecutor_->setTextureView("g_OutTex", outUAV)) {
        qWarning() << "[LayerBlendPipeline::applyTrackMatte] failed to bind texture views";
        return false;
    }

    DispatchComputeAttribs attribs;
    attribs.ThreadGroupCountX = (width + 15) / 16;
    attribs.ThreadGroupCountY = (height + 15) / 16;
    attribs.ThreadGroupCountZ = 1;
    matteTrackExecutor_->dispatch(ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::applyPointwise(
    IDeviceContext* ctx,
    ITextureView* srcSRV,
    ITextureView* outUAV,
    IBuffer* parameterBuffer,
    const PointwiseComputePlan& plan,
    ITextureView* backgroundSRV,
    ITextureView* lutSRV,
    ITextureView* historySRV,
    ITextureView* originalSRV,
    ITextureView* maskSRV)
{
    if (!ctx || !context_ || !srcSRV || !outUAV || !parameterBuffer || !plan.valid()) {
        return false;
    }
    // The mask mix needs both the untouched accumulation and the mask itself;
    // a half-bound pair would silently drop the adjustment's scope.
    if (plan.shader.key.requiresMaskMix && (!originalSRV || !maskSRV)) {
        qWarning() << "[LayerBlendPipeline::applyPointwise] mask mix requested"
                   << "without original/mask views";
        return false;
    }

    const auto* srcTexture = srcSRV->GetTexture();
    const auto* outTexture = outUAV->GetTexture();
    if (!srcTexture || !outTexture || srcTexture == outTexture) {
        qWarning() << "[LayerBlendPipeline::applyPointwise] invalid resource alias";
        return false;
    }
    const auto& srcDesc = srcTexture->GetDesc();
    const auto& outDesc = outTexture->GetDesc();
    if (srcDesc.Width != plan.width || srcDesc.Height != plan.height ||
        outDesc.Width != plan.width || outDesc.Height != plan.height) {
        qWarning() << "[LayerBlendPipeline::applyPointwise] texture contract mismatch"
                   << "requested=" << plan.width << "x" << plan.height
                   << "src=" << srcDesc.Width << "x" << srcDesc.Height
                   << "out=" << outDesc.Width << "x" << outDesc.Height;
        return false;
    }

    // params, src, out, background, lut, history, original, mask.
    ShaderResourceVariableDesc variables[8] = {
        {SHADER_TYPE_COMPUTE, plan.parameterBuffer.c_str(),
         SHADER_RESOURCE_VARIABLE_TYPE_STATIC},
        {SHADER_TYPE_COMPUTE, plan.sourceResource.c_str(),
         SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_COMPUTE, plan.outputResource.c_str(),
         SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
    };
    Uint32 variableCount = 3;
    if (plan.shader.key.requiresBackground) {
        variables[variableCount++] = {
            SHADER_TYPE_COMPUTE, plan.backgroundResource.c_str(),
            SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC};
    }
    if (plan.shader.key.requiresLut) {
        variables[variableCount++] = {
            SHADER_TYPE_COMPUTE, plan.lutResource.c_str(),
            SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC};
    }
    if (plan.shader.key.requiresHistory) {
        variables[variableCount++] = {
            SHADER_TYPE_COMPUTE, plan.historyResource.c_str(),
            SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC};
    }
    if (plan.shader.key.requiresMaskMix) {
        variables[variableCount++] = {
            SHADER_TYPE_COMPUTE, plan.originalResource.c_str(),
            SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC};
        variables[variableCount++] = {
            SHADER_TYPE_COMPUTE, plan.maskResource.c_str(),
            SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC};
    }

    const std::string pipelineKey =
        toStdString(plan.shader.key.toString()) +
        "|params=" + plan.parameterBuffer +
        "|src=" + plan.sourceResource +
        "|out=" + plan.outputResource +
        "|bg=" + plan.backgroundResource +
        "|lut=" + plan.lutResource +
        "|history=" + plan.historyResource +
        "|original=" + plan.originalResource +
        "|mask=" + plan.maskResource;
    if (!pointwiseExecutor_ || !pointwiseExecutor_->ready() ||
        pointwisePipelineKey_ != pipelineKey) {
        pointwiseExecutor_ = std::make_unique<ComputeExecutor>(*context_);
        ComputePipelineDesc desc;
        desc.name = plan.shader.diagnosticName.empty()
            ? "PointwiseFusionCS"
            : plan.shader.diagnosticName.c_str();
        desc.shaderSource = plan.shader.source.c_str();
        desc.entryPoint = plan.shader.entryPoint.c_str();
        desc.sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
        desc.variables = variables;
        desc.variableCount = variableCount;
        desc.defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC;

        if (!pointwiseExecutor_->build(desc) ||
            !pointwiseExecutor_->createShaderResourceBinding(true)) {
            pointwiseExecutor_.reset();
            pointwisePipelineKey_.clear();
            return false;
        }
        pointwisePipelineKey_ = pipelineKey;
    }

    if (!pointwiseExecutor_->setBuffer(plan.parameterBuffer.c_str(), parameterBuffer) ||
        !pointwiseExecutor_->setTextureView(plan.sourceResource.c_str(), srcSRV) ||
        !pointwiseExecutor_->setTextureView(plan.outputResource.c_str(), outUAV)) {
        return false;
    }

    if (plan.shader.key.requiresBackground) {
        if (!backgroundSRV ||
            !pointwiseExecutor_->setTextureView(plan.backgroundResource.c_str(), backgroundSRV)) {
            pointwiseExecutor_.reset();
            return false;
        }
    }
    if (plan.shader.key.requiresHistory) {
        if (!historySRV ||
            !pointwiseExecutor_->setTextureView(plan.historyResource.c_str(), historySRV)) {
            pointwiseExecutor_.reset();
            return false;
        }
    }
    if (plan.shader.key.requiresLut) {
        if (!lutSRV ||
            !pointwiseExecutor_->setTextureView(plan.lutResource.c_str(), lutSRV)) {
            pointwiseExecutor_.reset();
            return false;
        }
    }
    if (plan.shader.key.requiresMaskMix) {
        if (!pointwiseExecutor_->setTextureView(plan.originalResource.c_str(), originalSRV) ||
            !pointwiseExecutor_->setTextureView(plan.maskResource.c_str(), maskSRV)) {
            pointwiseExecutor_.reset();
            return false;
        }
    }

    pointwiseExecutor_->dispatch(
        ctx,
        ComputeExecutor::makeDispatchAttribs(
            plan.width, plan.height, 1, plan.groupSizeX, plan.groupSizeY, 1),
        RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    return true;
}

IBuffer* LayerBlendPipeline::createPointwiseParameterBuffer()
{
    if (!context_ || !pImpl_) {
        return nullptr;
    }
    if (pImpl_->pPointwiseParamsCB_) {
        return pImpl_->pPointwiseParamsCB_;
    }
    auto device = context_->RenderDevice();
    if (!device) {
        return nullptr;
    }
    BufferDesc desc;
    desc.Name = "PointwiseParameters CB";
    desc.Usage = USAGE_DYNAMIC;
    desc.Size = static_cast<Uint32>(
        sizeof(float) * 4 * PointwiseEffectStack::kParameterSlotCount);
    desc.BindFlags = BIND_UNIFORM_BUFFER;
    desc.CPUAccessFlags = CPU_ACCESS_WRITE;
    device->CreateBuffer(desc, nullptr, &pImpl_->pPointwiseParamsCB_);
    return pImpl_->pPointwiseParamsCB_;
}

bool LayerBlendPipeline::updatePointwiseParameters(
    IDeviceContext* ctx,
    const PointwiseEffectStack& stack)
{
    if (!ctx || !stack.validate().valid) {
        return false;
    }
    IBuffer* buffer = createPointwiseParameterBuffer();
    if (!buffer) {
        return false;
    }
    void* mapped = nullptr;
    ctx->MapBuffer(buffer, MAP_WRITE, MAP_FLAG_DISCARD, mapped);
    if (!mapped) {
        return false;
    }
    std::memcpy(
        mapped,
        stack.parameters().data(),
        sizeof(float) * 4 * PointwiseEffectStack::kParameterSlotCount);
    ctx->UnmapBuffer(buffer, MAP_WRITE);
    return true;
}

bool LayerBlendPipeline::ready() const
{
 return !executors_.empty() && pImpl_->pBlendCB_ && layerToFloatExecutor_ &&
        layerToFloatExecutor_->ready();
}

bool LayerBlendPipeline::convertBgraAccumulatorToStraightRgba(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* outUAV,
 Uint32 width,
 Uint32 height
)
{
 if (!ctx || !srcSRV || !outUAV || !bgraAccumulatorToStraightRgbaExecutor_ ||
     !bgraAccumulatorToStraightRgbaExecutor_->ready() || width == 0 || height == 0) {
  return false;
 }
 const auto* srcTexture = srcSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!srcTexture || !outTexture || srcTexture == outTexture ||
     srcTexture->GetDesc().Width != width || srcTexture->GetDesc().Height != height ||
     outTexture->GetDesc().Width != width || outTexture->GetDesc().Height != height ||
     (outTexture->GetDesc().Format != TEX_FORMAT_RGBA32_FLOAT &&
      outTexture->GetDesc().Format != TEX_FORMAT_RGBA16_FLOAT)) {
  return false;
 }
 if (!bgraAccumulatorToStraightRgbaExecutor_->setTextureView("SrcTex", srcSRV) ||
     !bgraAccumulatorToStraightRgbaExecutor_->setTextureView("OutTex", outUAV)) {
  return false;
 }
 DispatchComputeAttribs attribs;
 attribs.ThreadGroupCountX = (width - 1) / 8 + 1;
 attribs.ThreadGroupCountY = (height - 1) / 8 + 1;
 attribs.ThreadGroupCountZ = 1;
 bgraAccumulatorToStraightRgbaExecutor_->dispatch(
     ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::convertLayerToFloat(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* outUAV,
 Uint32 width,
 Uint32 height
)
{
 const ComputeRegion fullRegion{0, 0, width, height};
 return convertLayerToFloat(ctx, srcSRV, outUAV, width, height, fullRegion);
}

bool LayerBlendPipeline::convertLayerToFloat(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* outUAV,
 Uint32 width,
 Uint32 height,
 const ComputeRegion& region
)
{
 if (!ctx || !srcSRV || !outUAV || !layerToFloatExecutor_ ||
     !layerToFloatExecutor_->ready() || !pImpl_->pBlendCB_ ||
     width == 0 || height == 0) {
  qCritical() << "[LayerBlendPipeline::convertLayerToFloat] invalid input"
              << "ctx=" << static_cast<bool>(ctx)
              << "srcSRV=" << static_cast<bool>(srcSRV)
              << "outUAV=" << static_cast<bool>(outUAV)
              << "executor=" << static_cast<bool>(layerToFloatExecutor_)
              << "width=" << width
              << "height=" << height;
  return false;
 }

 const auto* srcTexture = srcSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!srcTexture || !outTexture || srcTexture == outTexture) {
  qCritical() << "[LayerBlendPipeline::convertLayerToFloat] invalid resource alias";
  return false;
 }

 const auto& srcDesc = srcTexture->GetDesc();
 const auto& outDesc = outTexture->GetDesc();
 if (srcDesc.Width != width || srcDesc.Height != height ||
     outDesc.Width != width || outDesc.Height != height ||
     (outDesc.Format != TEX_FORMAT_RGBA32_FLOAT &&
      outDesc.Format != TEX_FORMAT_RGBA16_FLOAT)) {
  qCritical() << "[LayerBlendPipeline::convertLayerToFloat] texture contract mismatch"
              << "requested=" << width << "x" << height
              << "src=" << srcDesc.Width << "x" << srcDesc.Height
              << "srcFormat=" << static_cast<int>(srcDesc.Format)
              << "out=" << outDesc.Width << "x" << outDesc.Height
              << "outFormat=" << static_cast<int>(outDesc.Format);
  return false;
 }

 if (!region.validFor(width, height)) {
  qWarning() << "[LayerBlendPipeline::convertLayerToFloat] invalid region"
             << "region=" << region.x << region.y
             << region.width << region.height
             << "target=" << width << height;
  return false;
 }

 currentParams_.dispatchOriginX = region.x;
 currentParams_.dispatchOriginY = region.y;
 currentParams_.dispatchExtentX = region.width;
 currentParams_.dispatchExtentY = region.height;
 void* parameterData = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD,
                parameterData);
 if (!parameterData) {
  qCritical() << "[LayerBlendPipeline::convertLayerToFloat] BlendParams map failed";
  return false;
 }
 memcpy(parameterData, &currentParams_, sizeof(BlendParams));
 ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);

 if (!layerToFloatExecutor_->setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !layerToFloatExecutor_->setTextureView("SrcTex", srcSRV) ||
     !layerToFloatExecutor_->setTextureView("OutTex", outUAV)) {
  qCritical() << "[LayerBlendPipeline::convertLayerToFloat] failed to bind texture views";
  return false;
 }

 DispatchComputeAttribs attribs;
 attribs.ThreadGroupCountX = (region.width - 1) / 8 + 1;
 attribs.ThreadGroupCountY = (region.height - 1) / 8 + 1;
 attribs.ThreadGroupCountZ = 1;
 layerToFloatExecutor_->dispatch(ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::clearRegion(
 IDeviceContext* ctx,
 ITextureView* outUAV,
 const ComputeRegion& region
)
{
 if (!ctx || !outUAV || !clearRegionExecutor_ ||
     !clearRegionExecutor_->ready() || !pImpl_->pBlendCB_) {
  return false;
 }

 const auto* outTexture = outUAV->GetTexture();
 if (!outTexture || outUAV->GetDesc().ViewType != TEXTURE_VIEW_UNORDERED_ACCESS) {
  return false;
 }
 const auto& outDesc = outTexture->GetDesc();
 if (outDesc.Type != RESOURCE_DIM_TEX_2D || outDesc.SampleCount != 1 ||
     (outDesc.Format != TEX_FORMAT_RGBA16_FLOAT &&
      outDesc.Format != TEX_FORMAT_RGBA32_FLOAT) ||
     !region.validFor(outDesc.Width, outDesc.Height)) {
  return false;
 }

 currentParams_.dispatchOriginX = region.x;
 currentParams_.dispatchOriginY = region.y;
 currentParams_.dispatchExtentX = region.width;
 currentParams_.dispatchExtentY = region.height;
 void* parameterData = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD,
                parameterData);
 if (!parameterData) {
  return false;
 }
 memcpy(parameterData, &currentParams_, sizeof(BlendParams));
 ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);

 if (!clearRegionExecutor_->setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !clearRegionExecutor_->setTextureView("OutTex", outUAV)) {
  return false;
 }

 DispatchComputeAttribs attribs;
 attribs.ThreadGroupCountX = (region.width - 1) / 8 + 1;
 attribs.ThreadGroupCountY = (region.height - 1) / 8 + 1;
 attribs.ThreadGroupCountZ = 1;
 clearRegionExecutor_->dispatch(
     ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::displayComponent(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* outUAV,
 Uint32 component,
 Uint32 width,
 Uint32 height
)
{
 if (!ctx || !srcSRV || !outUAV || !channelComponentDisplayExecutor_ ||
     !channelComponentDisplayExecutor_->ready() || !pImpl_->pBlendCB_ ||
     component > 3 || width == 0 || height == 0) {
  return false;
 }

 const auto* srcTexture = srcSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!srcTexture || !outTexture || srcTexture == outTexture) {
  return false;
 }

 const auto& srcDesc = srcTexture->GetDesc();
 const auto& outDesc = outTexture->GetDesc();
 const bool formatsMatch =
     (srcDesc.Format == TEX_FORMAT_RGBA32_FLOAT ||
      srcDesc.Format == TEX_FORMAT_RGBA16_FLOAT) &&
     outDesc.Format == srcDesc.Format;
 if (srcDesc.Width != width || srcDesc.Height != height ||
     outDesc.Width != width || outDesc.Height != height || !formatsMatch) {
  return false;
 }

 BlendParams displayParams;
 displayParams.blendMode = component;
 displayParams.displayMode = 0;
 void* pData = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD, pData);
 if (!pData) {
  return false;
 }
 memcpy(pData, &displayParams, sizeof(displayParams));
 ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);

 if (!channelComponentDisplayExecutor_->setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !channelComponentDisplayExecutor_->setTextureView("SrcTex", srcSRV) ||
     !channelComponentDisplayExecutor_->setTextureView("OutTex", outUAV)) {
  return false;
 }

 const auto attribs =
     ComputeExecutor::makeDispatchAttribs(width, height, 1, 8, 8, 1);
 channelComponentDisplayExecutor_->dispatch(
     ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::displayComposite(
 IDeviceContext* ctx, ITextureView* srcSRV, ITextureView* outUAV,
 Uint32 mode, Uint32 componentY, Uint32 componentZ,
 Uint32 width, Uint32 height)
{
 if (!ctx || !srcSRV || !outUAV || !channelComponentDisplayExecutor_ ||
     !channelComponentDisplayExecutor_->ready() || !pImpl_->pBlendCB_ ||
     mode < 1 || mode > 5 || width == 0 || height == 0) return false;
 const auto* srcTexture = srcSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!srcTexture || !outTexture || srcTexture == outTexture) return false;
 const auto& srcDesc = srcTexture->GetDesc();
 const auto& outDesc = outTexture->GetDesc();
 if (srcDesc.Width != width || srcDesc.Height != height ||
     outDesc.Width != width || outDesc.Height != height ||
     srcDesc.Format != outDesc.Format ||
     (srcDesc.Format != TEX_FORMAT_RGBA16_FLOAT &&
      srcDesc.Format != TEX_FORMAT_RGBA32_FLOAT)) return false;
 BlendParams params;
 params.displayMode = mode;
 params.displayComponentY = componentY;
 params.displayComponentZ = componentZ;
 void* data = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD, data);
 if (!data) return false;
 memcpy(data, &params, sizeof(params));
 ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);
 if (!channelComponentDisplayExecutor_->setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !channelComponentDisplayExecutor_->setTextureView("SrcTex", srcSRV) ||
     !channelComponentDisplayExecutor_->setTextureView("OutTex", outUAV)) return false;
 channelComponentDisplayExecutor_->dispatch(
     ctx, ComputeExecutor::makeDispatchAttribs(width, height, 1, 8, 8, 1),
     RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::blend(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* dstSRV,
 ITextureView* outUAV,
 BlendMode mode,
 float opacity
)
{
 if (!outUAV || !outUAV->GetTexture()) {
  return false;
 }
 const auto& outDesc = outUAV->GetTexture()->GetDesc();
 const ComputeRegion fullRegion{0, 0, outDesc.Width, outDesc.Height};
 return blend(ctx, srcSRV, dstSRV, outUAV, mode, opacity, fullRegion);
}

bool LayerBlendPipeline::blend(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* dstSRV,
 ITextureView* outUAV,
 BlendMode mode,
 float opacity,
 const ComputeRegion& region
)
{
 // [Fix: 詳細チェック]
 if (!ctx) {
  qCritical() << "[LayerBlendPipeline::blend] ctx is null";
  return false;
 }
 if (!srcSRV) {
  qCritical() << "[LayerBlendPipeline::blend] srcSRV is null for mode" << static_cast<int>(mode);
  return false;
 }
 if (!dstSRV) {
  qCritical() << "[LayerBlendPipeline::blend] dstSRV is null for mode" << static_cast<int>(mode);
  return false;
 }
 if (!outUAV) {
  qCritical() << "[LayerBlendPipeline::blend] outUAV is null for mode" << static_cast<int>(mode);
  return false;
 }
 if (!pImpl_->pBlendCB_) {
  qCritical() << "[LayerBlendPipeline::blend] pBlendCB_ is null - constant buffer not initialized";
  return false;
 }

 const auto* srcTexture = srcSRV->GetTexture();
 const auto* dstTexture = dstSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!srcTexture || !dstTexture || !outTexture ||
     srcTexture == outTexture || dstTexture == outTexture) {
  qCritical() << "[LayerBlendPipeline::blend] invalid resource contract";
  return false;
 }

 const auto& srcDesc = srcTexture->GetDesc();
 const auto& dstDesc = dstTexture->GetDesc();
 const auto& outDesc = outTexture->GetDesc();
 const bool dimensionsMatch =
     srcDesc.Width == dstDesc.Width && srcDesc.Height == dstDesc.Height &&
     srcDesc.Width == outDesc.Width && srcDesc.Height == outDesc.Height;
 const bool formatsMatch =
     (srcDesc.Format == TEX_FORMAT_RGBA32_FLOAT ||
      srcDesc.Format == TEX_FORMAT_RGBA16_FLOAT) &&
     dstDesc.Format == srcDesc.Format &&
     outDesc.Format == srcDesc.Format;
 if (!dimensionsMatch || !formatsMatch) {
  qCritical() << "[LayerBlendPipeline::blend] canonical texture contract mismatch"
              << "srcFormat=" << static_cast<int>(srcDesc.Format)
              << "dstFormat=" << static_cast<int>(dstDesc.Format)
              << "outFormat=" << static_cast<int>(outDesc.Format);
  return false;
 }

 // Every blend shader in LayerBlendComputeShader.ixx honours dispatchOrigin /
 // dispatchExtent, so partial recomposition is valid for all blend modes.
 if (!region.validFor(outDesc.Width, outDesc.Height)) {
  qWarning() << "[LayerBlendPipeline::blend] unsupported compute region"
             << "mode=" << static_cast<unsigned int>(mode)
             << "region=" << region.x << region.y
             << region.width << region.height
             << "target=" << outDesc.Width << outDesc.Height;
  return false;
 }

 auto it = executors_.find(mode);
 if (it == executors_.end()) {
  qCritical() << "[LayerBlendPipeline::blend] No executor for requested mode"
              << static_cast<int>(mode);
  return false;
 }

 auto& exec = *it->second.executor;
 if (!exec.ready()) {
  qCritical() << "[LayerBlendPipeline::blend] executor not ready for mode" << static_cast<int>(mode);
  return false;
 }

 currentParams_.opacity   = sanitizeBlendOpacity(opacity);
 currentParams_.blendMode = static_cast<unsigned int>(mode);
 currentParams_.dispatchOriginX = region.x;
 currentParams_.dispatchOriginY = region.y;
 currentParams_.dispatchExtentX = region.width;
 currentParams_.dispatchExtentY = region.height;

 void* pData = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD, pData);
 if (pData) {
  memcpy(pData, &currentParams_, sizeof(BlendParams));
  ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);
 } else {
  qCritical() << "[LayerBlendPipeline::blend] MapBuffer failed";
  return false;
 }

 if (!exec.setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !exec.setTextureView("SrcTex", srcSRV) ||
     !exec.setTextureView("DstTex", dstSRV) ||
     !exec.setTextureView("OutTex", outUAV)) {
  qCritical() << "[LayerBlendPipeline::blend] failed to bind texture views";
  return false;
 }

 auto attribs = ComputeExecutor::makeDispatchAttribs(64, 8, 1);
 attribs.ThreadGroupCountX = (region.width - 1) / 8 + 1;
 attribs.ThreadGroupCountY = (region.height - 1) / 8 + 1;
 attribs.ThreadGroupCountZ = 1;

 exec.dispatch(ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::crossfade(
 IDeviceContext* ctx,
 ITextureView* leftSRV,
 ITextureView* rightSRV,
 ITextureView* outUAV,
 float progress,
 const ComputeRegion& region,
 float leftOpacity,
 float rightOpacity)
{
 if (!ctx || !leftSRV || !rightSRV || !outUAV || !pImpl_->pBlendCB_ ||
     !crossfadeExecutor_ || !crossfadeExecutor_->ready()) {
  return false;
 }
 const auto* leftTexture = leftSRV->GetTexture();
 const auto* rightTexture = rightSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!leftTexture || !rightTexture || !outTexture ||
     leftTexture == outTexture || rightTexture == outTexture) {
  return false;
 }
 const auto& leftDesc = leftTexture->GetDesc();
 const auto& rightDesc = rightTexture->GetDesc();
 const auto& outDesc = outTexture->GetDesc();
 const bool dimensionsMatch =
     leftDesc.Type == RESOURCE_DIM_TEX_2D &&
     leftDesc.SampleCount == 1 && rightDesc.Type == RESOURCE_DIM_TEX_2D &&
     rightDesc.SampleCount == 1 && outDesc.Type == RESOURCE_DIM_TEX_2D &&
     outDesc.SampleCount == 1 &&
     leftDesc.Width == rightDesc.Width && leftDesc.Height == rightDesc.Height &&
     leftDesc.Width == outDesc.Width && leftDesc.Height == outDesc.Height;
 const bool formatsMatch =
     (leftDesc.Format == TEX_FORMAT_RGBA16_FLOAT ||
      leftDesc.Format == TEX_FORMAT_RGBA32_FLOAT) &&
     rightDesc.Format == leftDesc.Format && outDesc.Format == leftDesc.Format;
 if (!dimensionsMatch || !formatsMatch ||
     leftSRV->GetDesc().ViewType != TEXTURE_VIEW_SHADER_RESOURCE ||
     rightSRV->GetDesc().ViewType != TEXTURE_VIEW_SHADER_RESOURCE ||
     outUAV->GetDesc().ViewType != TEXTURE_VIEW_UNORDERED_ACCESS ||
     !region.validFor(outDesc.Width, outDesc.Height)) {
  return false;
 }

 currentParams_.opacity = sanitizeBlendOpacity(progress);
 currentParams_._pad0 = sanitizeBlendOpacity(leftOpacity);
 currentParams_._pad1 = sanitizeBlendOpacity(rightOpacity);
 currentParams_.dispatchOriginX = region.x;
 currentParams_.dispatchOriginY = region.y;
 currentParams_.dispatchExtentX = region.width;
 currentParams_.dispatchExtentY = region.height;
 void* parameterData = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD,
                parameterData);
 if (!parameterData) return false;
 memcpy(parameterData, &currentParams_, sizeof(BlendParams));
 ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);

 if (!crossfadeExecutor_->setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !crossfadeExecutor_->setTextureView("SrcTex", leftSRV) ||
     !crossfadeExecutor_->setTextureView("DstTex", rightSRV) ||
     !crossfadeExecutor_->setTextureView("OutTex", outUAV)) {
  return false;
 }
 auto attribs = ComputeExecutor::makeDispatchAttribs(64, 8, 1);
 attribs.ThreadGroupCountX = (region.width + 7) / 8;
 attribs.ThreadGroupCountY = (region.height + 7) / 8;
 attribs.ThreadGroupCountZ = 1;
 crossfadeExecutor_->dispatch(
     ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::blendDirect(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* dstSRV,
 ITextureView* outUAV,
 BlendMode mode,
 float opacity,
 Uint32 width,
 Uint32 height
)
{
 if (!ctx || !srcSRV || !dstSRV || !outUAV || !pImpl_->pBlendCB_ ||
     width == 0 || height == 0) {
  qCritical() << "[LayerBlendPipeline::blendDirect] invalid input"
              << "ctx=" << static_cast<bool>(ctx)
              << "srcSRV=" << static_cast<bool>(srcSRV)
              << "dstSRV=" << static_cast<bool>(dstSRV)
              << "outUAV=" << static_cast<bool>(outUAV);
 return false;
 }

 const auto* srcTexture = srcSRV->GetTexture();
 const auto* dstTexture = dstSRV->GetTexture();
 const auto* outTexture = outUAV->GetTexture();
 if (!srcTexture || !dstTexture || !outTexture ||
     srcTexture == outTexture || dstTexture == outTexture) {
  qCritical() << "[LayerBlendPipeline::blendDirect] invalid resource alias";
  return false;
 }
 const auto& srcDesc = srcTexture->GetDesc();
 const auto& dstDesc = dstTexture->GetDesc();
 const auto& outDesc = outTexture->GetDesc();
 const bool dimensionsCoverRequest =
     srcDesc.Width >= width && srcDesc.Height >= height &&
     dstDesc.Width >= width && dstDesc.Height >= height &&
     outDesc.Width >= width && outDesc.Height >= height;
 const bool formatsMatch =
     (srcDesc.Format == TEX_FORMAT_RGBA32_FLOAT ||
      srcDesc.Format == TEX_FORMAT_RGBA16_FLOAT) &&
     dstDesc.Format == srcDesc.Format && outDesc.Format == srcDesc.Format;
 if (!dimensionsCoverRequest || !formatsMatch) {
  qCritical() << "[LayerBlendPipeline::blendDirect] texture contract mismatch"
              << "requested=" << width << "x" << height
              << "src=" << srcDesc.Width << "x" << srcDesc.Height
              << "dst=" << dstDesc.Width << "x" << dstDesc.Height
              << "out=" << outDesc.Width << "x" << outDesc.Height;
  return false;
 }

 auto it = executors_.find(mode);
 if (it == executors_.end()) {
  qWarning() << "[LayerBlendPipeline::blendDirect] unsupported GPU blend mode;"
             << "requested=" << static_cast<unsigned int>(mode)
             << "fallback=Normal";
  it = executors_.find(BlendMode::Normal);
  if (it == executors_.end()) {
   return false;
  }
 }

 auto& exec = *it->second.executor;
 if (!exec.ready()) {
  return false;
 }

 currentParams_.opacity = sanitizeBlendOpacity(opacity);
 currentParams_.blendMode = static_cast<unsigned int>(mode);
 currentParams_.dispatchOriginX = 0;
 currentParams_.dispatchOriginY = 0;
 currentParams_.dispatchExtentX = width;
 currentParams_.dispatchExtentY = height;

 void* pData = nullptr;
 ctx->MapBuffer(pImpl_->pBlendCB_, MAP_WRITE, MAP_FLAG_DISCARD, pData);
 if (!pData) {
  qCritical() << "[LayerBlendPipeline::blendDirect] MapBuffer failed";
  return false;
 }
 memcpy(pData, &currentParams_, sizeof(BlendParams));
 ctx->UnmapBuffer(pImpl_->pBlendCB_, MAP_WRITE);

 if (!exec.setBuffer("BlendParams", pImpl_->pBlendCB_) ||
     !exec.setTextureView("SrcTex", srcSRV) ||
     !exec.setTextureView("DstTex", dstSRV) ||
     !exec.setTextureView("OutTex", outUAV)) {
  qCritical() << "[LayerBlendPipeline::blendDirect] failed to bind texture views";
  return false;
 }

 DispatchComputeAttribs attribs;
 attribs.ThreadGroupCountX = (width + 7) / 8;
 attribs.ThreadGroupCountY = (height + 7) / 8;
 attribs.ThreadGroupCountZ = 1;

 exec.dispatch(ctx, attribs, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
 return true;
}

bool LayerBlendPipeline::blendDirect(
 IDeviceContext* ctx,
 ITextureView* srcSRV,
 ITextureView* outUAV,
 BlendMode mode,
 float opacity,
 Uint32 width,
 Uint32 height
)
{
 qWarning() << "[LayerBlendPipeline::blendDirect] legacy overload called without dstSRV";
 return false;
}

}
