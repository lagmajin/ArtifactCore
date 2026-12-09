module;
#include <cstddef>
#include <cstdint>
#include <QVector3D>

export module Physics.RigidBody3D;

import Container.NamedVector;
import Container.Debug;
import Utils.Id;

export namespace ArtifactCore {
enum class Physics3DBodyMotionType : std::uint8_t {
    Dynamic = 0,
    Static = 1,
    Kinematic = 2,
};

enum class Physics3DContactPhase : std::uint8_t {
    Start = 0,
    Persist = 1,
    End = 2,
};

struct Physics3DBodyState {
    LayerID layerId;
    Physics3DBodyMotionType motionType = Physics3DBodyMotionType::Dynamic;
    QVector3D positionMeters;
    QVector3D rotationDegrees;
    QVector3D linearVelocityMetersPerSecond;
    QVector3D angularVelocityRadiansPerSecond;
};

struct Physics3DSnapshot {
    NamedVector<Physics3DBodyState> bodies{
        ContainerName{"Physics3D.SnapshotBodies"}};
};

struct Physics3DContactEvent {
    LayerID bodyA;
    LayerID bodyB;
    QVector3D pointMeters;
    QVector3D normalAToB;
    float penetrationDepthMeters = 0.0f;
    float relativeSpeedMetersPerSecond = 0.0f;
    Physics3DContactPhase phase = Physics3DContactPhase::Start;
    bool sensor = false;
    bool worldSurface = false;
};

struct Physics3DContactSnapshot {
    NamedVector<Physics3DContactEvent> events{
        ContainerName{"Physics3D.ContactEvents"}};
    bool overflowed = false;
};

// CPU rigid-body service used by composition-owned 3D model layers. Jolt types
// remain private to the implementation unit; callers exchange Artifact values.
class Physics3DWorld {
private:
    class Impl;
    Impl* impl_ = nullptr;

public:
    static constexpr std::size_t kMaximumBodies = 256;
    static constexpr std::size_t kMaximumContactPairs = 8192;
    static constexpr std::size_t kMaximumContactEvents =
        kMaximumContactPairs * 3;
    Physics3DWorld();
    ~Physics3DWorld();
    Physics3DWorld(const Physics3DWorld&) = delete;
    Physics3DWorld& operator=(const Physics3DWorld&) = delete;

    bool addDynamicBox(const LayerID& layerId,
                       const QVector3D& positionMeters,
                       const QVector3D& halfExtentsMeters,
                       const QVector3D& rotationDegrees,
                       float density = 1.0f, float friction = 0.7f,
                       float restitution = 0.0f, bool linearCast = false,
                       float linearDamping = 0.0f,
                       float angularDamping = 0.02f,
                       float gravityFactor = 1.0f,
                       std::uint8_t collisionLayer = 0,
                       std::uint16_t collisionMask = 0xFFFF,
                       bool sensor = false);
    bool addDynamicSphere(const LayerID& layerId,
                          const QVector3D& positionMeters, float radiusMeters,
                          const QVector3D& rotationDegrees,
                          float density = 1.0f, float friction = 0.7f,
                          float restitution = 0.0f, bool linearCast = false,
                          float linearDamping = 0.0f,
                          float angularDamping = 0.02f,
                          float gravityFactor = 1.0f,
                          std::uint8_t collisionLayer = 0,
                          std::uint16_t collisionMask = 0xFFFF,
                          bool sensor = false);
    bool addBox(const LayerID& layerId,
                const QVector3D& positionMeters,
                const QVector3D& halfExtentsMeters,
                const QVector3D& rotationDegrees,
                Physics3DBodyMotionType motionType,
                float density = 1.0f, float friction = 0.7f,
                float restitution = 0.0f, bool linearCast = false,
                float linearDamping = 0.0f,
                float angularDamping = 0.02f,
                float gravityFactor = 1.0f,
                std::uint8_t collisionLayer = 0,
                std::uint16_t collisionMask = 0xFFFF,
                bool sensor = false);
    bool addSphere(const LayerID& layerId,
                   const QVector3D& positionMeters, float radiusMeters,
                   const QVector3D& rotationDegrees,
                   Physics3DBodyMotionType motionType,
                   float density = 1.0f, float friction = 0.7f,
                   float restitution = 0.0f, bool linearCast = false,
                   float linearDamping = 0.0f,
                   float angularDamping = 0.02f,
                   float gravityFactor = 1.0f,
                   std::uint8_t collisionLayer = 0,
                   std::uint16_t collisionMask = 0xFFFF,
                   bool sensor = false);
    bool setBodyTransform(const LayerID& layerId,
                          const QVector3D& positionMeters,
                          const QVector3D& rotationDegrees,
                          float deltaSeconds);
    bool setBodyMaterial(const LayerID& layerId, float friction,
                         float restitution);
    bool setBodyDynamics(const LayerID& layerId, float density,
                         float linearDamping, float angularDamping,
                         float gravityFactor, bool linearCast);
    bool setBodyCollision(const LayerID& layerId, std::uint8_t collisionLayer,
                          std::uint16_t collisionMask, bool sensor);
    bool bodyMotionType(const LayerID& layerId,
                        Physics3DBodyMotionType& output) const;
    bool removeBody(const LayerID& layerId);
    bool hasBody(const LayerID& layerId) const;
    bool bodyState(const LayerID& layerId, Physics3DBodyState& output) const;
    void step(float deltaSeconds, int collisionSteps = 2);
    Physics3DSnapshot snapshot() const;
    void copyContactSnapshot(Physics3DContactSnapshot& output) const;
    bool canRestoreSnapshot(const Physics3DSnapshot& state) const;
    bool restoreSnapshot(const Physics3DSnapshot& state);
    bool hasBodies() const noexcept;
    std::size_t bodyCount() const noexcept;
    void clear();
};
} // namespace ArtifactCore
