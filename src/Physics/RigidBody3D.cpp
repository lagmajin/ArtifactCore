module;
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <QQuaternion>
#include <QVector3D>
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

module Physics.RigidBody3D;

import Container.NamedVector;
import Container.Debug;
import Utils.Id;

namespace ArtifactCore {
namespace {

namespace Physics3DLayers {
constexpr JPH::ObjectLayer Static = 0;
constexpr JPH::ObjectLayer Moving = 1;
constexpr JPH::uint Count = 2;
}

namespace Physics3DBroadPhaseLayers {
const JPH::BroadPhaseLayer Static{0};
const JPH::BroadPhaseLayer Moving{1};
constexpr JPH::uint Count = 2;
}

class Physics3DBroadPhaseLayerMap final
    : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override {
        return Physics3DBroadPhaseLayers::Count;
    }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(
        JPH::ObjectLayer layer) const override {
        return layer == Physics3DLayers::Static
                   ? Physics3DBroadPhaseLayers::Static
                   : Physics3DBroadPhaseLayers::Moving;
    }
    const char* GetBroadPhaseLayerName(
        JPH::BroadPhaseLayer layer) const override {
        return layer == Physics3DBroadPhaseLayers::Static ? "Static" : "Moving";
    }
};

class Physics3DObjectVsBroadPhaseFilter final
    : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer objectLayer,
                       JPH::BroadPhaseLayer broadPhaseLayer) const override {
        return objectLayer == Physics3DLayers::Moving ||
               broadPhaseLayer == Physics3DBroadPhaseLayers::Moving;
    }
};

class Physics3DObjectPairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer first,
                       JPH::ObjectLayer second) const override {
        return first == Physics3DLayers::Moving ||
               second == Physics3DLayers::Moving;
    }
};

class Physics3DJoltAllocatorRegistration final {
public:
    Physics3DJoltAllocatorRegistration() {
        JPH::RegisterDefaultAllocator();
    }
};

class Physics3DJoltSharedRuntime final {
public:
    Physics3DJoltSharedRuntime()
        : allocatorRegistration(),
          jobSystem(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 2) {
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }

    Physics3DJoltAllocatorRegistration allocatorRegistration;
    JPH::JobSystemThreadPool jobSystem;
};

Physics3DJoltSharedRuntime& physics3DJoltRuntime() {
    // Keep Jolt's process-wide type registry and worker pool alive through CRT
    // teardown. Each world owns its own fixed scratch buffer; the thread pool
    // is shared to keep worker count independent of composition count.
    static Physics3DJoltSharedRuntime* runtime =
        new Physics3DJoltSharedRuntime();
    return *runtime;
}

JPH::Quat toJoltRotation(const QVector3D& degrees) {
    const QQuaternion rotation = QQuaternion::fromEulerAngles(degrees);
    return {rotation.x(), rotation.y(), rotation.z(), rotation.scalar()};
}

QVector3D fromJoltRotation(const JPH::Quat& rotation) {
    return QQuaternion(rotation.GetW(), rotation.GetX(), rotation.GetY(),
                       rotation.GetZ()).toEulerAngles();
}

} // namespace

class Physics3DWorld::Impl final {
public:
    struct BodyEntry {
        LayerID layerId;
        JPH::BodyID bodyId;
    };

    Impl()
        : tempAllocator_(16u * 1024u * 1024u),
          jobRuntime_(physics3DJoltRuntime()) {
        physics_.Init(static_cast<int>(Physics3DWorld::kMaximumBodies + 1), 0,
                      32768, 8192, broadPhaseLayerMap_,
                      objectVsBroadPhaseFilter_, objectPairFilter_);
        physics_.SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));
        auto settings = physics_.GetPhysicsSettings();
        settings.mNumVelocitySteps = 10;
        settings.mNumPositionSteps = 2;
        physics_.SetPhysicsSettings(settings);
        bodies_.reserve(Physics3DWorld::kMaximumBodies);
        createFloor();
    }

    ~Impl() {
        clear();
        if (!floor_.IsInvalid()) {
            auto& interface = physics_.GetBodyInterface();
            interface.RemoveBody(floor_);
            interface.DestroyBody(floor_);
        }
    }

    JPH::BodyID bodyId(const LayerID& layerId) const {
        for (const auto& entry : bodies_) {
            if (entry.layerId == layerId) return entry.bodyId;
        }
        return JPH::BodyID();
    }

    bool createDynamic(const LayerID& layerId,
                       const JPH::ShapeRefC& shape,
                       const QVector3D& positionMeters,
                       const QVector3D& rotationDegrees,
                       float density, float friction, float restitution,
                       bool linearCast) {
        if (layerId.isNil() || !shape || bodies_.size() >=
                Physics3DWorld::kMaximumBodies || !bodyId(layerId).IsInvalid() ||
            !std::isfinite(positionMeters.x()) ||
            !std::isfinite(positionMeters.y()) ||
            !std::isfinite(positionMeters.z()) ||
            !std::isfinite(rotationDegrees.x()) ||
            !std::isfinite(rotationDegrees.y()) ||
            !std::isfinite(rotationDegrees.z()) ||
            !std::isfinite(density) || density <= 0.0f ||
            !std::isfinite(friction) || !std::isfinite(restitution)) {
            return false;
        }
        JPH::BodyCreationSettings settings(
            shape.GetPtr(),
            JPH::RVec3(positionMeters.x(), positionMeters.y(),
                       positionMeters.z()),
            toJoltRotation(rotationDegrees), JPH::EMotionType::Dynamic,
            Physics3DLayers::Moving);
        const float volume = shape->GetVolume();
        if (!std::isfinite(volume) || volume <= 0.0f) return false;
        settings.mOverrideMassProperties =
            JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = std::clamp(
            volume * density, 0.001f, 100000.0f);
        settings.mFriction = std::clamp(friction, 0.0f, 1.0f);
        settings.mRestitution = std::clamp(restitution, 0.0f, 1.0f);
        settings.mLinearDamping = 0.0f;
        settings.mAngularDamping = 0.02f;
        if (linearCast) settings.mMotionQuality = JPH::EMotionQuality::LinearCast;

        auto& interface = physics_.GetBodyInterface();
        JPH::Body* body = interface.CreateBody(settings);
        if (body == nullptr) return false;
        const JPH::BodyID id = body->GetID();
        interface.AddBody(id, JPH::EActivation::Activate);
        bodies_.push_back({layerId, id});
        return true;
    }

    void createFloor() {
        JPH::ShapeRefC shape(
            new JPH::BoxShape(JPH::Vec3(100.0f, 0.5f, 100.0f)));
        JPH::BodyCreationSettings settings(
            shape.GetPtr(), JPH::RVec3(0.0f, -1.5f, 0.0f),
            JPH::Quat::sIdentity(), JPH::EMotionType::Static,
            Physics3DLayers::Static);
        auto& interface = physics_.GetBodyInterface();
        JPH::Body* body = interface.CreateBody(settings);
        if (body == nullptr) return;
        floor_ = body->GetID();
        interface.AddBody(floor_, JPH::EActivation::DontActivate);
        physics_.OptimizeBroadPhase();
    }

    Physics3DBroadPhaseLayerMap broadPhaseLayerMap_;
    Physics3DObjectVsBroadPhaseFilter objectVsBroadPhaseFilter_;
    Physics3DObjectPairFilter objectPairFilter_;
    JPH::PhysicsSystem physics_;
    JPH::TempAllocatorImpl tempAllocator_;
    Physics3DJoltSharedRuntime& jobRuntime_;
    JPH::BodyID floor_;
    NamedVector<BodyEntry> bodies_{ContainerName{"Physics3D.Bodies"}};

    void clear() {
        auto& interface = physics_.GetBodyInterface();
        while (!bodies_.empty()) {
            const BodyEntry* entry = bodies_.back();
            if (entry == nullptr) break;
            interface.RemoveBody(entry->bodyId);
            interface.DestroyBody(entry->bodyId);
            bodies_.popBack();
        }
    }
};

Physics3DWorld::Physics3DWorld() {
    physics3DJoltRuntime();
    impl_ = new Impl();
}

Physics3DWorld::~Physics3DWorld() {
    delete impl_;
    impl_ = nullptr;
}

bool Physics3DWorld::addDynamicBox(
    const LayerID& layerId, const QVector3D& positionMeters,
    const QVector3D& halfExtentsMeters, const QVector3D& rotationDegrees,
    float density, float friction, float restitution, bool linearCast) {
    if (!std::isfinite(halfExtentsMeters.x()) ||
        !std::isfinite(halfExtentsMeters.y()) ||
        !std::isfinite(halfExtentsMeters.z())) return false;
    const QVector3D halfExtents(
        std::clamp(std::abs(halfExtentsMeters.x()), 0.01f, 1000.0f),
        std::clamp(std::abs(halfExtentsMeters.y()), 0.01f, 1000.0f),
        std::clamp(std::abs(halfExtentsMeters.z()), 0.01f, 1000.0f));
    JPH::ShapeRefC shape(new JPH::BoxShape(
        JPH::Vec3(halfExtents.x(), halfExtents.y(), halfExtents.z())));
    return impl_->createDynamic(layerId, shape, positionMeters, rotationDegrees,
                                density, friction, restitution, linearCast);
}

bool Physics3DWorld::addDynamicSphere(
    const LayerID& layerId, const QVector3D& positionMeters,
    float radiusMeters, const QVector3D& rotationDegrees, float density,
    float friction, float restitution, bool linearCast) {
    if (!std::isfinite(radiusMeters) || radiusMeters <= 0.0f) return false;
    JPH::ShapeRefC shape(new JPH::SphereShape(
        std::clamp(radiusMeters, 0.01f, 1000.0f)));
    return impl_->createDynamic(layerId, shape, positionMeters, rotationDegrees,
                                density, friction, restitution, linearCast);
}

bool Physics3DWorld::removeBody(const LayerID& layerId) {
    for (std::size_t index = 0; index < impl_->bodies_.size(); ++index) {
        if (impl_->bodies_[index].layerId != layerId) continue;
        const auto bodyId = impl_->bodies_[index].bodyId;
        auto& interface = impl_->physics_.GetBodyInterface();
        interface.RemoveBody(bodyId);
        interface.DestroyBody(bodyId);
        impl_->bodies_.removeAt(index);
        return true;
    }
    return false;
}

bool Physics3DWorld::hasBody(const LayerID& layerId) const {
    return !impl_->bodyId(layerId).IsInvalid();
}

bool Physics3DWorld::bodyState(const LayerID& layerId,
                               Physics3DBodyState& output) const {
    const JPH::BodyID id = impl_->bodyId(layerId);
    if (id.IsInvalid()) return false;
    const auto& interface = impl_->physics_.GetBodyInterface();
    const JPH::RVec3 position = interface.GetPosition(id);
    const JPH::Quat rotation = interface.GetRotation(id);
    const JPH::Vec3 linearVelocity = interface.GetLinearVelocity(id);
    const JPH::Vec3 angularVelocity = interface.GetAngularVelocity(id);
    output.layerId = layerId;
    output.positionMeters = QVector3D(
        static_cast<float>(position.GetX()), static_cast<float>(position.GetY()),
        static_cast<float>(position.GetZ()));
    output.rotationDegrees = fromJoltRotation(rotation);
    output.linearVelocityMetersPerSecond = QVector3D(
        linearVelocity.GetX(), linearVelocity.GetY(), linearVelocity.GetZ());
    output.angularVelocityRadiansPerSecond = QVector3D(
        angularVelocity.GetX(), angularVelocity.GetY(), angularVelocity.GetZ());
    return true;
}

void Physics3DWorld::step(float deltaSeconds, int collisionSteps) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f ||
        !hasBodies()) return;
    impl_->physics_.Update(deltaSeconds, std::clamp(collisionSteps, 1, 8),
                           &impl_->tempAllocator_, &impl_->jobRuntime_.jobSystem);
}

Physics3DSnapshot Physics3DWorld::snapshot() const {
    Physics3DSnapshot result;
    result.bodies.reserve(impl_->bodies_.size());
    for (const auto& entry : impl_->bodies_) {
        Physics3DBodyState state;
        if (bodyState(entry.layerId, state)) result.bodies.push_back(state);
    }
    return result;
}

bool Physics3DWorld::canRestoreSnapshot(
    const Physics3DSnapshot& state) const {
    if (state.bodies.size() != impl_->bodies_.size()) return false;
    for (std::size_t index = 0; index < state.bodies.size(); ++index) {
        const auto& body = state.bodies[index];
        if (!hasBody(body.layerId) ||
            !std::isfinite(body.positionMeters.x()) ||
            !std::isfinite(body.positionMeters.y()) ||
            !std::isfinite(body.positionMeters.z()) ||
            !std::isfinite(body.rotationDegrees.x()) ||
            !std::isfinite(body.rotationDegrees.y()) ||
            !std::isfinite(body.rotationDegrees.z()) ||
            !std::isfinite(body.linearVelocityMetersPerSecond.x()) ||
            !std::isfinite(body.linearVelocityMetersPerSecond.y()) ||
            !std::isfinite(body.linearVelocityMetersPerSecond.z()) ||
            !std::isfinite(body.angularVelocityRadiansPerSecond.x()) ||
            !std::isfinite(body.angularVelocityRadiansPerSecond.y()) ||
            !std::isfinite(body.angularVelocityRadiansPerSecond.z())) {
            return false;
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (state.bodies[previous].layerId == body.layerId) return false;
        }
    }
    return true;
}

bool Physics3DWorld::restoreSnapshot(const Physics3DSnapshot& state) {
    if (!canRestoreSnapshot(state)) return false;
    auto& interface = impl_->physics_.GetBodyInterface();
    for (const auto& body : state.bodies) {
        const JPH::BodyID id = impl_->bodyId(body.layerId);
        interface.SetPositionAndRotation(
            id, JPH::RVec3(body.positionMeters.x(), body.positionMeters.y(),
                            body.positionMeters.z()),
            toJoltRotation(body.rotationDegrees), JPH::EActivation::Activate);
        interface.SetLinearVelocity(
            id, JPH::Vec3(body.linearVelocityMetersPerSecond.x(),
                          body.linearVelocityMetersPerSecond.y(),
                          body.linearVelocityMetersPerSecond.z()));
        interface.SetAngularVelocity(
            id, JPH::Vec3(body.angularVelocityRadiansPerSecond.x(),
                          body.angularVelocityRadiansPerSecond.y(),
                          body.angularVelocityRadiansPerSecond.z()));
    }
    return true;
}

bool Physics3DWorld::hasBodies() const noexcept {
    return !impl_->bodies_.empty();
}

std::size_t Physics3DWorld::bodyCount() const noexcept {
    return impl_->bodies_.size();
}

void Physics3DWorld::clear() { impl_->clear(); }

} // namespace ArtifactCore
