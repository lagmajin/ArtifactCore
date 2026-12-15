module;
#include <algorithm>
#include <cmath>
#include <random>

module Physics.SandSim2D;

namespace ArtifactCore {

SandSim2D::SandSim2D(int width, int height)
    : width_(width), height_(height), size_(width * height)
    , grid_(size_, SandMaterial::Empty)
    , lifetime_(size_, 0)
    , updated_(size_, false)
    // Fixed default seed keeps playback/bake reproducible across runs;
    // call setRandomSeed() explicitly when variation is desired.
    , rng_(0x9E3779B9u)
    , seed_(0x9E3779B9u)
{
}

SandSim2D::~SandSim2D() = default;

void SandSim2D::setRandomSeed(unsigned seed) {
    seed_ = seed;
    rng_.seed(seed);
}

bool SandSim2D::inBounds(int x, int y) const {
    return x >= 0 && x < width_ && y >= 0 && y < height_;
}

bool SandSim2D::isEmpty(int x, int y) const {
    return inBounds(x, y) && grid_[IX(x, y)] == SandMaterial::Empty;
}

bool SandSim2D::isSwappable(int x, int y) const {
    if (!inBounds(x, y)) return false;
    const int i = IX(x, y);
    const auto m = grid_[i];
    // Only particles need a movement lock. A vacancy may propagate up a
    // falling column without moving any one grain twice.
    if (m == SandMaterial::Empty) return true;
    return !updated_[i] && (m == SandMaterial::Water || m == SandMaterial::Smoke ||
                            m == SandMaterial::Acid);
}

void SandSim2D::swapCells(int x1, int y1, int x2, int y2) {
    int i1 = IX(x1, y1);
    int i2 = IX(x2, y2);
    std::swap(grid_[i1], grid_[i2]);
    std::swap(lifetime_[i1], lifetime_[i2]);
    updated_[i1] = true;
    updated_[i2] = true;
}

void SandSim2D::setCell(int x, int y, SandMaterial m) {
    if (inBounds(x, y)) {
        grid_[IX(x, y)] = m;
        if (m == SandMaterial::Fire) {
            lifetime_[IX(x, y)] = static_cast<uint8_t>(rng_() % 60 + 20);
        } else if (m == SandMaterial::Smoke) {
            lifetime_[IX(x, y)] = static_cast<uint8_t>(rng_() % 80 + 30);
        } else {
            lifetime_[IX(x, y)] = 0;
        }
    }
}

SandMaterial SandSim2D::getCell(int x, int y) const {
    if (inBounds(x, y)) {
        return grid_[IX(x, y)];
    }
    return SandMaterial::Empty;
}

void SandSim2D::fillRect(int x, int y, int w, int h, SandMaterial m) {
    for (int j = y; j < y + h; ++j) {
        for (int i = x; i < x + w; ++i) {
            setCell(i, j, m);
        }
    }
}

void SandSim2D::fillCircle(int cx, int cy, int radius, SandMaterial m) {
    int r2 = radius * radius;
    for (int j = cy - radius; j <= cy + radius; ++j) {
        for (int i = cx - radius; i <= cx + radius; ++i) {
            if (inBounds(i, j)) {
                int dx = i - cx;
                int dy = j - cy;
                if (dx * dx + dy * dy <= r2) {
                    setCell(i, j, m);
                }
            }
        }
    }
}

void SandSim2D::clear() {
    std::fill(grid_.begin(), grid_.end(), SandMaterial::Empty);
    std::fill(lifetime_.begin(), lifetime_.end(), 0);
    std::fill(updated_.begin(), updated_.end(), false);
}

void SandSim2D::igniteWood(int x, int y) {
    if (inBounds(x, y) && grid_[IX(x, y)] == SandMaterial::Wood) {
        grid_[IX(x, y)] = SandMaterial::Fire;
        lifetime_[IX(x, y)] = static_cast<uint8_t>(rng_() % 60 + 20);
        updated_[IX(x, y)] = true;
    }
}

void SandSim2D::updateSand(int x, int y, SandMaterial) {
    // Stagger submerged grains to model drag and avoid synchronized
    // alternating sheets of displaced water and falling sand.
    if (getCell(x, y + 1) == SandMaterial::Water &&
        (getCell(x - 1, y) == SandMaterial::Sand || getCell(x + 1, y) == SandMaterial::Sand) &&
        (rng_() & 3u) == 0u)
        return;
    auto sink = [&](int nx) {
        if (!isSwappable(nx, y + 1)) return false;
        swapCells(x, y, nx, y + 1);
        return true;
    };
    if (sink(x)) return;
    const int dir = rng_() % 2 ? 1 : -1;
    if (!sink(x + dir)) sink(x - dir);
}

void SandSim2D::updateWater(int x, int y) {
    // Shared by water and acid. Swapping preserves the source material.
    if (isEmpty(x, y + 1)) {
        swapCells(x, y, x, y + 1);
        return;
    }
    const int dir = rng_() % 2 ? 1 : -1;
    for (int ny : {y + 1, y}) {
        for (int nx : {x + dir, x - dir}) {
            if (isEmpty(nx, ny)) {
                swapCells(x, y, nx, ny);
                return;
            }
        }
    }
}

void SandSim2D::updateFire(int x, int y) {
    int idx = IX(x, y);
    uint8_t& life = lifetime_[idx];

    if (life == 0) {
        grid_[idx] = SandMaterial::Smoke;
        lifetime_[idx] = static_cast<uint8_t>(rng_() % 80 + 30);
        return;
    }
    --life;

    // Ignite adjacent wood
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            if (rng_() % 4 == 0) {
                igniteWood(x + dx, y + dy);
            }
        }
    }

    // Erratic upward movement
    int nx = x + static_cast<int>(rng_() % 3) - 1;
    int ny = y - (rng_() % 2); // upward bias
    if (nx != x || ny != y) {
        if (inBounds(nx, ny) && isEmpty(nx, ny)) {
            swapCells(x, y, nx, ny);
            return;
        }
    }
}

void SandSim2D::updateSmoke(int x, int y) {
    int idx = IX(x, y);
    uint8_t& life = lifetime_[idx];

    if (life == 0) {
        grid_[idx] = SandMaterial::Empty;
        return;
    }
    --life;

    // Rise with random drift
    int nx = x + static_cast<int>(rng_() % 3) - 1;
    int ny = y - 1;
    if (inBounds(nx, ny) && isEmpty(nx, ny)) {
        swapCells(x, y, nx, ny);
        return;
    }

    // Try staying in place with slight horizontal drift
    nx = x + static_cast<int>(rng_() % 3) - 1;
    if (nx != x && inBounds(nx, y) && isEmpty(nx, y)) {
        swapCells(x, y, nx, y);
        return;
    }
}

void SandSim2D::updateAcid(int x, int y) {
    // Dissolve adjacent non-stone materials
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            int ax = x + dx, ay = y + dy;
            if (!inBounds(ax, ay)) continue;
            auto m = grid_[IX(ax, ay)];
            if (m != SandMaterial::Empty && m != SandMaterial::Stone && m != SandMaterial::Acid) {
                if (rng_() % 3 == 0) {
                    setCell(ax, ay, SandMaterial::Empty);
                }
            }
        }
    }

    updateWater(x, y);
}

void SandSim2D::update(int substeps) {
    for (int step = 0; step < substeps; ++step) {
        // In-place swaps reserve moved particles until the next substep.
        std::fill(updated_.begin(), updated_.end(), false);

        // Process bottom-to-top for correct gravity
        for (int y = height_ - 1; y >= 0; --y) {
            // Vary scan direction so lateral flow has no persistent preferred side.
            const bool reverse = (rng_() & 1u) != 0;
            for (int col = 0; col < width_; ++col) {
                const int x = reverse ? width_ - 1 - col : col;
                const int idx = IX(x, y);
                if (updated_[idx]) continue;

                switch (grid_[idx]) {
                case SandMaterial::Sand:
                    updateSand(x, y, SandMaterial::Sand);
                    break;
                case SandMaterial::Water:
                    updateWater(x, y);
                    break;
                case SandMaterial::Fire:
                    updateFire(x, y);
                    break;
                case SandMaterial::Smoke:
                    updateSmoke(x, y);
                    break;
                case SandMaterial::Acid:
                    updateAcid(x, y);
                    break;
                default:
                    break; // Stone, Wood, Empty stay in place
                }
            }
        }
    }
}

} // namespace ArtifactCore
