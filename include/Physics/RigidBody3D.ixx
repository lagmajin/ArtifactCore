module;
#include <cstddef>
#include <cstdint>
#include <QVector3D>

export module Physics.RigidBody3D;

import Container.NamedVector;
import Container.Debug;
import Utils.Id;

export namespace ArtifactCore {
struct Physics3DBodyState {
    LayerID layerId;
    QVector3D positionMeters;
    QVector3D rotationDegrees;
    QVector3D linearVelocityMetersPerSecond;
    QVector3D angularVelocityRadiansPerSecond;
};

struct Physics3DSnapshot {
    NamedVector<Physics3DBodyState> bodies{
        ContainerName{"Physics3D.SnapshotBodies"}};
};

// CPU rigid-body service used by composition-owned 3D model layers. Jolt types
// remain private to the implementation unit; callers exchange Artifact values.
class Physics3DWorld {
private:
    class Impl;
    Impl* impl_ = nullptr;

public:
    static constexpr std::size_t kMaximumBodies = 256;
    Physics3DWorld();
    ~Physics3DWorld();
    Physics3DWorld(const Physics3DWorld&) = delete;
    Physics3DWorld& operator=(const Physics3DWorld&) = delete;

    bool addDynamicBox(const LayerID& layerId,
                       const QVector3D& positionMeters,
                       const QVector3D& halfExtentsMeters,
                       const QVector3D& rotationDegrees,
                       float density = 1.0f, float friction = 0.7f,
                       float restitution = 0.0f, bool linearCast = false);
    bool addDynamicSphere(const LayerID& layerId,
                          const QVector3D& positionMeters, float radiusMeters,
                          const QVector3D& rotationDegrees,
                          float density = 1.0f, float friction = 0.7f,
                          float restitution = 0.0f, bool linearCast = false);
    bool removeBody(const LayerID& layerId);
    bool hasBody(const LayerID& layerId) const;
    bool bodyState(const LayerID& layerId, Physics3DBodyState& output) const;
    void step(float deltaSeconds, int collisionSteps = 2);
    Physics3DSnapshot snapshot() const;
    bool canRestoreSnapshot(const Physics3DSnapshot& state) const;
    bool restoreSnapshot(const Physics3DSnapshot& state);
    bool hasBodies() const noexcept;
    std::size_t bodyCount() const noexcept;
    void clear();
};
} // namespace ArtifactCore
