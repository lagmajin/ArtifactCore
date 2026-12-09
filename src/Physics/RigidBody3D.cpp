module;
#include <algorithm>
#include <array>
#include <atomic>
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
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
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
// Every live body owns two profile slots. Switching slots on a live edit
// changes its Jolt ObjectLayer and forces broadphase pair re-evaluation.
constexpr std::size_t ProfileCount =
    Physics3DWorld::kMaximumBodies * 2 + 1;
constexpr JPH::ObjectLayer StaticOffset =
    static_cast<JPH::ObjectLayer>(ProfileCount);
constexpr JPH::ObjectLayer FloorProfile =
    static_cast<JPH::ObjectLayer>(ProfileCount - 1);
constexpr JPH::ObjectLayer Floor = StaticOffset + FloorProfile;
constexpr JPH::uint Count =
    static_cast<JPH::uint>(ProfileCount * 2);

struct CollisionProfile {
    std::uint8_t layer = 0;
    std::uint16_t mask = 0xFFFF;
};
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
        return layer >= Physics3DLayers::StaticOffset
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
        return objectLayer < Physics3DLayers::StaticOffset ||
               broadPhaseLayer == Physics3DBroadPhaseLayers::Moving;
    }
};

class Physics3DObjectPairFilter final : public JPH::ObjectLayerPairFilter {
public:
    explicit Physics3DObjectPairFilter(
        const std::array<Physics3DLayers::CollisionProfile,
                         Physics3DLayers::ProfileCount>& profiles)
        : profiles_(profiles) {}

    bool ShouldCollide(JPH::ObjectLayer first,
                       JPH::ObjectLayer second) const override {
        const std::size_t firstProfile = profileIndex(first);
        const std::size_t secondProfile = profileIndex(second);
        if (firstProfile >= profiles_.size() ||
            secondProfile >= profiles_.size()) {
            return false;
        }
        const auto& firstSettings = profiles_[firstProfile];
        const auto& secondSettings = profiles_[secondProfile];
        const std::uint16_t firstCategory = static_cast<std::uint16_t>(
            std::uint16_t{1} << firstSettings.layer);
        const std::uint16_t secondCategory = static_cast<std::uint16_t>(
            std::uint16_t{1} << secondSettings.layer);
        return (firstSettings.mask & secondCategory) != 0 &&
               (secondSettings.mask & firstCategory) != 0;
    }

private:
    static std::size_t profileIndex(JPH::ObjectLayer layer) {
        return layer >= Physics3DLayers::StaticOffset
                   ? layer - Physics3DLayers::StaticOffset
                   : layer;
    }

    const std::array<Physics3DLayers::CollisionProfile,
                     Physics3DLayers::ProfileCount>& profiles_;
};

struct Physics3DRawContact {
    JPH::BodyID bodyA;
    JPH::BodyID bodyB;
    JPH::RVec3 pointMeters;
    JPH::Vec3 normalAToB;
    float penetrationDepthMeters = 0.0f;
    float relativeSpeedMetersPerSecond = 0.0f;
    bool sensor = false;
};

struct Physics3DRawContactRemoval {
    JPH::BodyID bodyA;
    JPH::BodyID bodyB;
};

class Physics3DContactListener final : public JPH::ContactListener {
public:
    static constexpr std::size_t kCapacity =
        Physics3DWorld::kMaximumContactPairs;

    void beginStep() {
        count_.store(0, std::memory_order_relaxed);
        removalCount_.store(0, std::memory_order_relaxed);
        overflowed_.store(false, std::memory_order_relaxed);
    }

    std::size_t count() const {
        return std::min(count_.load(std::memory_order_acquire), kCapacity);
    }

    bool overflowed() const {
        return overflowed_.load(std::memory_order_acquire);
    }

    std::array<Physics3DRawContact, kCapacity>& events() { return events_; }
    std::size_t removalCount() const {
        return std::min(removalCount_.load(std::memory_order_acquire),
                        kCapacity);
    }
    std::array<Physics3DRawContactRemoval, kCapacity>& removals() {
        return removals_;
    }

    void OnContactAdded(const JPH::Body& body1, const JPH::Body& body2,
                        const JPH::ContactManifold& manifold,
                        JPH::ContactSettings&) override {
        record(body1, body2, manifold);
    }

    void OnContactPersisted(const JPH::Body& body1, const JPH::Body& body2,
                            const JPH::ContactManifold& manifold,
                            JPH::ContactSettings&) override {
        record(body1, body2, manifold);
    }

    void OnContactRemoved(
        const JPH::SubShapeIDPair& subShapePair) override {
        const std::size_t index =
            removalCount_.fetch_add(1, std::memory_order_relaxed);
        if (index >= kCapacity) {
            overflowed_.store(true, std::memory_order_relaxed);
            return;
        }
        const auto& body1 = subShapePair.GetBody1ID();
        const auto& body2 = subShapePair.GetBody2ID();
        removals_[index] = body2 < body1
                               ? Physics3DRawContactRemoval{body2, body1}
                               : Physics3DRawContactRemoval{body1, body2};
    }

private:
    void record(const JPH::Body& body1, const JPH::Body& body2,
                const JPH::ContactManifold& manifold) {
        const std::size_t index =
            count_.fetch_add(1, std::memory_order_relaxed);
        if (index >= kCapacity) {
            overflowed_.store(true, std::memory_order_relaxed);
            return;
        }
        const bool swapped = body2.GetID() < body1.GetID();
        const JPH::RVec3 pointOnBody1 =
            manifold.GetWorldSpaceContactPointOn1(0);
        const JPH::RVec3 pointOnBody2 =
            manifold.GetWorldSpaceContactPointOn2(0);
        const JPH::Vec3 relativeVelocity =
            body1.GetPointVelocity(pointOnBody1) -
            body2.GetPointVelocity(pointOnBody2);
        events_[index] = {
            swapped ? body2.GetID() : body1.GetID(),
            swapped ? body1.GetID() : body2.GetID(),
            (pointOnBody1 + pointOnBody2) * 0.5,
            swapped ? -manifold.mWorldSpaceNormal : manifold.mWorldSpaceNormal,
            manifold.mPenetrationDepth,
            relativeVelocity.Length(),
            body1.IsSensor() || body2.IsSensor(),
        };
    }

    std::array<Physics3DRawContact, kCapacity> events_{};
    std::array<Physics3DRawContactRemoval, kCapacity> removals_{};
    std::atomic_size_t count_{0};
    std::atomic_size_t removalCount_{0};
    std::atomic_bool overflowed_{false};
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
        std::uint16_t collisionProfile = 0;
        Physics3DBodyMotionType motionType =
            Physics3DBodyMotionType::Dynamic;
        float density = 1.0f;
        float linearDamping = 0.0f;
        float angularDamping = 0.02f;
        float gravityFactor = 1.0f;
        bool linearCast = false;
        std::uint8_t collisionLayer = 0;
        std::uint16_t collisionMask = 0xFFFF;
        bool sensor = false;
    };

    struct ContactPairState {
        JPH::BodyID bodyA;
        JPH::BodyID bodyB;
        Physics3DContactEvent event;
    };

    Impl()
        : objectPairFilter_(collisionProfiles_),
          tempAllocator_(16u * 1024u * 1024u),
          jobRuntime_(physics3DJoltRuntime()) {
        collisionProfiles_[Physics3DLayers::FloorProfile] = {0, 0xFFFF};
        physics_.Init(static_cast<int>(Physics3DWorld::kMaximumBodies + 1), 0,
                      32768, 8192, broadPhaseLayerMap_,
                      objectVsBroadPhaseFilter_, objectPairFilter_);
        physics_.SetContactListener(&contactListener_);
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

    BodyEntry* bodyEntry(const LayerID& layerId) {
        for (auto& entry : bodies_) {
            if (entry.layerId == layerId) return &entry;
        }
        return nullptr;
    }

    bool resolveContactBody(const JPH::BodyID& bodyId, LayerID& layerId,
                            bool& worldSurface) const {
        if (bodyId == floor_) {
            layerId = LayerID{};
            worldSurface = true;
            return true;
        }
        for (const auto& entry : bodies_) {
            if (entry.bodyId == bodyId) {
                layerId = entry.layerId;
                worldSurface = false;
                return true;
            }
        }
        return false;
    }

    void appendContactEvent(const Physics3DContactEvent& event) {
        if (contactEventCount_ >= contactEvents_.size()) {
            contactOverflowed_ = true;
            return;
        }
        contactEvents_[contactEventCount_++] = event;
    }

    void processContacts() {
        contactEventCount_ = 0;
        contactOverflowed_ = contactListener_.overflowed() ||
                             pendingContactOverflowed_;
        for (std::size_t index = 0; index < pendingContactEventCount_; ++index) {
            appendContactEvent(pendingContactEvents_[index]);
        }
        pendingContactEventCount_ = 0;
        pendingContactOverflowed_ = false;
        const std::size_t previousIndex = activeContactBufferIndex_;
        const std::size_t nextIndex = 1 - previousIndex;
        auto& previous = contactPairBuffers_[previousIndex];
        auto& current = contactPairBuffers_[nextIndex];
        std::size_t currentCount = 0;

        if (contactOverflowed_) {
            for (std::size_t index = 0; index < activeContactCount_; ++index) {
                auto event = previous[index].event;
                event.phase = Physics3DContactPhase::End;
                appendContactEvent(event);
            }
            activeContactCount_ = 0;
            activeContactBufferIndex_ = nextIndex;
            return;
        }

        auto& rawContacts = contactListener_.events();
        const std::size_t rawCount = contactListener_.count();
        auto& removedPairs = contactListener_.removals();
        const std::size_t removedCount = contactListener_.removalCount();
        const auto& bodyInterface = physics_.GetBodyInterface();
        std::sort(rawContacts.begin(), rawContacts.begin() + rawCount,
                  [](const Physics3DRawContact& left,
                     const Physics3DRawContact& right) {
                      if (left.bodyA != right.bodyA) {
                          return left.bodyA < right.bodyA;
                      }
                      if (left.bodyB != right.bodyB) {
                          return left.bodyB < right.bodyB;
                      }
                      if (left.pointMeters.GetX() !=
                          right.pointMeters.GetX()) {
                          return left.pointMeters.GetX() <
                                 right.pointMeters.GetX();
                      }
                      if (left.pointMeters.GetY() !=
                          right.pointMeters.GetY()) {
                          return left.pointMeters.GetY() <
                                 right.pointMeters.GetY();
                      }
                      return left.pointMeters.GetZ() <
                             right.pointMeters.GetZ();
                  });
        std::sort(removedPairs.begin(), removedPairs.begin() + removedCount,
                  [](const Physics3DRawContactRemoval& left,
                     const Physics3DRawContactRemoval& right) {
                      if (left.bodyA != right.bodyA) {
                          return left.bodyA < right.bodyA;
                      }
                      return left.bodyB < right.bodyB;
                  });

        const auto rawPairPresent = [&](const JPH::BodyID& bodyA,
                                        const JPH::BodyID& bodyB) {
            const Physics3DRawContactRemoval key{bodyA, bodyB};
            const auto found = std::lower_bound(
                rawContacts.begin(), rawContacts.begin() + rawCount, key,
                [](const Physics3DRawContact& contact,
                   const Physics3DRawContactRemoval& candidate) {
                    if (contact.bodyA != candidate.bodyA) {
                        return contact.bodyA < candidate.bodyA;
                    }
                    return contact.bodyB < candidate.bodyB;
                });
            return found != rawContacts.begin() + rawCount &&
                   found->bodyA == bodyA && found->bodyB == bodyB;
        };
        const auto removedPairPresent = [&](const JPH::BodyID& bodyA,
                                            const JPH::BodyID& bodyB) {
            const Physics3DRawContactRemoval key{bodyA, bodyB};
            const auto found = std::lower_bound(
                removedPairs.begin(), removedPairs.begin() + removedCount,
                key, [](const Physics3DRawContactRemoval& left,
                        const Physics3DRawContactRemoval& right) {
                    if (left.bodyA != right.bodyA) {
                        return left.bodyA < right.bodyA;
                    }
                    return left.bodyB < right.bodyB;
                });
            return found != removedPairs.begin() + removedCount &&
                   found->bodyA == bodyA && found->bodyB == bodyB;
        };

        for (std::size_t index = 0; index < rawCount;) {
            const auto& raw = rawContacts[index];
            std::size_t next = index + 1;
            while (next < rawCount && rawContacts[next].bodyA == raw.bodyA &&
                   rawContacts[next].bodyB == raw.bodyB) {
                ++next;
            }
            LayerID layerA;
            LayerID layerB;
            bool surfaceA = false;
            bool surfaceB = false;
            if (resolveContactBody(raw.bodyA, layerA, surfaceA) &&
                resolveContactBody(raw.bodyB, layerB, surfaceB) &&
                currentCount < current.size()) {
                Physics3DContactEvent event;
                event.bodyA = layerA;
                event.bodyB = layerB;
                event.pointMeters = QVector3D(
                    static_cast<float>(raw.pointMeters.GetX()),
                    static_cast<float>(raw.pointMeters.GetY()),
                    static_cast<float>(raw.pointMeters.GetZ()));
                event.normalAToB = QVector3D(raw.normalAToB.GetX(),
                                             raw.normalAToB.GetY(),
                                             raw.normalAToB.GetZ());
                event.penetrationDepthMeters = raw.penetrationDepthMeters;
                event.relativeSpeedMetersPerSecond =
                    raw.relativeSpeedMetersPerSecond;
                event.sensor = raw.sensor;
                event.worldSurface = surfaceA || surfaceB;
                current[currentCount++] = {raw.bodyA, raw.bodyB, event};
            }
            index = next;
        }

        // Jolt may skip persisted callbacks while a resting pair sleeps. Keep
        // those pairs active until OnContactRemoved explicitly retires them.
        for (std::size_t index = 0; index < activeContactCount_; ++index) {
            const auto& pair = previous[index];
            const bool removed = removedPairPresent(pair.bodyA, pair.bodyB);
            const bool pairSleeping =
                !bodyInterface.IsActive(pair.bodyA) &&
                !bodyInterface.IsActive(pair.bodyB);
            const bool stillInContact =
                removed && (physics_.WereBodiesInContact(pair.bodyA, pair.bodyB) ||
                            pairSleeping);
            if (rawPairPresent(pair.bodyA, pair.bodyB) ||
                (removed && !stillInContact)) {
                continue;
            }
            if (currentCount >= current.size()) {
                contactOverflowed_ = true;
                for (std::size_t oldIndex = 0;
                     oldIndex < activeContactCount_; ++oldIndex) {
                    auto event = previous[oldIndex].event;
                    event.phase = Physics3DContactPhase::End;
                    appendContactEvent(event);
                }
                activeContactCount_ = 0;
                activeContactBufferIndex_ = nextIndex;
                return;
            }
            current[currentCount++] = pair;
        }

        std::sort(current.begin(), current.begin() + currentCount,
                  [](const ContactPairState& left,
                     const ContactPairState& right) {
                      if (left.bodyA != right.bodyA) {
                          return left.bodyA < right.bodyA;
                      }
                      return left.bodyB < right.bodyB;
                  });

        std::size_t previousOffset = 0;
        std::size_t currentOffset = 0;
        while (previousOffset < activeContactCount_ ||
               currentOffset < currentCount) {
            if (currentOffset >= currentCount ||
                (previousOffset < activeContactCount_ &&
                 (previous[previousOffset].bodyA < current[currentOffset].bodyA ||
                  (previous[previousOffset].bodyA ==
                       current[currentOffset].bodyA &&
                   previous[previousOffset].bodyB <
                       current[currentOffset].bodyB)))) {
                auto event = previous[previousOffset++].event;
                event.phase = Physics3DContactPhase::End;
                appendContactEvent(event);
                continue;
            }
            if (previousOffset >= activeContactCount_ ||
                current[currentOffset].bodyA < previous[previousOffset].bodyA ||
                (current[currentOffset].bodyA ==
                     previous[previousOffset].bodyA &&
                 current[currentOffset].bodyB <
                     previous[previousOffset].bodyB)) {
                if (rawPairPresent(current[currentOffset].bodyA,
                                   current[currentOffset].bodyB)) {
                    auto event = current[currentOffset].event;
                    event.phase = Physics3DContactPhase::Start;
                    appendContactEvent(event);
                }
                ++currentOffset;
                continue;
            }
            if (rawPairPresent(current[currentOffset].bodyA,
                               current[currentOffset].bodyB)) {
                auto event = current[currentOffset].event;
                event.phase = Physics3DContactPhase::Persist;
                appendContactEvent(event);
            }
            ++previousOffset;
            ++currentOffset;
        }
        activeContactBufferIndex_ = nextIndex;
        activeContactCount_ = currentCount;
    }

    void endContactsForBody(const JPH::BodyID& bodyId) {
        auto& active = contactPairBuffers_[activeContactBufferIndex_];
        if (pendingContactEventCount_ == 0) contactEventCount_ = 0;
        std::size_t writeIndex = 0;
        for (std::size_t readIndex = 0; readIndex < activeContactCount_;
             ++readIndex) {
            const auto& pair = active[readIndex];
            if (pair.bodyA == bodyId || pair.bodyB == bodyId) {
                auto event = pair.event;
                event.phase = Physics3DContactPhase::End;
                if (pendingContactEventCount_ < pendingContactEvents_.size()) {
                    pendingContactEvents_[pendingContactEventCount_++] = event;
                } else {
                    pendingContactOverflowed_ = true;
                }
                continue;
            }
            if (writeIndex != readIndex) active[writeIndex] = pair;
            ++writeIndex;
        }
        activeContactCount_ = writeIndex;
    }

    bool createBody(const LayerID& layerId,
                    const JPH::ShapeRefC& shape,
                    const QVector3D& positionMeters,
                    const QVector3D& rotationDegrees,
                    Physics3DBodyMotionType motionType,
                    float density, float friction, float restitution,
                    bool linearCast, float linearDamping,
                    float angularDamping, float gravityFactor,
                    std::uint8_t collisionLayer,
                    std::uint16_t collisionMask, bool sensor) {
        const bool validMotionType =
            motionType == Physics3DBodyMotionType::Dynamic ||
            motionType == Physics3DBodyMotionType::Static ||
            motionType == Physics3DBodyMotionType::Kinematic;
        if (layerId.isNil() || !shape || bodies_.size() >=
                Physics3DWorld::kMaximumBodies || !bodyId(layerId).IsInvalid() ||
            !validMotionType ||
            !std::isfinite(positionMeters.x()) ||
            !std::isfinite(positionMeters.y()) ||
            !std::isfinite(positionMeters.z()) ||
            !std::isfinite(rotationDegrees.x()) ||
            !std::isfinite(rotationDegrees.y()) ||
            !std::isfinite(rotationDegrees.z()) ||
            !std::isfinite(density) ||
            (motionType == Physics3DBodyMotionType::Dynamic && density <= 0.0f) ||
            !std::isfinite(friction) || !std::isfinite(restitution) ||
            !std::isfinite(linearDamping) || linearDamping < 0.0f ||
            !std::isfinite(angularDamping) || angularDamping < 0.0f ||
            !std::isfinite(gravityFactor) || gravityFactor < 0.0f ||
            collisionLayer >= 16) {
            return false;
        }
        std::uint16_t profileSlot = 0;
        for (; profileSlot < Physics3DWorld::kMaximumBodies; ++profileSlot) {
            bool used = false;
            for (const auto& entry : bodies_) {
                if (entry.collisionProfile / 2 == profileSlot) {
                    used = true;
                    break;
                }
            }
            if (!used) break;
        }
        if (profileSlot >= Physics3DWorld::kMaximumBodies) return false;
        profileSlot = static_cast<std::uint16_t>(profileSlot * 2);
        collisionProfiles_[profileSlot] = {collisionLayer, collisionMask};
        const JPH::EMotionType joltMotionType =
            motionType == Physics3DBodyMotionType::Static
                ? JPH::EMotionType::Static
                : motionType == Physics3DBodyMotionType::Kinematic
                      ? JPH::EMotionType::Kinematic
                      : JPH::EMotionType::Dynamic;
        const JPH::ObjectLayer objectLayer = static_cast<JPH::ObjectLayer>(
            profileSlot +
            (motionType == Physics3DBodyMotionType::Static
                 ? Physics3DLayers::StaticOffset
                 : 0));
        JPH::BodyCreationSettings settings(
            shape.GetPtr(),
            JPH::RVec3(positionMeters.x(), positionMeters.y(),
                       positionMeters.z()),
            toJoltRotation(rotationDegrees), joltMotionType, objectLayer);
        if (motionType == Physics3DBodyMotionType::Dynamic) {
            const float volume = shape->GetVolume();
            if (!std::isfinite(volume) || volume <= 0.0f) return false;
            settings.mOverrideMassProperties =
                JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = std::clamp(
                volume * density, 0.001f, 100000.0f);
        }
        settings.mFriction = std::clamp(friction, 0.0f, 1.0f);
        settings.mRestitution = std::clamp(restitution, 0.0f, 1.0f);
        settings.mLinearDamping = linearDamping;
        settings.mAngularDamping = angularDamping;
        settings.mGravityFactor = gravityFactor;
        settings.mIsSensor = sensor;
        if (linearCast) settings.mMotionQuality = JPH::EMotionQuality::LinearCast;

        auto& interface = physics_.GetBodyInterface();
        JPH::Body* body = interface.CreateBody(settings);
        if (body == nullptr) return false;
        const JPH::BodyID id = body->GetID();
        const JPH::EActivation activation =
            motionType == Physics3DBodyMotionType::Dynamic
                ? JPH::EActivation::Activate
                : JPH::EActivation::DontActivate;
        interface.AddBody(id, activation);
        bodies_.push_back({layerId, id, profileSlot, motionType, density,
                           linearDamping, angularDamping, gravityFactor,
                           linearCast, collisionLayer, collisionMask, sensor});
        return true;
    }

    Physics3DBodyMotionType bodyMotionType(const LayerID& layerId) const {
        for (const auto& entry : bodies_) {
            if (entry.layerId == layerId) return entry.motionType;
        }
        return Physics3DBodyMotionType::Dynamic;
    }

    void createFloor() {
        JPH::ShapeRefC shape(
            new JPH::BoxShape(JPH::Vec3(100.0f, 0.5f, 100.0f)));
        JPH::BodyCreationSettings settings(
            shape.GetPtr(), JPH::RVec3(0.0f, -1.5f, 0.0f),
            JPH::Quat::sIdentity(), JPH::EMotionType::Static,
            Physics3DLayers::Floor);
        auto& interface = physics_.GetBodyInterface();
        JPH::Body* body = interface.CreateBody(settings);
        if (body == nullptr) return;
        floor_ = body->GetID();
        interface.AddBody(floor_, JPH::EActivation::DontActivate);
        physics_.OptimizeBroadPhase();
    }

    Physics3DBroadPhaseLayerMap broadPhaseLayerMap_;
    Physics3DObjectVsBroadPhaseFilter objectVsBroadPhaseFilter_;
    std::array<Physics3DLayers::CollisionProfile,
               Physics3DLayers::ProfileCount> collisionProfiles_{};
    Physics3DObjectPairFilter objectPairFilter_;
    JPH::PhysicsSystem physics_;
    JPH::TempAllocatorImpl tempAllocator_;
    Physics3DJoltSharedRuntime& jobRuntime_;
    Physics3DContactListener contactListener_;
    JPH::BodyID floor_;
    NamedVector<BodyEntry> bodies_{ContainerName{"Physics3D.Bodies"}};
    std::array<ContactPairState, Physics3DWorld::kMaximumContactPairs>
        contactPairBuffers_[2]{};
    std::array<Physics3DContactEvent,
               Physics3DWorld::kMaximumContactEvents> contactEvents_{};
    std::array<Physics3DContactEvent,
               Physics3DWorld::kMaximumContactPairs> pendingContactEvents_{};
    std::size_t activeContactBufferIndex_ = 0;
    std::size_t activeContactCount_ = 0;
    std::size_t contactEventCount_ = 0;
    std::size_t pendingContactEventCount_ = 0;
    bool contactOverflowed_ = false;
    bool pendingContactOverflowed_ = false;

    void clear() {
        auto& interface = physics_.GetBodyInterface();
        while (!bodies_.empty()) {
            const BodyEntry* entry = bodies_.back();
            if (entry == nullptr) break;
            interface.RemoveBody(entry->bodyId);
            interface.DestroyBody(entry->bodyId);
            bodies_.popBack();
        }
        activeContactCount_ = 0;
        contactEventCount_ = 0;
        pendingContactEventCount_ = 0;
        contactOverflowed_ = false;
        pendingContactOverflowed_ = false;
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
    float density, float friction, float restitution, bool linearCast,
    float linearDamping, float angularDamping, float gravityFactor,
    std::uint8_t collisionLayer, std::uint16_t collisionMask, bool sensor) {
    return addBox(layerId, positionMeters, halfExtentsMeters, rotationDegrees,
                  Physics3DBodyMotionType::Dynamic, density, friction,
                  restitution, linearCast, linearDamping, angularDamping,
                  gravityFactor, collisionLayer, collisionMask, sensor);
}

bool Physics3DWorld::addBox(
    const LayerID& layerId, const QVector3D& positionMeters,
    const QVector3D& halfExtentsMeters, const QVector3D& rotationDegrees,
    Physics3DBodyMotionType motionType, float density, float friction,
    float restitution, bool linearCast, float linearDamping,
    float angularDamping, float gravityFactor, std::uint8_t collisionLayer,
    std::uint16_t collisionMask, bool sensor) {
    if (!std::isfinite(density) || density <= 0.0f ||
        !std::isfinite(linearDamping) || linearDamping < 0.0f ||
        !std::isfinite(angularDamping) || angularDamping < 0.0f ||
        !std::isfinite(gravityFactor) || gravityFactor < 0.0f ||
        !std::isfinite(halfExtentsMeters.x()) ||
        !std::isfinite(halfExtentsMeters.y()) ||
        !std::isfinite(halfExtentsMeters.z())) return false;
    const QVector3D halfExtents(
        std::clamp(std::abs(halfExtentsMeters.x()), 0.01f, 1000.0f),
        std::clamp(std::abs(halfExtentsMeters.y()), 0.01f, 1000.0f),
        std::clamp(std::abs(halfExtentsMeters.z()), 0.01f, 1000.0f));
    auto* rawShape = new JPH::BoxShape(
        JPH::Vec3(halfExtents.x(), halfExtents.y(), halfExtents.z()));
    rawShape->SetDensity(density);
    JPH::ShapeRefC shape(rawShape);
    return impl_->createBody(layerId, shape, positionMeters, rotationDegrees,
                             motionType, density, friction, restitution,
                             linearCast, linearDamping, angularDamping,
                             gravityFactor, collisionLayer, collisionMask,
                             sensor);
}

bool Physics3DWorld::addDynamicSphere(
    const LayerID& layerId, const QVector3D& positionMeters,
    float radiusMeters, const QVector3D& rotationDegrees, float density,
    float friction, float restitution, bool linearCast,
    float linearDamping, float angularDamping, float gravityFactor,
    std::uint8_t collisionLayer, std::uint16_t collisionMask, bool sensor) {
    return addSphere(layerId, positionMeters, radiusMeters, rotationDegrees,
                     Physics3DBodyMotionType::Dynamic, density, friction,
                     restitution, linearCast, linearDamping, angularDamping,
                     gravityFactor, collisionLayer, collisionMask, sensor);
}

bool Physics3DWorld::addSphere(
    const LayerID& layerId, const QVector3D& positionMeters,
    float radiusMeters, const QVector3D& rotationDegrees,
    Physics3DBodyMotionType motionType, float density, float friction,
    float restitution, bool linearCast, float linearDamping,
    float angularDamping, float gravityFactor, std::uint8_t collisionLayer,
    std::uint16_t collisionMask, bool sensor) {
    if (!std::isfinite(density) || density <= 0.0f ||
        !std::isfinite(linearDamping) || linearDamping < 0.0f ||
        !std::isfinite(angularDamping) || angularDamping < 0.0f ||
        !std::isfinite(gravityFactor) || gravityFactor < 0.0f ||
        !std::isfinite(radiusMeters) || radiusMeters <= 0.0f) {
        return false;
    }
    auto* rawShape = new JPH::SphereShape(
        std::clamp(radiusMeters, 0.01f, 1000.0f));
    rawShape->SetDensity(density);
    JPH::ShapeRefC shape(rawShape);
    return impl_->createBody(layerId, shape, positionMeters, rotationDegrees,
                             motionType, density, friction, restitution,
                             linearCast, linearDamping, angularDamping,
                             gravityFactor, collisionLayer, collisionMask,
                             sensor);
}

bool Physics3DWorld::setBodyTransform(
    const LayerID& layerId, const QVector3D& positionMeters,
    const QVector3D& rotationDegrees, float deltaSeconds) {
    const JPH::BodyID id = impl_->bodyId(layerId);
    if (id.IsInvalid() ||
        !std::isfinite(positionMeters.x()) ||
        !std::isfinite(positionMeters.y()) ||
        !std::isfinite(positionMeters.z()) ||
        !std::isfinite(rotationDegrees.x()) ||
        !std::isfinite(rotationDegrees.y()) ||
        !std::isfinite(rotationDegrees.z())) {
        return false;
    }
    auto& interface = impl_->physics_.GetBodyInterface();
    const JPH::RVec3 position(positionMeters.x(), positionMeters.y(),
                              positionMeters.z());
    const JPH::Quat rotation = toJoltRotation(rotationDegrees);
    switch (impl_->bodyMotionType(layerId)) {
    case Physics3DBodyMotionType::Static:
        interface.SetPositionAndRotation(id, position, rotation,
                                         JPH::EActivation::DontActivate);
        return true;
    case Physics3DBodyMotionType::Kinematic:
        if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0f) return false;
        if (deltaSeconds == 0.0f) {
            interface.SetPositionAndRotation(
                id, position, rotation, JPH::EActivation::DontActivate);
            return true;
        }
        interface.MoveKinematic(id, position, rotation, deltaSeconds);
        return true;
    case Physics3DBodyMotionType::Dynamic:
        return false;
    }
    return false;
}

bool Physics3DWorld::setBodyMaterial(
    const LayerID& layerId, float friction, float restitution) {
    const JPH::BodyID id = impl_->bodyId(layerId);
    if (id.IsInvalid() || !std::isfinite(friction) ||
        !std::isfinite(restitution)) {
        return false;
    }
    auto& interface = impl_->physics_.GetBodyInterface();
    interface.SetFriction(id, std::clamp(friction, 0.0f, 1.0f));
    interface.SetRestitution(id, std::clamp(restitution, 0.0f, 1.0f));
    return true;
}

bool Physics3DWorld::setBodyDynamics(
    const LayerID& layerId, float density, float linearDamping,
    float angularDamping, float gravityFactor, bool linearCast) {
    auto* entry = impl_->bodyEntry(layerId);
    if (entry == nullptr || !std::isfinite(density) || density < 1.0f ||
        density > 10000.0f || !std::isfinite(linearDamping) ||
        linearDamping < 0.0f || linearDamping > 1.0f ||
        !std::isfinite(angularDamping) || angularDamping < 0.0f ||
        angularDamping > 1.0f || !std::isfinite(gravityFactor) ||
        gravityFactor < 0.0f || gravityFactor > 2.0f) {
        return false;
    }

    const JPH::BodyID id = entry->bodyId;
    auto& interface = impl_->physics_.GetBodyInterface();
    JPH::ShapeRefC replacementShape;
    const bool densityChanged = density != entry->density;
    const bool dynamicBody =
        entry->motionType == Physics3DBodyMotionType::Dynamic;
    if (densityChanged && dynamicBody) {
        const JPH::ShapeRefC currentShape = interface.GetShape(id);
        if (!currentShape) return false;
        if (currentShape->GetSubType() == JPH::EShapeSubType::Sphere) {
            const auto* sphere =
                static_cast<const JPH::SphereShape*>(currentShape.GetPtr());
            auto* replacement = new JPH::SphereShape(
                sphere->GetRadius(), sphere->GetMaterial());
            replacement->SetDensity(density);
            replacementShape = JPH::ShapeRefC(replacement);
        } else if (currentShape->GetSubType() == JPH::EShapeSubType::Box) {
            const auto* box =
                static_cast<const JPH::BoxShape*>(currentShape.GetPtr());
            auto* replacement = new JPH::BoxShape(
                box->GetHalfExtent(), box->GetConvexRadius(),
                box->GetMaterial());
            replacement->SetDensity(density);
            replacementShape = JPH::ShapeRefC(replacement);
        } else {
            return false;
        }
    }

    if (entry->motionType != Physics3DBodyMotionType::Static) {
        JPH::BodyLockWrite lock(impl_->physics_.GetBodyLockInterface(), id);
        if (!lock.Succeeded()) return false;
        JPH::MotionProperties* motion = lock.GetBody().GetMotionProperties();
        motion->SetLinearDamping(linearDamping);
        motion->SetAngularDamping(angularDamping);
        motion->SetGravityFactor(gravityFactor);
    }
    if (replacementShape) {
        interface.SetShape(id, replacementShape.GetPtr(), true,
                           JPH::EActivation::Activate);
    }
    if (dynamicBody) {
        interface.SetMotionQuality(
            id, linearCast ? JPH::EMotionQuality::LinearCast
                           : JPH::EMotionQuality::Discrete);
    }

    entry->density = density;
    entry->linearDamping = linearDamping;
    entry->angularDamping = angularDamping;
    entry->gravityFactor = gravityFactor;
    entry->linearCast = linearCast;
    return true;
}

bool Physics3DWorld::setBodyCollision(
    const LayerID& layerId, std::uint8_t collisionLayer,
    std::uint16_t collisionMask, bool sensor) {
    auto* entry = impl_->bodyEntry(layerId);
    if (entry == nullptr || collisionLayer >= 16) return false;
    if (entry->collisionLayer == collisionLayer &&
        entry->collisionMask == collisionMask && entry->sensor == sensor) {
        return true;
    }

    impl_->endContactsForBody(entry->bodyId);
    const std::uint16_t profileSlot = static_cast<std::uint16_t>(
        entry->collisionProfile ^ 1u);
    const JPH::ObjectLayer objectLayer = static_cast<JPH::ObjectLayer>(
        profileSlot +
        (entry->motionType == Physics3DBodyMotionType::Static
             ? Physics3DLayers::StaticOffset
             : 0));
    impl_->collisionProfiles_[profileSlot] = {collisionLayer, collisionMask};
    auto& interface = impl_->physics_.GetBodyInterface();
    interface.SetObjectLayer(entry->bodyId, objectLayer);
    interface.SetIsSensor(entry->bodyId, sensor);
    interface.InvalidateContactCache(entry->bodyId);
    entry->collisionProfile = profileSlot;
    entry->collisionLayer = collisionLayer;
    entry->collisionMask = collisionMask;
    entry->sensor = sensor;
    // A static body's filter can change while overlapping dynamic bodies are
    // asleep. Wake the bounded local world so Jolt rebuilds those pairs and
    // publishes the corresponding End/Start transitions promptly.
    for (const auto& candidate : impl_->bodies_) {
        if (candidate.motionType != Physics3DBodyMotionType::Static) {
            interface.ActivateBody(candidate.bodyId);
        }
    }
    return true;
}

bool Physics3DWorld::bodyMotionType(
    const LayerID& layerId, Physics3DBodyMotionType& output) const {
    if (!hasBody(layerId)) return false;
    output = impl_->bodyMotionType(layerId);
    return true;
}

bool Physics3DWorld::removeBody(const LayerID& layerId) {
    for (std::size_t index = 0; index < impl_->bodies_.size(); ++index) {
        if (impl_->bodies_[index].layerId != layerId) continue;
        const auto bodyId = impl_->bodies_[index].bodyId;
        impl_->endContactsForBody(bodyId);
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
    output.motionType = impl_->bodyMotionType(layerId);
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
    impl_->contactListener_.beginStep();
    impl_->physics_.Update(deltaSeconds, std::clamp(collisionSteps, 1, 8),
                           &impl_->tempAllocator_, &impl_->jobRuntime_.jobSystem);
    impl_->processContacts();
}

Physics3DSnapshot Physics3DWorld::snapshot() const {
    Physics3DSnapshot result;
    std::size_t dynamicCount = 0;
    for (const auto& entry : impl_->bodies_) {
        if (entry.motionType == Physics3DBodyMotionType::Dynamic) {
            ++dynamicCount;
        }
    }
    result.bodies.reserve(dynamicCount);
    for (const auto& entry : impl_->bodies_) {
        if (entry.motionType != Physics3DBodyMotionType::Dynamic) continue;
        Physics3DBodyState state;
        if (bodyState(entry.layerId, state)) result.bodies.push_back(state);
    }
    return result;
}

void Physics3DWorld::copyContactSnapshot(
    Physics3DContactSnapshot& output) const {
    output.events.clear();
    const std::size_t eventCount = impl_->contactEventCount_ +
                                   impl_->pendingContactEventCount_;
    if (output.events.capacity() < eventCount) {
        output.events.reserve(eventCount);
    }
    output.overflowed = impl_->contactOverflowed_ ||
                        impl_->pendingContactOverflowed_;
    for (std::size_t index = 0; index < impl_->contactEventCount_; ++index) {
        output.events.add(impl_->contactEvents_[index]);
    }
    for (std::size_t index = 0; index < impl_->pendingContactEventCount_; ++index) {
        output.events.add(impl_->pendingContactEvents_[index]);
    }
}

bool Physics3DWorld::canRestoreSnapshot(
    const Physics3DSnapshot& state) const {
    std::size_t dynamicCount = 0;
    for (const auto& entry : impl_->bodies_) {
        if (entry.motionType == Physics3DBodyMotionType::Dynamic) {
            ++dynamicCount;
        }
    }
    if (state.bodies.size() != dynamicCount) return false;
    for (std::size_t index = 0; index < state.bodies.size(); ++index) {
        const auto& body = state.bodies[index];
        if (!hasBody(body.layerId) ||
            body.motionType != Physics3DBodyMotionType::Dynamic ||
            impl_->bodyMotionType(body.layerId) !=
                Physics3DBodyMotionType::Dynamic ||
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
