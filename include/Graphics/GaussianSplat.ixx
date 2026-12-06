module;
#include <vector>

export module Graphics.GaussianSplat;

import Utils.String.UniString;

export namespace ArtifactCore {

// One decoded 3D Gaussian splat (INRIA 3DGS conventions, DC term only).
// SH bands beyond DC (f_rest_*) are not decoded by the loader yet.
struct GaussianSplat {
    float position[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};       // exp(scale_log), world units
    float rotation[4] = {0.0f, 0.0f, 0.0f, 1.0f}; // xyzw, normalized
    float opacity = 0.0f;                      // sigmoid applied, 0..1
    float color[3] = {0.0f, 0.0f, 0.0f};       // 0.5 + SH_C0 * f_dc, clamped >= 0
};

struct GaussianSplatCloud {
    std::vector<GaussianSplat> splats;
};

// Loads a 3DGS .ply file (ascii or binary_little_endian).
// On failure returns false, leaves outCloud cleared and sets outError.
bool loadGaussianSplatPly(const UniString& path,
                          GaussianSplatCloud& outCloud,
                          UniString& outError);

} // namespace ArtifactCore
