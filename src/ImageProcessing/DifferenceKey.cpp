module;
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

module ImageProcessing;
import :DifferenceKey;
import Core.Parallel;
import Graphics.SurfaceColorContract;

namespace ArtifactCore::Keying {
namespace {

float diffFinite(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

// Per-thread scratch for the matte passes; avoids two full alpha-plane
// allocations on every keyed frame.
thread_local std::vector<float> tlsMatte;
thread_local std::vector<float> tlsEdgeResult;

} // namespace

bool processDifferenceKey(const DifferenceKeyBuffers& buffers,
                          const DifferenceKeyParams& inputParams) {
    if (!buffers.src || !buffers.dst || buffers.src == buffers.dst ||
        buffers.width <= 0 || buffers.height <= 0)
        return false;
    if (buffers.channelOrder != SurfaceChannelOrder::RGBA &&
        buffers.channelOrder != SurfaceChannelOrder::BGRA)
        return false;
    const int rIndex = buffers.channelOrder == SurfaceChannelOrder::RGBA ? 0 : 2;
    constexpr int gIndex = 1;
    const int bIndex = buffers.channelOrder == SurfaceChannelOrder::RGBA ? 2 : 0;
    const auto width = static_cast<std::size_t>(buffers.width);
    const auto height = static_cast<std::size_t>(buffers.height);
    if (height != 0 && width > std::numeric_limits<std::size_t>::max() / height)
        return false;
    const std::size_t pixelCount = width * height;
    if (pixelCount > std::numeric_limits<std::size_t>::max() / 4)
        return false;
    const int w = buffers.width;
    const int h = buffers.height;

    DifferenceKeyParams p = inputParams;
    p.refR = std::clamp(diffFinite(p.refR, 0.0f), 0.0f, 1.0f);
    p.refG = std::clamp(diffFinite(p.refG, 0.0f), 0.0f, 1.0f);
    p.refB = std::clamp(diffFinite(p.refB, 0.0f), 0.0f, 1.0f);
    p.threshold = std::clamp(diffFinite(p.threshold, 0.1f), 0.0f, 1.732f);
    p.softness = std::max(0.001f, diffFinite(p.softness, 0.08f));
    p.choke = std::clamp(diffFinite(p.choke, 0.0f), -1.0f, 1.0f);
    p.matteBlur = std::clamp(diffFinite(p.matteBlur, 0.0f), 0.0f, 2.0f);
    p.viewMode = std::clamp(p.viewMode, 0, 1);

    std::vector<float>& matte = tlsMatte;
    matte.resize(pixelCount);
    Parallel::ForTiles(w, h, 32, 32, [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * width +
                    static_cast<std::size_t>(x);
                const float* s = buffers.src + i * 4;
                const float sourceAlpha = std::clamp(
                    std::isfinite(s[3]) ? s[3] : 0.0f, 0.0f, 1.0f);
                float r = s[rIndex];
                float g = s[gIndex];
                float b = s[bIndex];
                if (buffers.alphaMode == SurfaceAlphaMode::Premultiplied) {
                    if (sourceAlpha > 1.0e-6f) {
                        r /= sourceAlpha;
                        g /= sourceAlpha;
                        b /= sourceAlpha;
                    } else {
                        r = g = b = 0.0f;
                    }
                }
                const float dr = r - p.refR;
                const float dg = g - p.refG;
                const float db = b - p.refB;
                const float distance = std::sqrt(dr * dr + dg * dg + db * db);
                if (!std::isfinite(distance) || !std::isfinite(s[3])) {
                    matte[i] = 0.0f;
                    continue;
                }
                matte[i] = std::clamp((distance - p.threshold) / p.softness,
                                      0.0f, 1.0f);
            }
        }
    });

    const bool needChoke = std::abs(p.choke) > 1.0e-4f;
    const bool needBlur = p.matteBlur > 1.0e-4f;
    if (needChoke) {
        const int radius = std::clamp(static_cast<int>(std::abs(p.choke) * 3.0f + 0.5f), 1, 3);
        const bool erode = p.choke > 0.0f;
        std::vector<float>& result = tlsEdgeResult;
        result.resize(pixelCount);
        Parallel::ForTiles(w, h, 16, 16, [&](int x0, int y0, int x1, int y1) {
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    float value = erode ? 1.0f : 0.0f;
                    for (int dy = -radius; dy <= radius; ++dy) {
                        for (int dx = -radius; dx <= radius; ++dx) {
                            const int sx = std::clamp(x + dx, 0, w - 1);
                            const int sy = std::clamp(y + dy, 0, h - 1);
                            const float sample = matte[static_cast<std::size_t>(sy) * width +
                                                       static_cast<std::size_t>(sx)];
                            value = erode ? std::min(value, sample) : std::max(value, sample);
                        }
                    }
                    result[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] = value;
                }
            }
        });
        matte.swap(result);
    }
    if (needBlur) {
        const float t = std::clamp(p.matteBlur * 0.5f, 0.0f, 1.0f);
        std::vector<float>& result = tlsEdgeResult;
        result.resize(pixelCount);
        Parallel::ForTiles(w, h, 16, 16, [&](int x0, int y0, int x1, int y1) {
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    float sum = 0.0f;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int sx = std::clamp(x + dx, 0, w - 1);
                            const int sy = std::clamp(y + dy, 0, h - 1);
                            sum += matte[static_cast<std::size_t>(sy) * width +
                                         static_cast<std::size_t>(sx)];
                        }
                    }
                    const float base = matte[static_cast<std::size_t>(y) * width +
                                             static_cast<std::size_t>(x)];
                    result[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] =
                        base + (sum / 9.0f - base) * t;
                }
            }
        });
        matte.swap(result);
    }

    Parallel::ForTiles(w, h, 32, 32, [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * width +
                    static_cast<std::size_t>(x);
                const float* s = buffers.src + i * 4;
                float* d = buffers.dst + i * 4;
                const float alpha = std::clamp(matte[i], 0.0f, 1.0f);
                if (p.viewMode == 1) {
                    d[rIndex] = d[gIndex] = d[bIndex] = alpha;
                    d[3] = 1.0f;
                } else {
                    const float sourceAlpha = std::clamp(
                        std::isfinite(s[3]) ? s[3] : 0.0f, 0.0f, 1.0f);
                    const float outputAlpha = sourceAlpha * alpha;
                    const float sourceR = std::isfinite(s[rIndex]) ? s[rIndex] : 0.0f;
                    const float sourceG = std::isfinite(s[gIndex]) ? s[gIndex] : 0.0f;
                    const float sourceB = std::isfinite(s[bIndex]) ? s[bIndex] : 0.0f;
                    if (buffers.alphaMode == SurfaceAlphaMode::Premultiplied) {
                        const float matteScale = sourceAlpha > 1.0e-6f ? alpha : 0.0f;
                        d[rIndex] = sourceR * matteScale;
                        d[gIndex] = sourceG * matteScale;
                        d[bIndex] = sourceB * matteScale;
                    } else {
                        d[rIndex] = sourceR;
                        d[gIndex] = sourceG;
                        d[bIndex] = sourceB;
                    }
                    d[3] = outputAlpha;
                }
            }
        }
    });
    return true;
}

} // namespace ArtifactCore::Keying
