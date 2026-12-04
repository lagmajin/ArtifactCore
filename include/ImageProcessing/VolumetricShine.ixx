module;
#include <utility>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstddef>

export module ArtifactCore.ImageProcessing.VolumetricShine;

import Particle; // For float2, float3, float4 definitions
import ArtifactCore.Utils.PerformanceProfiler;
import Core.Parallel;

namespace ArtifactCore {

/**
 * @brief Volumetric Ray Shine (God Rays)
 * Generates radial light rays from high-luminance points.
 */
export class VolumetricShine {
public:
    struct Settings {
        float2 sourcePos{0.5f, 0.5f}; // Normalized source center (0..1)
        float rayLength = 0.5f;       // Length of the rays
        float intensity = 1.0f;       // Brightness
        float decay = 0.95f;          // Falloff (0..1)
        int samples = 32;             // Number of radial samples
        float4 tint{1.0f, 0.9f, 0.7f, 1.0f}; // Ray tint in BGRA order
    };

    /**
     * @brief Add the radial shine computed from @p source into @p target.
     *
     * @p source holds the threshold-selected highlights (one float4 per pixel)
     * and is read-only. Keeping the sampled input separate from the additive
     * output lets the caller accumulate straight onto the destination image
     * instead of copying the whole frame inside this class.
     */
    void process(const float4* source, float* target, int width, int height, const Settings& settings) {
        if (!source || !target || width <= 0 || height <= 0) return;
        ScopedPerformanceTimer timer("Volumetric Shine");

        float2 center{settings.sourcePos.x * width, settings.sourcePos.y * height};

        Parallel::ForPixels(0, height, width, height, [&](int y) {
            for (int x = 0; x < width; ++x) {
                float2 current{static_cast<float>(x), static_cast<float>(y)};
                float2 dir{current.x - center.x, current.y - center.y};
                
                // Scale direction by ray length
                dir.x *= settings.rayLength / settings.samples;
                dir.y *= settings.rayLength / settings.samples;

                float4 shineColor{0, 0, 0, 0};
                float illuminationDecay = 1.0f;
                float2 samplePos = current;

                // Radial accumulation pass
                for (int i = 0; i < settings.samples; ++i) {
                    samplePos.x -= dir.x;
                    samplePos.y -= dir.y;

                    int sx = std::clamp(static_cast<int>(samplePos.x), 0, width - 1);
                    int sy = std::clamp(static_cast<int>(samplePos.y), 0, height - 1);

                    const auto sampleIndex = static_cast<std::size_t>(sy) * static_cast<std::size_t>(width)
                        + static_cast<std::size_t>(sx);
                    const float4 sample = source[sampleIndex];
                    
                    // Add luminance to shine (High luminosity produces more rays)
                    shineColor.x += sample.x * illuminationDecay * settings.intensity;
                    shineColor.y += sample.y * illuminationDecay * settings.intensity;
                    shineColor.z += sample.z * illuminationDecay * settings.intensity;

                    illuminationDecay *= settings.decay;
                }

                // Apply tint and blend additive
                const auto outputIndex = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width)
                    + static_cast<std::size_t>(x)) * 4u;
                target[outputIndex] += (shineColor.x / settings.samples) * settings.tint.x;
                target[outputIndex + 1] += (shineColor.y / settings.samples) * settings.tint.y;
                target[outputIndex + 2] += (shineColor.z / settings.samples) * settings.tint.z;
            }
        });
    }
};

} // namespace ArtifactCore
