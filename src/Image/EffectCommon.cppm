module;
#include <algorithm>
#include <cmath>
#include <vector>
#include <opencv2/imgproc.hpp>

module Image.EffectCommon;

import Image.ImageF32x4_RGBA;

namespace ArtifactCore {

namespace {

inline float computeLuminance(float r, float g, float b) {
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

inline float softClipChannel(float baseVal, float addedVal, float preservation) {
    if (preservation <= 0.0f) {
        return baseVal + addedVal;
    }
    const float raw = baseVal + addedVal;
    // Smoothly compress highlights above 1.0 when preservation > 0
    if (raw <= 1.0f) {
        return raw;
    }
    const float excess = raw - 1.0f;
    const float compressed = 1.0f + excess / (1.0f + preservation * excess);
    return compressed;
}

} // namespace

void EffectCommonWorkspace::ensurePyramidLevels(int levels, int baseWidth, int baseHeight) {
    const int clampedLevels = std::clamp(levels, 1, 6);
    if (static_cast<int>(pyramid.size()) < clampedLevels) {
        pyramid.resize(static_cast<size_t>(clampedLevels));
    }

    int w = std::max(1, baseWidth);
    int h = std::max(1, baseHeight);
    for (int i = 0; i < clampedLevels; ++i) {
        if (pyramid[i].width() != w || pyramid[i].height() != h) {
            pyramid[i].resize(w, h);
        }
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
    }
}

void extractHighlights(const ImageF32x4_RGBA& src,
                       ImageF32x4_RGBA& dst,
                       const HighlightExtractParams& params) {
    const int w = src.width();
    const int h = src.height();
    if (w <= 0 || h <= 0) {
        return;
    }
    if (dst.width() != w || dst.height() != h) {
        dst.resize(w, h);
    }

    const float* srcData = src.rgba32fData();
    float* dstData = dst.rgba32fData();
    if (!srcData || !dstData) {
        return;
    }

    const float threshold = std::max(0.0f, params.threshold);
    const float knee = std::max(1e-4f, params.softKnee);
    const float intensity = std::max(0.0f, params.intensity);
    const int totalPixels = w * h;

    for (int i = 0; i < totalPixels; ++i) {
        const int idx = i * 4;
        const float r = srcData[idx + 0];
        const float g = srcData[idx + 1];
        const float b = srcData[idx + 2];
        const float a = srcData[idx + 3];

        const float luma = computeLuminance(r, g, b);
        float weight = 0.0f;

        if (luma > threshold - knee) {
            if (luma >= threshold + knee) {
                weight = (luma - threshold) / std::max(luma, 1e-5f);
            } else {
                const float x = (luma - (threshold - knee)) / (2.0f * knee);
                const float soft = x * x * (3.0f - 2.0f * x);
                weight = soft * std::max(0.0f, luma - (threshold - knee)) / std::max(luma, 1e-5f);
            }
        }

        const float scale = weight * intensity;
        dstData[idx + 0] = r * scale;
        dstData[idx + 1] = g * scale;
        dstData[idx + 2] = b * scale;
        dstData[idx + 3] = a;
    }
}

void applyMultiScaleBlur(const ImageF32x4_RGBA& src,
                         ImageF32x4_RGBA& dst,
                         EffectCommonWorkspace& workspace,
                         const MultiScaleBlurParams& params) {
    const int w = src.width();
    const int h = src.height();
    if (w <= 0 || h <= 0) {
        return;
    }
    if (dst.width() != w || dst.height() != h) {
        dst.resize(w, h);
    }

    const int levels = std::clamp(params.levels, 1, 6);
    workspace.ensurePyramidLevels(levels, w, h);

    // Copy src to level 0
    cv::Mat srcMat = src.toCVMat();
    cv::Mat level0Mat = workspace.pyramid[0].toCVMat();
    srcMat.copyTo(level0Mat);

    // Downsample pyramid
    for (int i = 1; i < levels; ++i) {
        cv::Mat prevMat = workspace.pyramid[i - 1].toCVMat();
        cv::Mat currMat = workspace.pyramid[i].toCVMat();
        cv::resize(prevMat, currMat, currMat.size(), 0.0, 0.0, cv::INTER_LINEAR);
    }

    // Blur each level
    const float baseSigma = std::max(0.1f, params.radius * 0.25f);
    for (int i = 0; i < levels; ++i) {
        cv::Mat mat = workspace.pyramid[i].toCVMat();
        const float sigma = std::max(0.1f, baseSigma / std::pow(1.5f, static_cast<float>(i)));
        cv::GaussianBlur(mat, mat, cv::Size(0, 0), sigma, sigma, cv::BORDER_REPLICATE);
    }

    // Upsample and accumulate back up
    for (int i = levels - 2; i >= 0; --i) {
        cv::Mat lowerMat = workspace.pyramid[i + 1].toCVMat();
        cv::Mat currMat = workspace.pyramid[i].toCVMat();
        cv::Mat upsampled;
        cv::resize(lowerMat, upsampled, currMat.size(), 0.0, 0.0, cv::INTER_LINEAR);
        cv::addWeighted(currMat, 0.5, upsampled, 0.5, 0.0, currMat);
    }

    cv::Mat dstMat = dst.toCVMat();
    workspace.pyramid[0].toCVMat().copyTo(dstMat);
}

void compositeEffectLayer(ImageF32x4_RGBA& baseImage,
                          const ImageF32x4_RGBA& effectLayer,
                          const CompositeTintParams& params) {
    const int w = baseImage.width();
    const int h = baseImage.height();
    if (w <= 0 || h <= 0 || effectLayer.width() != w || effectLayer.height() != h) {
        return;
    }

    float* baseData = baseImage.rgba32fData();
    const float* fxData = effectLayer.rgba32fData();
    if (!baseData || !fxData) {
        return;
    }

    const float strength = std::max(0.0f, params.strength);
    const float preservation = std::clamp(params.corePreservation, 0.0f, 1.0f);
    const int totalPixels = w * h;

    for (int i = 0; i < totalPixels; ++i) {
        const int idx = i * 4;
        const float br = baseData[idx + 0];
        const float bg = baseData[idx + 1];
        const float bb = baseData[idx + 2];

        const float fr = fxData[idx + 0] * params.tintR * strength;
        const float fg = fxData[idx + 1] * params.tintG * strength;
        const float fb = fxData[idx + 2] * params.tintB * strength;

        if (params.blendMode == EffectBlendMode::Screen) {
            const float sr = 1.0f - (1.0f - std::clamp(br, 0.0f, 1.0f)) * (1.0f - std::clamp(fr, 0.0f, 1.0f));
            const float sg = 1.0f - (1.0f - std::clamp(bg, 0.0f, 1.0f)) * (1.0f - std::clamp(fg, 0.0f, 1.0f));
            const float sb = 1.0f - (1.0f - std::clamp(bb, 0.0f, 1.0f)) * (1.0f - std::clamp(fb, 0.0f, 1.0f));
            baseData[idx + 0] = std::max(br, sr);
            baseData[idx + 1] = std::max(bg, sg);
            baseData[idx + 2] = std::max(bb, sb);
        } else {
            baseData[idx + 0] = softClipChannel(br, fr, preservation);
            baseData[idx + 1] = softClipChannel(bg, fg, preservation);
            baseData[idx + 2] = softClipChannel(bb, fb, preservation);
        }
    }
}

} // namespace ArtifactCore
