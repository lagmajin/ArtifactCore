module;
#include <vector>
#include <cstdint>

export module Image.EffectCommon;

import Image.ImageF32x4_RGBA;

export namespace ArtifactCore {

enum class EffectBlendMode {
    Add,
    Screen
};

struct HighlightExtractParams {
    float threshold = 0.8f;
    float softKnee = 0.25f;
    float intensity = 1.0f;
};

struct MultiScaleBlurParams {
    float radius = 16.0f;
    int levels = 4; // 1..6
};

struct CompositeTintParams {
    float tintR = 1.0f;
    float tintG = 1.0f;
    float tintB = 1.0f;
    float strength = 1.0f;
    float corePreservation = 0.0f; // 0.0 = none, 1.0 = strong soft-clip
    EffectBlendMode blendMode = EffectBlendMode::Add;
};

/**
 * @brief Pre-allocated workspace for zero-allocation hot-path effect processing.
 */
struct EffectCommonWorkspace {
    std::vector<ImageF32x4_RGBA> pyramid;

    void ensurePyramidLevels(int levels, int baseWidth, int baseHeight);
};

/**
 * @brief Extract bright regions above threshold with a smooth soft-knee curve.
 */
void extractHighlights(const ImageF32x4_RGBA& src,
                       ImageF32x4_RGBA& dst,
                       const HighlightExtractParams& params);

/**
 * @brief Apply multi-scale pyramid blur (downsample -> blur -> upsample) into dst.
 */
void applyMultiScaleBlur(const ImageF32x4_RGBA& src,
                         ImageF32x4_RGBA& dst,
                         EffectCommonWorkspace& workspace,
                         const MultiScaleBlurParams& params);

/**
 * @brief Composite an effect layer onto baseImage in-place with optional tint and soft-clip.
 */
void compositeEffectLayer(ImageF32x4_RGBA& baseImage,
                          const ImageF32x4_RGBA& effectLayer,
                          const CompositeTintParams& params);

} // namespace ArtifactCore
