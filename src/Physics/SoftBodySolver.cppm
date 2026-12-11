module;
#include <utility>
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <limits>
#include <unordered_map>

export module Physics.SoftBody;

import Container.NamedVector;

import Utils.Id;
import Core.Parallel;

namespace ArtifactCore {

/**
 * @brief ソフトボディ（布やゲル）を構成する質点
 */
export struct SoftBodyPoint {
    float x, y;
    float prevX, prevY;
    float mass;
    bool isPinned = false;
    float forceX = 0.0f, forceY = 0.0f;
};

/**
 * @brief 質点間の距離拘束（バネ）
 */
export struct SoftBodyConstraint {
    int p1Idx;
    int p2Idx;
    float restDistance;
    float stiffness = 1.0f;
    float accumulatedStress = 0.0f;
};

export struct SoftBodyVolumeTriangle {
    int i0, i1, i2;
    float restArea;
};

export struct SoftBodyWind {
    float directionX = 1.0f;
    float directionY = 0.0f;
    float strength = 0.0f;
    float turbulence = 0.0f;
    float turbulenceFrequency = 1.0f;
};

export struct SoftBodyUVVertex {
    float x = 0.0f;
    float y = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
};

export struct SoftBodySnapshot {
    std::vector<SoftBodyPoint> points;
    std::vector<SoftBodyConstraint> constraints;
    std::vector<SoftBodyVolumeTriangle> volumeTriangles;
    SoftBodyWind wind;
    float turbulenceTime = 0.0f;
    float accumulatedTime = 0.0f;
    int gridColumns = 0;
    int gridRows = 0;
};

/**
 * @brief ソフトボディの衝突対象
 */
export struct SoftBodyCollider {
    enum class Type {
        Plane,
        Box,
        Circle,
        Polygon
    };

    Type type = Type::Plane;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float radius = 0.0f;
    float restitution = 0.25f;
    float friction = 0.15f;
    bool enabled = true;
    // Interleaved outline vertices (x0, y0, x1, y1, ...) used by Type::Polygon.
    std::vector<float> polygonPoints;
};

/**
 * @brief Verlet 積分を用いたシンプルなソフトボディソルバー
 */
export class SoftBodySolver {
public:
    SoftBodySolver() = default;

    void setGravity(float gx, float gy) {
        gravityX_ = gx;
        gravityY_ = gy;
    }

    // Air drag is expressed per second so a configured material behaves the
    // same at every fixed simulation rate.  It is intentionally separate
    // from collision damping, which only affects contact response.
    void setLinearDamping(float damping) {
        linearDamping_ = std::max(0.0f, damping);
    }

    void setConstraintIterations(int iterations) {
        constraintIterations_ = std::max(1, iterations);
    }

    void setCollisionIterations(int iterations) {
        collisionIterations_ = std::max(1, iterations);
    }

    void setCollisionDamping(float damping) {
        collisionDamping_ = std::clamp(damping, 0.0f, 1.0f);
    }

    void setFixedTimeStep(float seconds) {
        fixedTimeStep_ = std::clamp(seconds, 1.0f / 1000.0f, 1.0f / 15.0f);
    }

    float fixedTimeStep() const { return fixedTimeStep_; }

    void setMaxSubsteps(int count) {
        maxSubsteps_ = std::clamp(count, 1, 32);
    }

    int maxSubsteps() const { return maxSubsteps_; }

    void reduceGridResolution(float scale) {
        if (gridColumns_ < 3 || gridRows_ < 3 ||
            points_.size() != static_cast<std::size_t>(gridColumns_ * gridRows_)) return;
        scale = std::clamp(scale, 0.25f, 1.0f);
        if (scale >= 0.999f || scale >= appliedGridLodScale_) return;

        const auto oldPoints = points_;
        if (!hasGridLodBackup_) {
            gridLodBackupPoints_ = points_;
            gridLodBackupConstraints_ = constraints_;
            gridLodBackupVolumeTriangles_ = volumeTriangles_;
            gridLodBackupColumns_ = gridColumns_;
            gridLodBackupRows_ = gridRows_;
            hasGridLodBackup_ = true;
        }
        const int oldColumns = gridColumns_;
        const int oldRows = gridRows_;
        const int baseColumns = hasGridLodBackup_ ? gridLodBackupColumns_ : oldColumns;
        const int baseRows = hasGridLodBackup_ ? gridLodBackupRows_ : oldRows;
        const int newColumns = std::max(2, static_cast<int>(std::lround((baseColumns - 1) * scale)) + 1);
        const int newRows = std::max(2, static_cast<int>(std::lround((baseRows - 1) * scale)) + 1);
        const auto& srcPoints = hasGridLodBackup_ ? gridLodBackupPoints_ : oldPoints;
        NamedVector<SoftBodyPoint> newPoints;
        newPoints.reserve(static_cast<std::size_t>(newColumns * newRows));
        for (int y = 0; y < newRows; ++y) {
            const int sourceY = std::clamp(static_cast<int>(std::lround(
                static_cast<float>(y) * static_cast<float>(baseRows - 1) /
                static_cast<float>(newRows - 1))), 0, baseRows - 1);
            for (int x = 0; x < newColumns; ++x) {
                const int sourceX = std::clamp(static_cast<int>(std::lround(
                    static_cast<float>(x) * static_cast<float>(baseColumns - 1) /
                    static_cast<float>(newColumns - 1))), 0, baseColumns - 1);
                newPoints.append(srcPoints[static_cast<std::size_t>(sourceY * baseColumns + sourceX)]);
            }
        }
        points_.clear();
        points_.reserve(newPoints.size());
        for (const auto& point : newPoints) {
            points_.push_back(point);
        }
        constraints_.clear();
        volumeTriangles_.clear();
        gridColumns_ = newColumns;
        gridRows_ = newRows;
        const auto addGridConstraint = [this](int a, int b, float stiffness) {
            addConstraint(a, b, stiffness);
        };
        for (int y = 0; y < newRows; ++y) {
            for (int x = 0; x < newColumns; ++x) {
                const int index = y * newColumns + x;
                if (x + 1 < newColumns) addGridConstraint(index, index + 1, 1.0f);
                if (y + 1 < newRows) addGridConstraint(index, index + newColumns, 1.0f);
                if (x + 1 < newColumns && y + 1 < newRows) {
                    addGridConstraint(index, index + newColumns + 1, 0.5f);
                    addGridConstraint(index + 1, index + newColumns, 0.5f);
                }
            }
        }
        volumeTriangles_.reserve(static_cast<std::size_t>(
            (newColumns - 1) * (newRows - 1) * 2));
        for (int y = 0; y + 1 < newRows; ++y) {
            for (int x = 0; x + 1 < newColumns; ++x) {
                const int topLeft = y * newColumns + x;
                const int topRight = topLeft + 1;
                const int bottomLeft = topLeft + newColumns;
                const int bottomRight = bottomLeft + 1;
                addVolumeTriangle(topLeft, topRight, bottomLeft);
                addVolumeTriangle(topRight, bottomRight, bottomLeft);
            }
        }
        appliedGridLodScale_ = scale;
    }

    void restoreGridResolution() {
        if (!hasGridLodBackup_) return;
        points_ = std::move(gridLodBackupPoints_);
        constraints_ = std::move(gridLodBackupConstraints_);
        volumeTriangles_ = std::move(gridLodBackupVolumeTriangles_);
        gridColumns_ = gridLodBackupColumns_;
        gridRows_ = gridLodBackupRows_;
        gridLodBackupPoints_.clear();
        gridLodBackupConstraints_.clear();
        gridLodBackupVolumeTriangles_.clear();
        hasGridLodBackup_ = false;
        appliedGridLodScale_ = 1.0f;
    }

    SoftBodySnapshot snapshot() const {
        SoftBodySnapshot result;
        result.points = points_;
        result.constraints = constraints_;
        const bool gridTriangles = gridColumns_ >= 2 && gridRows_ >= 2 &&
            points_.size() == static_cast<std::size_t>(gridColumns_ * gridRows_);
        if (!gridTriangles) {
            result.volumeTriangles = volumeTriangles_;
        }
        result.wind = wind_;
        result.turbulenceTime = turbulenceTime_;
        result.accumulatedTime = accumulatedTime_;
        result.gridColumns = gridColumns_;
        result.gridRows = gridRows_;
        return result;
    }

    bool canRestoreSnapshot(const SoftBodySnapshot& snapshot) const {
        const auto hasValidPoint = [&snapshot](int index) {
            return index >= 0 &&
                   index < static_cast<int>(snapshot.points.size());
        };
        for (const auto& constraint : snapshot.constraints) {
            if (!hasValidPoint(constraint.p1Idx) ||
                !hasValidPoint(constraint.p2Idx)) {
                return false;
            }
        }
        for (const auto& triangle : snapshot.volumeTriangles) {
            if (!hasValidPoint(triangle.i0) || !hasValidPoint(triangle.i1) ||
                !hasValidPoint(triangle.i2) || !std::isfinite(triangle.restArea) ||
                triangle.restArea < 0.0f) {
                return false;
            }
        }
        if (snapshot.gridColumns < 0 || snapshot.gridRows < 0 ||
            (snapshot.gridColumns > 0 && snapshot.gridRows > 0 &&
             snapshot.points.size() != static_cast<std::size_t>(
                 snapshot.gridColumns * snapshot.gridRows))) {
            return false;
        }
        return true;
    }

    bool restoreSnapshot(const SoftBodySnapshot& snapshot) {
        if (!canRestoreSnapshot(snapshot)) {
            return false;
        }
        const bool gridShapeChanged = snapshot.gridColumns != gridColumns_ ||
                                      snapshot.gridRows != gridRows_;
        points_ = snapshot.points;
        constraints_ = snapshot.constraints;
        const bool isGridSnapshot = snapshot.gridColumns >= 2 &&
            snapshot.gridRows >= 2 &&
            snapshot.points.size() == static_cast<std::size_t>(
                snapshot.gridColumns * snapshot.gridRows);
        if (!snapshot.volumeTriangles.empty()) {
            volumeTriangles_ = snapshot.volumeTriangles;
        } else if (isGridSnapshot && gridShapeChanged) {
            volumeTriangles_.clear();
            volumeTriangles_.reserve(static_cast<std::size_t>(
                (snapshot.gridColumns - 1) * (snapshot.gridRows - 1) * 2));
            for (int y = 0; y + 1 < snapshot.gridRows; ++y) {
                for (int x = 0; x + 1 < snapshot.gridColumns; ++x) {
                    const int topLeft = y * snapshot.gridColumns + x;
                    const int topRight = topLeft + 1;
                    const int bottomLeft = topLeft + snapshot.gridColumns;
                    const int bottomRight = bottomLeft + 1;
                    addVolumeTriangle(topLeft, topRight, bottomLeft);
                    addVolumeTriangle(topRight, bottomRight, bottomLeft);
                }
            }
        } else if (!isGridSnapshot) {
            volumeTriangles_.clear();
        }
        wind_ = snapshot.wind;
        turbulenceTime_ = snapshot.turbulenceTime;
        accumulatedTime_ = std::clamp(snapshot.accumulatedTime, 0.0f,
                                      fixedTimeStep_ * static_cast<float>(maxSubsteps_));
        gridColumns_ = snapshot.gridColumns;
        gridRows_ = snapshot.gridRows;
        return true;
    }

    void addPoint(float x, float y, float mass = 1.0f, bool pinned = false) {
        points_.push_back({x, y, x, y, mass, pinned});
    }

    void addConstraint(int p1, int p2, float stiffness = 1.0f) {
        if (p1 >= points_.size() || p2 >= points_.size()) return;
        const auto& pt1 = points_[p1];
        const auto& pt2 = points_[p2];
        float dx = pt1.x - pt2.x;
        float dy = pt1.y - pt2.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        constraints_.push_back({p1, p2, dist, stiffness});
    }

    /**
     * @brief 長方形グリッドのソフトボディ（布）を生成する
     * @param shearStiffness せん断（斜め）拘束の強さ。0以下でスキップ
     * @param bendStiffness 曲げ（1スキップ）拘束の強さ。0以下でスキップ
     */
    void buildGrid(float left,
                   float top,
                   float width,
                   float height,
                   int columns,
                   int rows,
                   float pointMass = 1.0f,
                   float stiffness = 1.0f,
                   bool pinTopRow = true,
                   float shearStiffness = 0.5f,
                   float bendStiffness = 0.3f) {
        clear();

        const int safeColumns = std::max(2, columns);
        const int safeRows = std::max(2, rows);
        gridColumns_ = safeColumns;
        gridRows_ = safeRows;
        const float stepX = width / static_cast<float>(safeColumns - 1);
        const float stepY = height / static_cast<float>(safeRows - 1);
        const int baseIndex = static_cast<int>(points_.size());

        for (int y = 0; y < safeRows; ++y) {
            for (int x = 0; x < safeColumns; ++x) {
                const bool pinned = pinTopRow && y == 0;
                addPoint(left + stepX * static_cast<float>(x),
                         top + stepY * static_cast<float>(y),
                         pointMass,
                         pinned);
            }
        }

        for (int y = 0; y < safeRows; ++y) {
            for (int x = 0; x < safeColumns; ++x) {
                const int idx = baseIndex + y * safeColumns + x;
                // Structural: horizontal
                if (x + 1 < safeColumns) {
                    addConstraint(idx, idx + 1, stiffness);
                }
                // Structural: vertical
                if (y + 1 < safeRows) {
                    addConstraint(idx, idx + safeColumns, stiffness);
                }
                // Shear: diagonal (x,y) -> (x+1,y+1)
                if (shearStiffness > 0.0f && x + 1 < safeColumns && y + 1 < safeRows) {
                    addConstraint(idx, idx + safeColumns + 1, shearStiffness);
                }
                // Shear: anti-diagonal (x+1,y) -> (x,y+1)
                if (shearStiffness > 0.0f && x + 1 < safeColumns && y + 1 < safeRows) {
                    addConstraint(idx + 1, idx + safeColumns, shearStiffness);
                }
                // Bend: horizontal skip-one
                if (bendStiffness > 0.0f && x + 2 < safeColumns) {
                    addConstraint(idx, idx + 2, bendStiffness);
                }
                // Bend: vertical skip-one
                if (bendStiffness > 0.0f && y + 2 < safeRows) {
                    addConstraint(idx, idx + safeColumns * 2, bendStiffness);
                }
            }
        }
        volumeTriangles_.reserve(static_cast<std::size_t>(
            (safeColumns - 1) * (safeRows - 1) * 2));
        for (int y = 0; y + 1 < safeRows; ++y) {
            for (int x = 0; x + 1 < safeColumns; ++x) {
                const int topLeft = baseIndex + y * safeColumns + x;
                const int topRight = topLeft + 1;
                const int bottomLeft = topLeft + safeColumns;
                const int bottomRight = bottomLeft + 1;
                addVolumeTriangle(topLeft, topRight, bottomLeft);
                addVolumeTriangle(topRight, bottomRight, bottomLeft);
            }
        }
        captureRestState();
    }

    /**
     * @brief 構築直後の状態を「初期形状」として保持する
     *
     * 巻き戻しやシークで simulation clock を切り離したとき、キャッシュミス
     * では何も復元できず、直前の解が新しい clock に参加してしまう。この
     * 保持があれば、キャッシュに依らず常に構築形状へ戻せる。
     */
    void captureRestState() {
        restPoints_ = points_;
        restConstraints_ = constraints_;
        restVolumeTriangles_ = volumeTriangles_;
        restGridColumns_ = gridColumns_;
        restGridRows_ = gridRows_;
        hasRestState_ = true;
    }

    bool hasRestState() const { return hasRestState_; }

    /**
     * @brief 構築形状へ戻す。保持が無い場合は何もしない
     * @return 実際に初期形状へ戻したか
     */
    bool resetToRestState() {
        if (!hasRestState_) return false;
        points_ = restPoints_;
        constraints_ = restConstraints_;
        volumeTriangles_ = restVolumeTriangles_;
        gridColumns_ = restGridColumns_;
        gridRows_ = restGridRows_;
        accumulatedTime_ = 0.0f;
        turbulenceTime_ = 0.0f;
        // Rewinding clears the accumulated tearing stress so a later forward
        // pass is not judged against strain built up before the seek.
        for (auto& constraint : constraints_) {
            constraint.accumulatedStress = 0.0f;
        }
        return true;
    }

    /**
     * @brief 直線チェーンのソフトボディを生成する
     */
    void buildHair(float left, float top, float width, float length,
                   int strandCount, int pointsPerStrand,
                   float stretchStiffness, float bendStiffness) {
        clear();
        strandCount = std::clamp(strandCount, 2, 32);
        hairPointsPerStrand_ = std::clamp(pointsPerStrand, 2, 32);
        const float pointSpacing = length / static_cast<float>(hairPointsPerStrand_ - 1);
        for (int strand = 0; strand < strandCount; ++strand) {
            const float rootX = left + width * static_cast<float>(strand) /
                                           static_cast<float>(strandCount - 1);
            const int root = static_cast<int>(points_.size());
            for (int point = 0; point < hairPointsPerStrand_; ++point) {
                addPoint(rootX, top + pointSpacing * static_cast<float>(point),
                         1.0f, point == 0);
                if (point > 0) {
                    addConstraint(root + point - 1, root + point, stretchStiffness);
                }
                if (point > 1 && bendStiffness > 0.0f) {
                    addConstraint(root + point - 2, root + point, bendStiffness);
                }
            }
        }
        captureRestState();
    }

    int hairPointsPerStrand() const { return hairPointsPerStrand_; }

    void setHairBaseAcceleration(float x, float y) {
        hairBaseAccelerationX_ = std::isfinite(x) ? std::clamp(x, -10000.0f, 10000.0f) : 0.0f;
        hairBaseAccelerationY_ = std::isfinite(y) ? std::clamp(y, -10000.0f, 10000.0f) : 0.0f;
    }

    void buildChain(float startX,
                    float startY,
                    float endX,
                    float endY,
                    int segments,
                    float pointMass = 1.0f,
                    float stiffness = 1.0f,
                    bool pinEnds = false) {
        clear();

        const int safeSegments = std::max(2, segments);
        const int baseIndex = static_cast<int>(points_.size());
        for (int i = 0; i < safeSegments; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(safeSegments - 1);
            const bool pinned = pinEnds && (i == 0 || i == safeSegments - 1);
            addPoint(startX + (endX - startX) * t,
                     startY + (endY - startY) * t,
                     pointMass,
                     pinned);
        }
        for (int i = 0; i + 1 < safeSegments; ++i) {
            addConstraint(baseIndex + i, baseIndex + i + 1, stiffness);
        }
        captureRestState();
    }

    int addCollider(const SoftBodyCollider& collider) {
        colliders_.push_back(collider);
        return static_cast<int>(colliders_.size()) - 1;
    }

    void clearColliders() {
        colliders_.clear();
    }

    // ─── Self-collision ───
    void setSelfCollisionEnabled(bool enabled) { selfCollisionEnabled_ = enabled; }
    bool isSelfCollisionEnabled() const { return selfCollisionEnabled_; }
    void setSelfCollisionRadius(float radius) { selfCollisionRadius_ = std::max(0.0f, radius); }
    float selfCollisionRadius() const { return selfCollisionRadius_; }

    // ─── Dynamic remeshing ───
    void setRemeshingEnabled(bool enabled) { remeshingEnabled_ = enabled; }
    bool isRemeshingEnabled() const { return remeshingEnabled_; }
    void setSubdivideThreshold(float t) { subdivideThreshold_ = std::max(1.1f, t); }
    void setCollapseThreshold(float t) { collapseThreshold_ = std::clamp(t, 0.0f, 0.9f); }
    void setMinSegmentLength(float len) { minSegmentLength_ = std::max(1.0f, len); }
    float subdivideThreshold() const { return subdivideThreshold_; }
    float collapseThreshold() const { return collapseThreshold_; }
    float minSegmentLength() const { return minSegmentLength_; }

    // ─── Tearing ───
    void setTearingEnabled(bool enabled) { tearingEnabled_ = enabled; }
    bool isTearingEnabled() const { return tearingEnabled_; }
    void setMaxStrain(float strain) { maxStrain_ = std::max(0.1f, strain); }
    float maxStrain() const { return maxStrain_; }
    int getConstraintCount() const { return static_cast<int>(constraints_.size()); }

    // ─── Triangle area preservation ───
    void addVolumeTriangle(int i0, int i1, int i2) {
        if (i0 < 0 || i1 < 0 || i2 < 0 ||
            i0 >= static_cast<int>(points_.size()) ||
            i1 >= static_cast<int>(points_.size()) ||
            i2 >= static_cast<int>(points_.size())) return;
        auto& p0 = points_[i0], p1 = points_[i1], p2 = points_[i2];
        float area = 0.5f * std::abs((p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y));
        if (!std::isfinite(area) || area <= 1e-6f) return;
        volumeTriangles_.push_back({i0, i1, i2, area});
    }

    void clearVolumeTriangles() { volumeTriangles_.clear(); }
    void setPressureStiffness(float stiffness) {
        pressureStiffness_ = std::isfinite(stiffness)
            ? std::clamp(stiffness, 0.0f, 1.0f)
            : 0.0f;
    }
    float pressureStiffness() const { return pressureStiffness_; }

    // ─── Wind / Turbulence ───
    void setWind(float dirX, float dirY, float strength) {
        wind_.directionX = dirX; wind_.directionY = dirY; wind_.strength = strength;
    }
    void setTurbulence(float strength, float frequency = 1.0f) {
        wind_.turbulence = strength; wind_.turbulenceFrequency = frequency;
    }
    const SoftBodyWind& getWind() const { return wind_; }
    void clearWind() { wind_ = {}; }

    /**
     * @brief シミュレーションを 1 ステップ進める
     */
    void update(float elapsedSeconds, int iterations = -1) {
        update(elapsedSeconds, gravityX_, gravityY_, iterations);
    }

    void update(float elapsedSeconds, float gravityX, float gravityY, int iterations = -1) {
        if (points_.empty() || elapsedSeconds <= 0.0f) return;

        // Keep simulation results stable across 24/30/60 fps playback and
        // cap catch-up work instead of allowing a delayed frame to explode.
        const float maximumAccumulatedTime =
            fixedTimeStep_ * static_cast<float>(maxSubsteps_);
        accumulatedTime_ = std::min(
            accumulatedTime_ + std::min(elapsedSeconds, maximumAccumulatedTime),
            maximumAccumulatedTime);
        int substeps = 0;
        while (accumulatedTime_ + 1e-6f >= fixedTimeStep_ &&
               substeps < maxSubsteps_) {
            simulateStep(fixedTimeStep_, gravityX, gravityY, iterations);
            accumulatedTime_ -= fixedTimeStep_;
            ++substeps;
        }
    }

    // iterations <= 0 keeps the current constraintIterations_ setting.
    void simulateStep(float dt, float gravityX, float gravityY, int iterations = -1) {
        if (points_.empty()) return;
        if (dt <= 0.0f) return;

        gravityX_ = gravityX;
        gravityY_ = gravityY;
        if (iterations > 0) {
            constraintIterations_ = std::max(1, iterations);
        }
        dt = std::min(dt, 0.05f); // clamp to avoid explosion

        // Wind phase accumulation
        turbulenceTime_ += dt * wind_.turbulenceFrequency;

        // 1. 積分（移動）+ 外力（風/乱流）
        Parallel::ForSize(0, points_.size(), points_.size(), [&](std::size_t pointIndex) {
            auto& p = points_[pointIndex];
            if (p.isPinned) return;

            float vx = (p.x - p.prevX);
            float vy = (p.y - p.prevY);

            // Wind force
            float windForceX = wind_.directionX * wind_.strength;
            float windForceY = wind_.directionY * wind_.strength;

            // Turbulence force (sinusoidal noise)
            float turbX = std::sin(turbulenceTime_ + p.x * 0.01f) * wind_.turbulence;
            float turbY = std::cos(turbulenceTime_ + p.y * 0.01f) * wind_.turbulence;

            // Accumulated external forces
            vx += (gravityX + windForceX + turbX + p.forceX - hairBaseAccelerationX_) * dt * dt;
            vy += (gravityY + windForceY + turbY + p.forceY - hairBaseAccelerationY_) * dt * dt;
            p.forceX = 0.0f; p.forceY = 0.0f;

            // Keep the legacy numerical damping, then apply the authored
            // air drag in units of 1/s. This keeps free-fall stable while
            // allowing per-layer drag without a frame-rate dependency.
            const float damping = 0.999f /
                (1.0f + linearDamping_ * dt);
            vx *= damping;
            vy *= damping;

            p.prevX = p.x;
            p.prevY = p.y;

            p.x += vx;
            p.y += vy;
        });

        // 2. 拘束解決（反復計算）+ 破断検出
        std::vector<int> constraintsToRemove;
        for (int iter = 0; iter < constraintIterations_; ++iter) {
            for (size_t ci = 0; ci < constraints_.size(); ++ci) {
                auto& c = constraints_[ci];
                auto& p1 = points_[c.p1Idx];
                auto& p2 = points_[c.p2Idx];

                float dx = p2.x - p1.x;
                float dy = p2.y - p1.y;
                float currentDist = std::sqrt(dx * dx + dy * dy);
                if (currentDist < 1e-6f) continue;

                // Strain for tearing
                float strain = currentDist / c.restDistance;
                c.accumulatedStress = std::max(c.accumulatedStress, strain);

                if (tearingEnabled_ && strain > maxStrain_) {
                    constraintsToRemove.push_back(static_cast<int>(ci));
                    continue;
                }

                float delta = (currentDist - c.restDistance) / currentDist;
                float forceX = dx * 0.5f * delta * c.stiffness;
                float forceY = dy * 0.5f * delta * c.stiffness;

                if (!p1.isPinned) { p1.x += forceX; p1.y += forceY; }
                if (!p2.isPinned) { p2.x -= forceX; p2.y -= forceY; }
            }
        }

        // Remove broken constraints (reverse order to keep indices valid)
        if (!constraintsToRemove.empty()) {
            std::sort(constraintsToRemove.begin(), constraintsToRemove.end(), std::greater<>());
            for (int ci : constraintsToRemove) {
                if (ci < static_cast<int>(constraints_.size()))
                    constraints_.erase(constraints_.begin() + ci);
            }
        }

        // 2b. 自己衝突解決 (点-線分、空間ハッシュ broadphase)
        resolveSelfCollision();

        // 2c. 動的リメッシュ（subdivision / collapse）
        if (remeshingEnabled_) {
            // Collection phase: gather splits and collapses
            std::vector<std::pair<int, int>> splits; // constraint index, new point index
            std::vector<int> collapses; // constraint index to collapse
            for (size_t ci = 0; ci < constraints_.size(); ++ci) {
                auto& c = constraints_[ci];
                auto& p1 = points_[c.p1Idx];
                auto& p2 = points_[c.p2Idx];
                float dx = p2.x - p1.x;
                float dy = p2.y - p1.y;
                float currentDist = std::sqrt(dx * dx + dy * dy);
                if (currentDist < 1e-6f) continue;
                float strain = currentDist / c.restDistance;
                if (strain > subdivideThreshold_ && currentDist > minSegmentLength_) {
                    int newIdx = static_cast<int>(points_.size());
                    points_.push_back({
                        (p1.x + p2.x) * 0.5f, (p1.y + p2.y) * 0.5f,
                        (p1.x + p2.x) * 0.5f, (p1.y + p2.y) * 0.5f,
                        (p1.mass + p2.mass) * 0.5f, false
                    });
                    splits.emplace_back(static_cast<int>(ci), newIdx);
                } else if (strain < collapseThreshold_) {
                    collapses.push_back(static_cast<int>(ci));
                }
            }
            // Apply splits (reverse order to keep indices)
            for (auto it = splits.rbegin(); it != splits.rend(); ++it) {
                int ci = it->first;
                int newIdx = it->second;
                if (ci >= static_cast<int>(constraints_.size())) continue;
                auto& c = constraints_[ci];
                int oldP2 = c.p2Idx;
                float halfRest = c.restDistance * 0.5f;
                // Replace original constraint: p1 <-> new
                c.p2Idx = newIdx;
                c.restDistance = halfRest;
                // Add new constraint: new <-> oldP2
                addConstraint(newIdx, oldP2, c.stiffness);
            }
            // Apply collapses: merge p1 into p2, redirect all constraints referencing p1
            for (int ci : collapses) {
                if (ci >= static_cast<int>(constraints_.size())) continue;
                auto& c = constraints_[ci];
                int keepIdx = c.p2Idx;
                int removeIdx = c.p1Idx;
                if (points_[removeIdx].isPinned && !points_[keepIdx].isPinned)
                    std::swap(keepIdx, removeIdx);
                // Redirect all constraints referencing removeIdx to keepIdx
                for (auto& oc : constraints_) {
                    if (oc.p1Idx == removeIdx) oc.p1Idx = keepIdx;
                    if (oc.p2Idx == removeIdx) oc.p2Idx = keepIdx;
                }
                // Remove the constraint itself (will be removed below)
            }
            // Clean degenerate constraints (self-referencing)
            constraints_.erase(
                std::remove_if(constraints_.begin(), constraints_.end(),
                    [](const SoftBodyConstraint& x) { return x.p1Idx == x.p2Idx; }),
                constraints_.end());
        }

        // 3. Local triangle area preservation
        if (pressureStiffness_ > 0.0f && !tearingEnabled_ &&
            !volumeTriangles_.empty()) {
            for (auto& tri : volumeTriangles_) {
                auto& p0 = points_[tri.i0];
                auto& p1 = points_[tri.i1];
                auto& p2 = points_[tri.i2];
                const float cross = (p1.x - p0.x) * (p2.y - p0.y) -
                                    (p2.x - p0.x) * (p1.y - p0.y);
                const float signedArea = 0.5f * cross;
                const float area = std::abs(signedArea);
                if (area <= 1e-6f || tri.restArea <= 1e-6f) continue;

                const float orientation = signedArea >= 0.0f ? 1.0f : -1.0f;
                const float g0x = orientation * 0.5f * (p1.y - p2.y);
                const float g0y = orientation * 0.5f * (p2.x - p1.x);
                const float g1x = orientation * 0.5f * (p2.y - p0.y);
                const float g1y = orientation * 0.5f * (p0.x - p2.x);
                const float g2x = orientation * 0.5f * (p0.y - p1.y);
                const float g2y = orientation * 0.5f * (p1.x - p0.x);
                const auto inverseMass = [](const SoftBodyPoint& point) {
                    return point.isPinned || !std::isfinite(point.mass) ||
                                   point.mass <= 1e-6f
                        ? 0.0f
                        : 1.0f / point.mass;
                };
                const float w0 = inverseMass(p0);
                const float w1 = inverseMass(p1);
                const float w2 = inverseMass(p2);
                const float denominator =
                    w0 * (g0x * g0x + g0y * g0y) +
                    w1 * (g1x * g1x + g1y * g1y) +
                    w2 * (g2x * g2x + g2y * g2y);
                if (denominator <= 1e-8f) continue;

                const float correction =
                    (area - tri.restArea) * pressureStiffness_ / denominator;
                p0.x -= correction * w0 * g0x;
                p0.y -= correction * w0 * g0y;
                p1.x -= correction * w1 * g1x;
                p1.y -= correction * w1 * g1y;
                p2.x -= correction * w2 * g2x;
                p2.y -= correction * w2 * g2y;
            }
        }

        // 4. 衝突解決
        for (int i = 0; i < collisionIterations_; ++i) {
            for (auto& p : points_) {
                if (p.isPinned) continue;
                resolveColliders(p);
            }
        }

        // 5. 発散ガード: 非有限化した質点を最後の有限位置へ戻し、
        // 1 点の爆発がソルバー全体に伝播しないようにする。
        for (auto& p : points_) {
            const bool posBad = !std::isfinite(p.x) || !std::isfinite(p.y);
            const bool prevBad =
                !std::isfinite(p.prevX) || !std::isfinite(p.prevY);
            if (!posBad && !prevBad) continue;
            if (posBad) {
                p.x = prevBad ? 0.0f : p.prevX;
                p.y = prevBad ? 0.0f : p.prevY;
            }
            p.prevX = p.x;
            p.prevY = p.y;
        }
    }

    void clear() {
        hairPointsPerStrand_ = 0;
        setHairBaseAcceleration(0.0f, 0.0f);
        points_.clear();
        constraints_.clear();
        colliders_.clear();
        volumeTriangles_.clear();
        wind_ = {};
        gridColumns_ = 0;
        gridRows_ = 0;
        appliedGridLodScale_ = 1.0f;
        gridLodBackupPoints_.clear();
        gridLodBackupConstraints_.clear();
        gridLodBackupVolumeTriangles_.clear();
        gridLodBackupColumns_ = 0;
        gridLodBackupRows_ = 0;
        hasGridLodBackup_ = false;
        // The rest state describes the geometry clear() is about to discard,
        // so it must not survive as a stale reset target.
        restPoints_.clear();
        restConstraints_.clear();
        restVolumeTriangles_.clear();
        restGridColumns_ = 0;
        restGridRows_ = 0;
        hasRestState_ = false;
        accumulatedTime_ = 0.0f;
    }

    const std::vector<SoftBodyPoint>& getPoints() const { return points_; }
    const std::vector<SoftBodyConstraint>& getConstraints() const { return constraints_; }
    const std::vector<SoftBodyCollider>& getColliders() const { return colliders_; }
    const std::vector<SoftBodyVolumeTriangle>& getVolumeTriangles() const { return volumeTriangles_; }
    size_t pointCount() const noexcept { return points_.size(); }
    const SoftBodyPoint& point(size_t i) const { return points_[i]; }
    size_t constraintCount() const noexcept { return constraints_.size(); }
    int gridColumns() const { return gridColumns_; }
    int gridRows() const { return gridRows_; }

    std::vector<SoftBodyUVVertex> getUVVertices() const {
        std::vector<SoftBodyUVVertex> vertices;
        if (gridColumns_ < 2 || gridRows_ < 2 ||
            points_.size() != static_cast<std::size_t>(gridColumns_ * gridRows_)) {
            return {};
        }
        vertices.reserve(points_.size());
        const float invColumns = 1.0f / static_cast<float>(gridColumns_ - 1);
        const float invRows = 1.0f / static_cast<float>(gridRows_ - 1);
        for (int y = 0; y < gridRows_; ++y) {
            for (int x = 0; x < gridColumns_; ++x) {
                const auto& point = points_[static_cast<std::size_t>(y * gridColumns_ + x)];
                vertices.push_back({point.x, point.y,
                                    static_cast<float>(x) * invColumns,
                                    static_cast<float>(y) * invRows});
            }
        }
        return vertices;
    }

    std::vector<std::uint32_t> getGridTriangleIndices() const {
        NamedVector<std::uint32_t> indices;
        if (gridColumns_ < 2 || gridRows_ < 2 ||
            points_.size() != static_cast<std::size_t>(gridColumns_ * gridRows_)) {
            return {};
        }
        indices.reserve(static_cast<std::size_t>((gridColumns_ - 1) *
                                                 (gridRows_ - 1) * 6));
        const auto index = [this](int x, int y) {
            return static_cast<std::uint32_t>(y * gridColumns_ + x);
        };
        for (int y = 0; y + 1 < gridRows_; ++y) {
            for (int x = 0; x + 1 < gridColumns_; ++x) {
                const std::uint32_t p0 = index(x, y);
                const std::uint32_t p1 = index(x + 1, y);
                const std::uint32_t p2 = index(x + 1, y + 1);
                const std::uint32_t p3 = index(x, y + 1);
                indices.append(p0);
                indices.append(p1);
                indices.append(p2);
                indices.append(p0);
                indices.append(p2);
                indices.append(p3);
            }
        }
        return indices.toStdVector();
    }

private:
    // Point-vs-edge self collision with a spatial hash broadphase.
    // Candidate order is normalized (edge index, then ascending point
    // index) so results stay deterministic and match the previous
    // brute-force visit order. The hash is rebuilt from positions at the
    // start of the phase; pushes applied during resolution are smaller
    // than one cell, so candidates remain a superset of true hits.
    void resolveSelfCollision() {
        if (!selfCollisionEnabled_ || selfCollisionRadius_ <= 0.0f) return;
        const float sr = selfCollisionRadius_;
        const float srSq = sr * sr;
        const float invCell = 1.0f / std::max(sr, 1e-4f);

        selfCollisionGrid_.clear();
        for (int i = 0; i < static_cast<int>(points_.size()); ++i) {
            const auto& p = points_[static_cast<std::size_t>(i)];
            const long long cx = static_cast<long long>(std::floor(p.x * invCell));
            const long long cy = static_cast<long long>(std::floor(p.y * invCell));
            const std::uint64_t key =
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cx)) << 32) ^
                static_cast<std::uint64_t>(static_cast<std::uint32_t>(cy));
            selfCollisionGrid_[key].push_back(i);
        }

        for (const auto& c : constraints_) {
            if (c.p1Idx < 0 || c.p2Idx < 0 ||
                c.p1Idx >= static_cast<int>(points_.size()) ||
                c.p2Idx >= static_cast<int>(points_.size())) continue;
            const auto& ep1 = points_[static_cast<std::size_t>(c.p1Idx)];
            const auto& ep2 = points_[static_cast<std::size_t>(c.p2Idx)];

            // Expand by one extra cell (sr) so points that move <0.65*sr
            // during earlier edge pushes are not missed for later edges.
            const float expand = sr * 2.0f;
            const long long minCx = static_cast<long long>(
                std::floor((std::min(ep1.x, ep2.x) - expand) * invCell));
            const long long maxCx = static_cast<long long>(
                std::floor((std::max(ep1.x, ep2.x) + expand) * invCell));
            const long long minCy = static_cast<long long>(
                std::floor((std::min(ep1.y, ep2.y) - expand) * invCell));
            const long long maxCy = static_cast<long long>(
                std::floor((std::max(ep1.y, ep2.y) + expand) * invCell));

            selfCollisionCandidates_.clear();
            for (long long gy = minCy; gy <= maxCy; ++gy) {
                for (long long gx = minCx; gx <= maxCx; ++gx) {
                    const std::uint64_t key =
                        (static_cast<std::uint64_t>(static_cast<std::uint32_t>(gx)) << 32) ^
                        static_cast<std::uint64_t>(static_cast<std::uint32_t>(gy));
                    const auto it = selfCollisionGrid_.find(key);
                    if (it == selfCollisionGrid_.end()) continue;
                    for (int idx : it->second) {
                        selfCollisionCandidates_.push_back(idx);
                    }
                }
            }
            std::sort(selfCollisionCandidates_.begin(), selfCollisionCandidates_.end());

            for (int ptIdx : selfCollisionCandidates_) {
                if (ptIdx == c.p1Idx || ptIdx == c.p2Idx) continue;
                auto& p = points_[static_cast<std::size_t>(ptIdx)];
                if (p.isPinned) continue;

                auto& p1 = points_[static_cast<std::size_t>(c.p1Idx)];
                auto& p2 = points_[static_cast<std::size_t>(c.p2Idx)];
                float ex = p2.x - p1.x;
                float ey = p2.y - p1.y;
                float edgeLenSq = ex * ex + ey * ey;
                if (edgeLenSq < 1e-8f) continue;

                float t = ((p.x - p1.x) * ex + (p.y - p1.y) * ey) / edgeLenSq;
                t = std::clamp(t, 0.0f, 1.0f);
                float cx = p1.x + t * ex;
                float cy = p1.y + t * ey;
                float dx = p.x - cx;
                float dy = p.y - cy;
                float distSq = dx * dx + dy * dy;
                if (distSq < srSq && distSq > 1e-8f) {
                    float dist = std::sqrt(distSq);
                    float push = (sr - dist) * 0.5f;
                    float invDist = 1.0f / dist;
                    p.x += dx * invDist * push;
                    p.y += dy * invDist * push;
                    // Also push the edge slightly
                    if (!p1.isPinned) { p1.x -= dx * invDist * push * 0.3f; p1.y -= dy * invDist * push * 0.3f; }
                    if (!p2.isPinned) { p2.x -= dx * invDist * push * 0.3f; p2.y -= dy * invDist * push * 0.3f; }
                }
            }
        }
    }

    void resolveColliders(SoftBodyPoint& p) {
        for (const auto& collider : colliders_) {
            if (!collider.enabled) {
                continue;
            }
            switch (collider.type) {
            case SoftBodyCollider::Type::Plane:
                resolvePlane(p, collider);
                break;
            case SoftBodyCollider::Type::Box:
                resolveBox(p, collider);
                break;
            case SoftBodyCollider::Type::Circle:
                resolveCircle(p, collider);
                break;
            case SoftBodyCollider::Type::Polygon:
                resolvePolygon(p, collider);
                break;
            }
        }
    }

    void resolvePlane(SoftBodyPoint& p, const SoftBodyCollider& collider) {
        const float planeY = collider.y;
        if (p.y >= planeY) {
            return;
        }
        p.y = planeY;
        p.prevY = p.y + (p.prevY - p.y) * collider.restitution;
        p.prevX = p.x + (p.prevX - p.x) * (1.0f - collider.friction * collisionDamping_);
    }

    void resolveBox(SoftBodyPoint& p, const SoftBodyCollider& collider) {
        const float halfW = std::max(0.0f, collider.width * 0.5f);
        const float halfH = std::max(0.0f, collider.height * 0.5f);
        const float minX = collider.x - halfW;
        const float maxX = collider.x + halfW;
        const float minY = collider.y - halfH;
        const float maxY = collider.y + halfH;
        if (p.x < minX || p.x > maxX || p.y < minY || p.y > maxY) {
            return;
        }
        const float distLeft = p.x - minX;
        const float distRight = maxX - p.x;
        const float distTop = p.y - minY;
        const float distBottom = maxY - p.y;
        const float minDist = std::min({distLeft, distRight, distTop, distBottom});
        if (minDist == distLeft) p.x = minX;
        else if (minDist == distRight) p.x = maxX;
        else if (minDist == distTop) p.y = minY;
        else p.y = maxY;
        p.prevX = p.x + (p.prevX - p.x) * (1.0f - collider.friction * collisionDamping_);
        p.prevY = p.y + (p.prevY - p.y) * collider.restitution;
    }

    void resolveCircle(SoftBodyPoint& p, const SoftBodyCollider& collider) {
        const float radius = std::max(0.0f, collider.radius);
        const float dx = p.x - collider.x;
        const float dy = p.y - collider.y;
        const float distSq = dx * dx + dy * dy;
        if (distSq >= radius * radius || distSq <= 1e-8f) {
            return;
        }
        const float dist = std::sqrt(distSq);
        const float nx = dx / dist;
        const float ny = dy / dist;
        p.x = collider.x + nx * radius;
        p.y = collider.y + ny * radius;
        p.prevX = p.x + (p.prevX - p.x) * (1.0f - collider.friction * collisionDamping_);
        p.prevY = p.y + (p.prevY - p.y) * collider.restitution;
    }

    void resolvePolygon(SoftBodyPoint& p, const SoftBodyCollider& collider) {
        const int vertexCount = static_cast<int>(collider.polygonPoints.size()) / 2;
        if (vertexCount < 3) return;
        const auto vx = [&collider](int i) {
            return collider.polygonPoints[static_cast<std::size_t>(i * 2)];
        };
        const auto vy = [&collider](int i) {
            return collider.polygonPoints[static_cast<std::size_t>(i * 2 + 1)];
        };

        // Even-odd containment test; outside points never interact.
        bool inside = false;
        for (int i = 0, j = vertexCount - 1; i < vertexCount; j = i++) {
            if ((vy(i) > p.y) != (vy(j) > p.y)) {
                const float t = (p.y - vy(i)) / (vy(j) - vy(i));
                if (p.x < vx(i) + t * (vx(j) - vx(i))) inside = !inside;
            }
        }
        if (!inside) return;

        // Project onto the nearest boundary edge.
        float bestDistSq = std::numeric_limits<float>::max();
        float bestX = p.x;
        float bestY = p.y;
        for (int i = 0, j = vertexCount - 1; i < vertexCount; j = i++) {
            const float ax = vx(i);
            const float ay = vy(i);
            const float ex = vx(j) - ax;
            const float ey = vy(j) - ay;
            const float lenSq = ex * ex + ey * ey;
            float t = 0.0f;
            if (lenSq > 1e-12f) {
                t = std::clamp(((p.x - ax) * ex + (p.y - ay) * ey) / lenSq, 0.0f, 1.0f);
            }
            const float cx = ax + t * ex;
            const float cy = ay + t * ey;
            const float dx = p.x - cx;
            const float dy = p.y - cy;
            const float distSq = dx * dx + dy * dy;
            if (distSq < bestDistSq) {
                bestDistSq = distSq;
                bestX = cx;
                bestY = cy;
            }
        }
        if (bestDistSq >= std::numeric_limits<float>::max()) return;

        p.x = bestX;
        p.y = bestY;
        p.prevX = p.x + (p.prevX - p.x) * (1.0f - collider.friction * collisionDamping_);
        p.prevY = p.y + (p.prevY - p.y) * collider.restitution;
    }

    std::vector<SoftBodyPoint> points_;
    std::vector<SoftBodyConstraint> constraints_;
    std::vector<SoftBodyCollider> colliders_;
    std::vector<SoftBodyVolumeTriangle> volumeTriangles_;
    float gravityX_ = 0.0f;
    float gravityY_ = 9.8f;
    float linearDamping_ = 0.0f;
    float collisionDamping_ = 0.15f;
    int constraintIterations_ = 5;
    int collisionIterations_ = 2;
    bool tearingEnabled_ = false;
    float maxStrain_ = 2.0f;
    bool selfCollisionEnabled_ = false;
    float selfCollisionRadius_ = 5.0f;
    bool remeshingEnabled_ = false;
    float subdivideThreshold_ = 1.8f;
    float collapseThreshold_ = 0.3f;
    float minSegmentLength_ = 5.0f;
    float pressureStiffness_ = 0.0f;
    SoftBodyWind wind_;
    float turbulenceTime_ = 0.0f;
    float fixedTimeStep_ = 1.0f / 120.0f;
    float accumulatedTime_ = 0.0f;
    int maxSubsteps_ = 8;
    int gridColumns_ = 0;
    int gridRows_ = 0;
    int hairPointsPerStrand_ = 0;
    float hairBaseAccelerationX_ = 0.0f;
    float hairBaseAccelerationY_ = 0.0f;
    float appliedGridLodScale_ = 1.0f;
    std::vector<SoftBodyPoint> gridLodBackupPoints_;
    std::vector<SoftBodyConstraint> gridLodBackupConstraints_;
    std::vector<SoftBodyVolumeTriangle> gridLodBackupVolumeTriangles_;
    int gridLodBackupColumns_ = 0;
    int gridLodBackupRows_ = 0;
    bool hasGridLodBackup_ = false;
    // Rest state captured right after a build, used as the rewind target when
    // no cached snapshot exists for the seek destination.
    std::vector<SoftBodyPoint> restPoints_;
    std::vector<SoftBodyConstraint> restConstraints_;
    std::vector<SoftBodyVolumeTriangle> restVolumeTriangles_;
    int restGridColumns_ = 0;
    int restGridRows_ = 0;
    bool hasRestState_ = false;
    std::unordered_map<std::uint64_t, std::vector<int>> selfCollisionGrid_;
    std::vector<int> selfCollisionCandidates_;
};

} // namespace ArtifactCore
