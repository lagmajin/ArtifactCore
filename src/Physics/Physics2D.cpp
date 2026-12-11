module;
#include <QVector2D>
#include <box2d/box2d.h>
#include <span>
#include <vector>
#include <memory>

#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <unordered_map>
#include <set>
#include <unordered_set>
#include <memory>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <array>
#include <mutex>
#include <thread>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <any>
#include <atomic>
#include <condition_variable>
#include <queue>
#include <deque>
#include <list>
#include <tuple>
#include <numeric>
#include <regex>
#include <random>
module Physics2D;

import Container.NamedVector;
import Container.Debug;

namespace ArtifactCore {

    class Physics2D::Impl {
    public:
        b2Vec2 gravity;
        b2WorldId worldId;
        NamedVector<SharedPtr<RigidBody2D>> bodies{
            makeNamedVector<SharedPtr<RigidBody2D>>(ContainerName{"Physics2DBodies"})};
        std::vector<b2JointId> joints;
        struct LayerJoint {
            LayerID owner;
            b2JointId id;
            int type = -1;
            float capturedLength = 0.0f;
            Physics2DJointSettings settings{};
            bool hasSettings = false;
        };
        NamedVector<LayerJoint> layerJoints{
            makeNamedVector<LayerJoint>(ContainerName{"Physics2DLayerJoints"})};
        NamedVector<LayerJoint> mouseJoints{
            makeNamedVector<LayerJoint>(ContainerName{"Physics2DMouseJoints"})};
        b2BodyId mouseAnchorBody = b2_nullBodyId;
        SharedPtr<RigidBody2D> floorBody;
        std::vector<PhysicsContactEvent> contactEvents;

        void registerBody(const SharedPtr<RigidBody2D>& body) {
            if (!body) return;
            bodies.add(body);
            if (b2Body_IsValid(body->bodyId)) {
                // The wrapper has a stable shared allocation and remains owned
                // by bodies until its user data is cleared or its body is destroyed.
                b2Body_SetUserData(body->bodyId, body.get());
            }
        }

        // Screen-space convention (+Y down), matching MPM/SoftBody gravity.
        Impl() : gravity{0.0f, 9.8f} {
            b2WorldDef worldDef = b2DefaultWorldDef();
            worldDef.gravity = gravity;
            worldId = b2CreateWorld(&worldDef);
        }

        ~Impl() {
            if (b2World_IsValid(worldId)) {
                b2DestroyWorld(worldId);
            }
        }
    };

    Physics2D::Physics2D() : impl_(new Impl()) {}

    Physics2D::~Physics2D() {
        delete impl_;
    }

    void Physics2D::setGravity(float gx, float gy) {
        impl_->gravity = {gx, gy};
        if (b2World_IsValid(impl_->worldId)) {
            b2World_SetGravity(impl_->worldId, impl_->gravity);
        }
    }

    void Physics2D::step(float deltaTime, int subStepCount) {
        impl_->contactEvents.clear();
        if (!b2World_IsValid(impl_->worldId) || deltaTime <= 0.0f) return;
        b2World_Step(impl_->worldId, deltaTime, subStepCount);
        const auto ownerForShape = [this](b2ShapeId shapeId) {
            if (!b2Shape_IsValid(shapeId)) return LayerID{};
            const b2BodyId bodyId = b2Shape_GetBody(shapeId);
            if (!b2Body_IsValid(bodyId)) return LayerID{};
            const auto* body = static_cast<const RigidBody2D*>(
                b2Body_GetUserData(bodyId));
            return body && (body->cloneIndex == -1 ||
                            RigidBody2D::isFractureShardCloneIndex(
                                body->cloneIndex))
                ? body->ownerLayerId : LayerID{};
        };
        const auto append = [&](PhysicsContactPhase phase, b2ShapeId shapeA,
                                b2ShapeId shapeB, b2Vec2 point = {},
                                b2Vec2 normal = {}, float speed = 0.0f) {
            PhysicsContactEvent event;
            event.phase = phase;
            event.firstLayerId = ownerForShape(shapeA);
            event.secondLayerId = ownerForShape(shapeB);
            if (event.firstLayerId.isNil() && event.secondLayerId.isNil()) return;
            event.point = {point.x, point.y};
            event.normal = {normal.x, normal.y};
            event.approachSpeed = std::max(0.0f, speed);
            impl_->contactEvents.push_back(std::move(event));
        };
        const b2ContactEvents events = b2World_GetContactEvents(impl_->worldId);
        for (int index = 0; index < events.beginCount; ++index) {
            const auto& event = events.beginEvents[index];
            append(PhysicsContactPhase::Begin, event.shapeIdA, event.shapeIdB);
        }
        for (int index = 0; index < events.endCount; ++index) {
            const auto& event = events.endEvents[index];
            append(PhysicsContactPhase::End, event.shapeIdA, event.shapeIdB);
        }
        for (int index = 0; index < events.hitCount; ++index) {
            const auto& event = events.hitEvents[index];
            append(PhysicsContactPhase::Hit, event.shapeIdA, event.shapeIdB,
                   event.point, event.normal, event.approachSpeed);
        }
    }

    std::vector<PhysicsContactEvent> Physics2D::takeContactEvents() {
        auto events = std::move(impl_->contactEvents);
        impl_->contactEvents.clear();
        return events;
    }

    Physics2DSnapshot Physics2D::snapshot() const {
        Physics2DSnapshot state;
        state.gravity = {impl_->gravity.x, impl_->gravity.y};
        state.bodies.reserve(impl_->bodies.size());

        std::size_t bodyIndex = 0;
        for (const auto& body : impl_->bodies) {
            if (!body) {
                ++bodyIndex;
                continue;
            }
            RigidBodySnapshot2D saved;
            saved.bodyIndex = bodyIndex++;
            saved.ownerLayerId = body->ownerLayerId;
            saved.cloneIndex = body->cloneIndex;
            saved.position = body->position();
            saved.angle = body->angle();
            saved.linearVelocity = body->linearVelocity();
            saved.angularVelocity = body->angularVelocity();
            saved.type = body->type();
            saved.awake = saved.type == RigidBody2D::Type::Static ||
                          (b2Body_IsValid(body->bodyId) &&
                           b2Body_IsAwake(body->bodyId));
            state.bodies.push_back(std::move(saved));
        }
        return state;
    }

    bool Physics2D::canRestoreSnapshot(const Physics2DSnapshot& state) const {
        if (!std::isfinite(state.gravity.x()) ||
            !std::isfinite(state.gravity.y())) {
            return false;
        }
        if (state.bodies.size() != impl_->bodies.size()) return false;

        std::size_t bodyIndex = 0;
        for (const auto& body : impl_->bodies) {
            if (!body || bodyIndex >= state.bodies.size()) return false;
            const auto& saved = state.bodies[bodyIndex];
            const bool validType =
                saved.type == RigidBody2D::Type::Static ||
                saved.type == RigidBody2D::Type::Kinematic ||
                saved.type == RigidBody2D::Type::Dynamic;
            if (saved.bodyIndex != bodyIndex ||
                saved.cloneIndex != body->cloneIndex ||
                saved.ownerLayerId != body->ownerLayerId || !validType ||
                !std::isfinite(saved.position.x()) ||
                !std::isfinite(saved.position.y()) ||
                !std::isfinite(saved.angle) ||
                !std::isfinite(saved.linearVelocity.x()) ||
                !std::isfinite(saved.linearVelocity.y()) ||
                !std::isfinite(saved.angularVelocity)) {
                return false;
            }
            ++bodyIndex;
        }
        return true;
    }

    bool Physics2D::restoreSnapshot(const Physics2DSnapshot& state) {
        if (!canRestoreSnapshot(state)) return false;

        setGravity(state.gravity.x(), state.gravity.y());
        std::size_t bodyIndex = 0;
        for (const auto& body : impl_->bodies) {
            const auto& saved = state.bodies[bodyIndex++];
            body->setType(saved.type);
            body->setTransform(saved.position, saved.angle);
            body->setLinearVelocity(saved.linearVelocity);
            body->setAngularVelocity(saved.angularVelocity);
        }

        // Apply sleep state after every body's transforms and velocities are
        // restored. Updating another body in the same Box2D island can wake a
        // body that was already put to sleep earlier in the loop.
        bodyIndex = 0;
        for (const auto& body : impl_->bodies) {
            const auto& saved = state.bodies[bodyIndex++];
            if (saved.type == RigidBody2D::Type::Static) continue;
            body->setAwake(saved.awake);
        }
        impl_->contactEvents.clear();
        return true;
    }

    void Physics2D::addStaticBox(float x, float y, float width, float height, float friction) {
        if (!b2World_IsValid(impl_->worldId)) return;

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.position = {x, y};
        bodyDef.type = b2_staticBody;
        b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);

        b2Polygon box = b2MakeBox(width / 2.0f, height / 2.0f);
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.material.friction = friction;
        shapeDef.enableContactEvents = true;
        shapeDef.enableHitEvents = true;
        b2CreatePolygonShape(bodyId, &shapeDef, &box);
        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        impl_->registerBody(rb);
    }

    void Physics2D::setStaticFloor(float topY, float width, float thickness, float friction) {
        if (!b2World_IsValid(impl_->worldId)) return;
        if (impl_->floorBody) {
            removeBody(impl_->floorBody);
            impl_->floorBody.reset();
        }

        const float safeWidth = std::max(1.0f, width);
        const float safeThickness = std::max(0.1f, thickness);
        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = b2_staticBody;
        bodyDef.position = {0.0f, topY + safeThickness * 0.5f};
        const b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);
        const b2Polygon box = b2MakeBox(safeWidth * 0.5f, safeThickness * 0.5f);
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.material.friction = friction;
        shapeDef.enableContactEvents = true;
        shapeDef.enableHitEvents = true;
        b2CreatePolygonShape(bodyId, &shapeDef, &box);

        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        rb->cloneIndex = -3;
        impl_->registerBody(rb);
        impl_->floorBody = rb;
    }

    void Physics2D::addStaticCircle(float x, float y, float radius, float friction) {
        if (!b2World_IsValid(impl_->worldId)) return;

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.position = {x, y};
        bodyDef.type = b2_staticBody;
        b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);

        b2Circle circle = { {0.0f, 0.0f}, radius };
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.material.friction = friction;
        b2CreateCircleShape(bodyId, &shapeDef, &circle);
        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        impl_->registerBody(rb);
    }

    SharedPtr<RigidBody2D> Physics2D::addStaticAnchor(float x, float y, float radius) {
        if (!b2World_IsValid(impl_->worldId)) return nullptr;

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.position = {x, y};
        bodyDef.type = b2_staticBody;
        b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);

        b2Circle circle = { {0.0f, 0.0f}, std::max(0.5f, radius) };
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.material.friction = 0.6f;
        b2CreateCircleShape(bodyId, &shapeDef, &circle);
        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        impl_->registerBody(rb);
        return rb;
    }

    SharedPtr<RigidBody2D> Physics2D::addDynamicBox(float x, float y, float width, float height, float density, float friction, float restitution) {
        if (!b2World_IsValid(impl_->worldId)) return nullptr;

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = b2_dynamicBody;
        bodyDef.position = {x, y};
        b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);

        b2Polygon box = b2MakeBox(width / 2.0f, height / 2.0f);
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.density = density;
        shapeDef.material.friction = friction;
        shapeDef.material.restitution = restitution;
        shapeDef.enableContactEvents = true;
        shapeDef.enableHitEvents = true;

        b2CreatePolygonShape(bodyId, &shapeDef, &box);

        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        impl_->registerBody(rb);
        
        return rb;
    }

    SharedPtr<RigidBody2D> Physics2D::addDynamicCircle(float x, float y, float radius, float density, float friction, float restitution) {
        if (!b2World_IsValid(impl_->worldId)) return nullptr;

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = b2_dynamicBody;
        bodyDef.position = {x, y};
        b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);

        b2Circle circle = { {0.0f, 0.0f}, radius };
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.density = density;
        shapeDef.material.friction = friction;
        shapeDef.material.restitution = restitution;
        shapeDef.enableContactEvents = true;
        shapeDef.enableHitEvents = true;

        b2CreateCircleShape(bodyId, &shapeDef, &circle);

        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        impl_->registerBody(rb);
        
        return rb;
    }

    void Physics2D::removeBody(const SharedPtr<RigidBody2D>& body) {
        if (!body || !b2Body_IsValid(body->getId()) || !b2World_IsValid(impl_->worldId)) return;
        if (b2StoreWorldId(b2Body_GetWorld(body->getId())) != b2StoreWorldId(impl_->worldId)) return;

        const b2BodyId bodyId = body->getId();
        b2DestroyBody(bodyId);
        body->bodyId = b2_nullBodyId;
        // Box2D destroys attached joints with the body. Drop their stale ids.
        std::erase_if(impl_->joints, [](b2JointId id) { return !b2Joint_IsValid(id); });
        impl_->layerJoints.removeIf(
            [](const Impl::LayerJoint& joint) { return !b2Joint_IsValid(joint.id); });
        impl_->mouseJoints.removeIf(
            [](const Impl::LayerJoint& joint) { return !b2Joint_IsValid(joint.id); });
        impl_->bodies.removeIf(
            [&](const SharedPtr<RigidBody2D>& candidate) {
                return !candidate || candidate.get() == body.get();
            });
    }

    SharedPtr<RigidBody2D> Physics2D::addPolygonBody(float x, float y, const std::vector<QVector2D>& vertices, bool isDynamic, float density, float friction, float restitution) {
        if (!b2World_IsValid(impl_->worldId) || vertices.size() < 3) return nullptr;

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = isDynamic ? b2_dynamicBody : b2_staticBody;
        bodyDef.position = {x, y};
        b2BodyId bodyId = b2CreateBody(impl_->worldId, &bodyDef);

        std::vector<b2Vec2> b2verts;
        for (const auto& v : vertices) {
            b2verts.push_back({v.x(), v.y()});
        }

        b2Hull hull = b2ComputeHull(b2verts.data(), (int)b2verts.size());
        if (hull.count < 3) {
            b2DestroyBody(bodyId);
            return nullptr;
        }
        b2Polygon poly = b2MakePolygon(&hull, 0.01f); // Note: API changed - requires Hull
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.density = density;
        shapeDef.material.friction = friction;
        shapeDef.material.restitution = restitution;
        shapeDef.enableContactEvents = true;
        shapeDef.enableHitEvents = true;
        b2CreatePolygonShape(bodyId, &shapeDef, &poly);

        auto rb = makeShared<RigidBody2D>();
        rb->bodyId = bodyId;
        rb->setPolygonColliderVertices(poly.vertices, poly.count);
        impl_->registerBody(rb);
        return rb;
    }

    b2JointId Physics2D::addDistanceJoint(SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB, float length, float damping, float stiffness,
        bool spring, bool rope, QVector2D localAnchorA, QVector2D localAnchorB) {
        if (!bodyA || !bodyB || !b2Body_IsValid(bodyA->getId()) || !b2Body_IsValid(bodyB->getId())) return b2_nullJointId;
        if (bodyA == bodyB || b2StoreWorldId(b2Body_GetWorld(bodyA->getId())) != b2StoreWorldId(impl_->worldId) ||
            b2StoreWorldId(b2Body_GetWorld(bodyB->getId())) != b2StoreWorldId(impl_->worldId)) return b2_nullJointId;
        if (!std::isfinite(length) || !std::isfinite(damping) || !std::isfinite(stiffness) ||
            !std::isfinite(localAnchorA.x()) || !std::isfinite(localAnchorA.y()) ||
            !std::isfinite(localAnchorB.x()) || !std::isfinite(localAnchorB.y())) return b2_nullJointId;

        b2DistanceJointDef jointDef = b2DefaultDistanceJointDef();
        jointDef.bodyIdA = bodyA->getId();
        jointDef.bodyIdB = bodyB->getId();
        jointDef.localAnchorA = {localAnchorA.x(), localAnchorA.y()};
        jointDef.localAnchorB = {localAnchorB.x(), localAnchorB.y()};
        if (length <= 0.0f) {
            const auto a = b2Body_GetWorldPoint(bodyA->getId(), jointDef.localAnchorA);
            const auto b = b2Body_GetWorldPoint(bodyB->getId(), jointDef.localAnchorB);
            length = std::hypot(b.x - a.x, b.y - a.y);
        }
        jointDef.length = std::max(0.005f, length);
        jointDef.dampingRatio = std::clamp(damping, 0.0f, 10.0f);
        // Box2D requires enableSpring for limits. Zero hertz removes the
        // bilateral spring force, leaving only the rope's maximum length.
        jointDef.enableSpring = rope || (spring && stiffness > 0.0f);
        jointDef.hertz = rope ? 0.0f : std::clamp(stiffness, 0.0f, 120.0f);
        jointDef.enableLimit = rope;
        jointDef.minLength = 0.005f;
        jointDef.maxLength = jointDef.length;

        const b2JointId jointId = b2CreateDistanceJoint(impl_->worldId, &jointDef);
        if (!B2_IS_NULL(jointId)) {
            impl_->joints.push_back(jointId);
        }
        return jointId;
    }

    void Physics2D::removeJoint(b2JointId jointId) {
        if (!b2World_IsValid(impl_->worldId) || B2_IS_NULL(jointId) ||
            !b2Joint_IsValid(jointId)) {
            return;
        }
        if (b2StoreWorldId(b2Joint_GetWorld(jointId)) != b2StoreWorldId(impl_->worldId)) return;
        b2DestroyJoint(jointId);
        impl_->joints.erase(
            std::remove_if(impl_->joints.begin(), impl_->joints.end(),
                           [jointId](const b2JointId candidate) {
                               return b2StoreJointId(candidate) == b2StoreJointId(jointId);
                           }),
            impl_->joints.end());
        impl_->layerJoints.removeIf(
            [jointId](const Impl::LayerJoint& candidate) {
                return b2StoreJointId(candidate.id) == b2StoreJointId(jointId);
            });
        impl_->mouseJoints.removeIf(
            [jointId](const Impl::LayerJoint& candidate) {
                return b2StoreJointId(candidate.id) == b2StoreJointId(jointId);
            });
    }

    void Physics2D::clearJoints() {
        impl_->layerJoints.clear();
        impl_->mouseJoints.clear();
        if (!b2World_IsValid(impl_->worldId)) {
            impl_->joints.clear();
            return;
        }
        for (const b2JointId jointId : impl_->joints) {
            if (b2Joint_IsValid(jointId)) {
                b2DestroyJoint(jointId);
            }
        }
        impl_->joints.clear();
    }

    const std::vector<b2JointId>& Physics2D::getJoints() const {
        return impl_->joints;
    }

    void Physics2D::setLayerJoint(LayerID owner, b2JointId jointId) {
        setLayerJoint(owner, jointId, -1);
    }

    void Physics2D::setLayerJoint(LayerID owner, b2JointId jointId, int type) {
        removeLayerJoint(owner);
        if (b2Joint_IsValid(jointId)) {
            Impl::LayerJoint layerJoint;
            layerJoint.owner = owner;
            layerJoint.id = jointId;
            layerJoint.type = type;
            if (type == 0 || type == 3 || type == 4) {
                layerJoint.capturedLength = b2DistanceJoint_GetLength(jointId);
            }
            impl_->layerJoints.add(std::move(layerJoint));
        }
    }

    bool Physics2D::hasLayerJoint(LayerID owner) const {
        for (const auto& joint : impl_->layerJoints) {
            if (joint.owner == owner && b2Joint_IsValid(joint.id)) return true;
        }
        return false;
    }

    void Physics2D::removeLayerJoint(LayerID owner) {
        for (const auto& joint : impl_->layerJoints) {
            if (joint.owner == owner) removeJoint(joint.id);
        }
        impl_->layerJoints.removeIf(
            [owner](const Impl::LayerJoint& joint) { return joint.owner == owner; });
    }

    bool Physics2D::updateLayerJointSettings(
        LayerID owner, const Physics2DJointSettings& settings) {
        if (settings.type < 0 || settings.type > 7 ||
            !std::isfinite(settings.length) ||
            !std::isfinite(settings.springHertz) ||
            !std::isfinite(settings.dampingRatio) ||
            !std::isfinite(settings.springTargetAngleDegrees) ||
            !std::isfinite(settings.lowerAngleDegrees) ||
            !std::isfinite(settings.upperAngleDegrees) ||
            !std::isfinite(settings.lowerTranslation) ||
            !std::isfinite(settings.upperTranslation) ||
            !std::isfinite(settings.motorSpeed) ||
            !std::isfinite(settings.motorForce)) {
            return false;
        }

        for (auto& joint : impl_->layerJoints) {
            if (joint.owner != owner || joint.type != settings.type ||
                !b2Joint_IsValid(joint.id)) {
                continue;
            }

            Physics2DJointSettings applied = settings;
            applied.springHertz = std::clamp(applied.springHertz, 0.0f, 120.0f);
            applied.dampingRatio = std::clamp(applied.dampingRatio, 0.0f, 10.0f);
            applied.motorForce = std::max(0.0f, applied.motorForce);
            applied.lowerTranslation = std::min(
                settings.lowerTranslation, settings.upperTranslation);
            applied.upperTranslation = std::max(
                settings.lowerTranslation, settings.upperTranslation);

            constexpr float kDegreesToRadians =
                0.01745329251994329577f;
            constexpr float kMaxRevoluteLimitDegrees = 178.2f;
            const float lowerAngle = std::clamp(
                std::min(settings.lowerAngleDegrees, settings.upperAngleDegrees),
                -kMaxRevoluteLimitDegrees, kMaxRevoluteLimitDegrees) *
                kDegreesToRadians;
            const float upperAngle = std::clamp(
                std::max(settings.lowerAngleDegrees, settings.upperAngleDegrees),
                -kMaxRevoluteLimitDegrees, kMaxRevoluteLimitDegrees) *
                kDegreesToRadians;
            const float motorSpeedRadians =
                settings.motorSpeed * kDegreesToRadians;
            bool changed = !joint.hasSettings;

            if (settings.type == 0 || settings.type == 3 || settings.type == 4) {
                const bool enableSpring = settings.type == 3 || settings.type == 4;
                const bool enableRopeLimit = settings.type == 4;
                const bool enableMotor = settings.motorEnabled &&
                                         applied.motorForce > 0.0f;
                changed = changed || settings.length != joint.settings.length ||
                    applied.springHertz != joint.settings.springHertz ||
                    applied.dampingRatio != joint.settings.dampingRatio ||
                    enableSpring != joint.settings.springEnabled ||
                    enableRopeLimit != joint.settings.linearLimitEnabled ||
                    enableMotor != joint.settings.motorEnabled ||
                    settings.motorSpeed != joint.settings.motorSpeed ||
                    applied.motorForce != joint.settings.motorForce;
                if (!joint.hasSettings ||
                    settings.length != joint.settings.length) {
                    const float length = settings.length > 0.0f
                        ? settings.length : joint.capturedLength;
                    b2DistanceJoint_SetLength(joint.id, length);
                    if (enableRopeLimit) {
                        b2DistanceJoint_SetLengthRange(
                            joint.id, 0.005f, std::max(0.005f, length));
                    }
                }
                if (!joint.hasSettings || enableSpring != joint.settings.springEnabled) {
                    b2DistanceJoint_EnableSpring(joint.id, enableSpring);
                }
                if (!joint.hasSettings || applied.springHertz != joint.settings.springHertz) {
                    b2DistanceJoint_SetSpringHertz(joint.id, applied.springHertz);
                }
                if (!joint.hasSettings || applied.dampingRatio != joint.settings.dampingRatio) {
                    b2DistanceJoint_SetSpringDampingRatio(joint.id, applied.dampingRatio);
                }
                if (!joint.hasSettings || enableRopeLimit != joint.settings.linearLimitEnabled) {
                    b2DistanceJoint_EnableLimit(joint.id, enableRopeLimit);
                }
                if (!joint.hasSettings || enableMotor != joint.settings.motorEnabled) {
                    b2DistanceJoint_EnableMotor(joint.id, enableMotor);
                }
                if (!joint.hasSettings || settings.motorSpeed != joint.settings.motorSpeed) {
                    b2DistanceJoint_SetMotorSpeed(joint.id, settings.motorSpeed);
                }
                if (!joint.hasSettings || applied.motorForce != joint.settings.motorForce) {
                    b2DistanceJoint_SetMaxMotorForce(joint.id, applied.motorForce);
                }
                applied.springEnabled = enableSpring;
                applied.linearLimitEnabled = enableRopeLimit;
                applied.motorEnabled = enableMotor;
            } else if (settings.type == 1 || settings.type == 2) {
                const bool enableMotor = settings.type == 2 &&
                                         settings.motorEnabled &&
                                         applied.motorForce > 0.0f;
                changed = changed || settings.springEnabled != joint.settings.springEnabled ||
                    applied.springHertz != joint.settings.springHertz ||
                    applied.dampingRatio != joint.settings.dampingRatio ||
                    settings.springTargetAngleDegrees !=
                        joint.settings.springTargetAngleDegrees ||
                    settings.angleLimitEnabled != joint.settings.angleLimitEnabled ||
                    lowerAngle != joint.settings.lowerAngleDegrees ||
                    upperAngle != joint.settings.upperAngleDegrees ||
                    enableMotor != joint.settings.motorEnabled ||
                    motorSpeedRadians != joint.settings.motorSpeed ||
                    applied.motorForce != joint.settings.motorForce;
                if (!joint.hasSettings || settings.springEnabled != joint.settings.springEnabled) {
                    b2RevoluteJoint_EnableSpring(joint.id, settings.springEnabled);
                }
                if (!joint.hasSettings || applied.springHertz != joint.settings.springHertz) {
                    b2RevoluteJoint_SetSpringHertz(joint.id, applied.springHertz);
                }
                if (!joint.hasSettings || applied.dampingRatio != joint.settings.dampingRatio) {
                    b2RevoluteJoint_SetSpringDampingRatio(joint.id, applied.dampingRatio);
                }
                if (!joint.hasSettings || settings.springTargetAngleDegrees !=
                        joint.settings.springTargetAngleDegrees) {
                    b2RevoluteJoint_SetTargetAngle(
                        joint.id, settings.springTargetAngleDegrees *
                                      kDegreesToRadians);
                }
                if (!joint.hasSettings || settings.angleLimitEnabled != joint.settings.angleLimitEnabled) {
                    b2RevoluteJoint_EnableLimit(joint.id, settings.angleLimitEnabled);
                }
                if (!joint.hasSettings || lowerAngle != joint.settings.lowerAngleDegrees ||
                    upperAngle != joint.settings.upperAngleDegrees) {
                    b2RevoluteJoint_SetLimits(joint.id, lowerAngle, upperAngle);
                }
                if (!joint.hasSettings || enableMotor != joint.settings.motorEnabled) {
                    b2RevoluteJoint_EnableMotor(joint.id, enableMotor);
                }
                if (!joint.hasSettings || motorSpeedRadians != joint.settings.motorSpeed) {
                    b2RevoluteJoint_SetMotorSpeed(joint.id, motorSpeedRadians);
                }
                if (!joint.hasSettings || applied.motorForce != joint.settings.motorForce) {
                    b2RevoluteJoint_SetMaxMotorTorque(joint.id, applied.motorForce);
                }
                applied.motorEnabled = enableMotor;
                applied.motorSpeed = motorSpeedRadians;
                applied.lowerAngleDegrees = lowerAngle;
                applied.upperAngleDegrees = upperAngle;
            } else if (settings.type == 5) {
                const bool enableMotor = settings.motorEnabled &&
                                         applied.motorForce > 0.0f;
                changed = changed || settings.springEnabled != joint.settings.springEnabled ||
                    applied.springHertz != joint.settings.springHertz ||
                    applied.dampingRatio != joint.settings.dampingRatio ||
                    settings.length != joint.settings.length ||
                    settings.linearLimitEnabled != joint.settings.linearLimitEnabled ||
                    applied.lowerTranslation != joint.settings.lowerTranslation ||
                    applied.upperTranslation != joint.settings.upperTranslation ||
                    enableMotor != joint.settings.motorEnabled ||
                    settings.motorSpeed != joint.settings.motorSpeed ||
                    applied.motorForce != joint.settings.motorForce;
                if (!joint.hasSettings || settings.springEnabled != joint.settings.springEnabled) {
                    b2PrismaticJoint_EnableSpring(joint.id, settings.springEnabled);
                }
                if (!joint.hasSettings || applied.springHertz != joint.settings.springHertz) {
                    b2PrismaticJoint_SetSpringHertz(joint.id, applied.springHertz);
                }
                if (!joint.hasSettings || applied.dampingRatio != joint.settings.dampingRatio) {
                    b2PrismaticJoint_SetSpringDampingRatio(joint.id, applied.dampingRatio);
                }
                if (!joint.hasSettings || settings.length != joint.settings.length) {
                    b2PrismaticJoint_SetTargetTranslation(joint.id, settings.length);
                }
                if (!joint.hasSettings || settings.linearLimitEnabled != joint.settings.linearLimitEnabled) {
                    b2PrismaticJoint_EnableLimit(joint.id, settings.linearLimitEnabled);
                }
                if (!joint.hasSettings || applied.lowerTranslation != joint.settings.lowerTranslation ||
                    applied.upperTranslation != joint.settings.upperTranslation) {
                    b2PrismaticJoint_SetLimits(joint.id, applied.lowerTranslation,
                                               applied.upperTranslation);
                }
                if (!joint.hasSettings || enableMotor != joint.settings.motorEnabled) {
                    b2PrismaticJoint_EnableMotor(joint.id, enableMotor);
                }
                if (!joint.hasSettings || settings.motorSpeed != joint.settings.motorSpeed) {
                    b2PrismaticJoint_SetMotorSpeed(joint.id, settings.motorSpeed);
                }
                if (!joint.hasSettings || applied.motorForce != joint.settings.motorForce) {
                    b2PrismaticJoint_SetMaxMotorForce(joint.id, applied.motorForce);
                }
                applied.motorEnabled = enableMotor;
            } else if (settings.type == 6) {
                const bool enableSpring = settings.springHertz > 0.0f;
                const bool enableMotor = settings.motorEnabled &&
                                         applied.motorForce > 0.0f;
                changed = changed || enableSpring != joint.settings.springEnabled ||
                    applied.springHertz != joint.settings.springHertz ||
                    applied.dampingRatio != joint.settings.dampingRatio ||
                    settings.linearLimitEnabled != joint.settings.linearLimitEnabled ||
                    applied.lowerTranslation != joint.settings.lowerTranslation ||
                    applied.upperTranslation != joint.settings.upperTranslation ||
                    enableMotor != joint.settings.motorEnabled ||
                    motorSpeedRadians != joint.settings.motorSpeed ||
                    applied.motorForce != joint.settings.motorForce;
                if (!joint.hasSettings || enableSpring != joint.settings.springEnabled) {
                    b2WheelJoint_EnableSpring(joint.id, enableSpring);
                }
                if (!joint.hasSettings || applied.springHertz != joint.settings.springHertz) {
                    b2WheelJoint_SetSpringHertz(joint.id, applied.springHertz);
                }
                if (!joint.hasSettings || applied.dampingRatio != joint.settings.dampingRatio) {
                    b2WheelJoint_SetSpringDampingRatio(joint.id, applied.dampingRatio);
                }
                if (!joint.hasSettings || settings.linearLimitEnabled != joint.settings.linearLimitEnabled) {
                    b2WheelJoint_EnableLimit(joint.id, settings.linearLimitEnabled);
                }
                if (!joint.hasSettings || applied.lowerTranslation != joint.settings.lowerTranslation ||
                    applied.upperTranslation != joint.settings.upperTranslation) {
                    b2WheelJoint_SetLimits(joint.id, applied.lowerTranslation,
                                           applied.upperTranslation);
                }
                if (!joint.hasSettings || enableMotor != joint.settings.motorEnabled) {
                    b2WheelJoint_EnableMotor(joint.id, enableMotor);
                }
                if (!joint.hasSettings || motorSpeedRadians != joint.settings.motorSpeed) {
                    b2WheelJoint_SetMotorSpeed(joint.id, motorSpeedRadians);
                }
                if (!joint.hasSettings || applied.motorForce != joint.settings.motorForce) {
                    b2WheelJoint_SetMaxMotorTorque(joint.id, applied.motorForce);
                }
                applied.springEnabled = enableSpring;
                applied.motorEnabled = enableMotor;
                applied.motorSpeed = motorSpeedRadians;
            } else if (settings.type == 7) {
                changed = changed || applied.springHertz != joint.settings.springHertz ||
                    applied.dampingRatio != joint.settings.dampingRatio;
                if (!joint.hasSettings || applied.springHertz != joint.settings.springHertz) {
                    b2WeldJoint_SetLinearHertz(joint.id, applied.springHertz);
                    b2WeldJoint_SetAngularHertz(joint.id, applied.springHertz);
                }
                if (!joint.hasSettings || applied.dampingRatio != joint.settings.dampingRatio) {
                    b2WeldJoint_SetLinearDampingRatio(joint.id, applied.dampingRatio);
                    b2WeldJoint_SetAngularDampingRatio(joint.id, applied.dampingRatio);
                }
            }

            const bool collideConnectedChanged =
                !joint.hasSettings ||
                settings.collideConnected != joint.settings.collideConnected;
            changed = changed || collideConnectedChanged;
            if (collideConnectedChanged) {
                b2Joint_SetCollideConnected(joint.id,
                                            settings.collideConnected);
            }

            if (changed) b2Joint_WakeBodies(joint.id);
            joint.settings = applied;
            joint.hasSettings = true;
            return true;
        }
        return false;
    }

    float Physics2D::layerJointForce(LayerID owner) const {
        for (const auto& joint : impl_->layerJoints) {
            if (joint.owner != owner || !b2Joint_IsValid(joint.id)) continue;
            const b2Vec2 force = b2Joint_GetConstraintForce(joint.id);
            return std::hypot(force.x, force.y);
        }
        return 0.0f;
    }

    float Physics2D::layerJointTorque(LayerID owner) const {
        for (const auto& joint : impl_->layerJoints) {
            if (joint.owner != owner || !b2Joint_IsValid(joint.id)) continue;
            return std::abs(b2Joint_GetConstraintTorque(joint.id));
        }
        return 0.0f;
    }

    bool Physics2D::startMouseDrag(
        LayerID owner, SharedPtr<RigidBody2D> body, QVector2D target,
        float hertz, float dampingRatio, float maxForce) {
        if (!body || body->type() != RigidBody2D::Type::Dynamic ||
            !b2Body_IsValid(body->getId()) || !b2World_IsValid(impl_->worldId) ||
            !std::isfinite(target.x()) || !std::isfinite(target.y()) ||
            !std::isfinite(hertz) || !std::isfinite(dampingRatio) ||
            !std::isfinite(maxForce)) return false;
        if (b2StoreWorldId(b2Body_GetWorld(body->getId())) !=
            b2StoreWorldId(impl_->worldId)) return false;

        endMouseDrag(owner);
        if (!b2Body_IsValid(impl_->mouseAnchorBody)) {
            b2BodyDef anchorDef = b2DefaultBodyDef();
            anchorDef.type = b2_staticBody;
            impl_->mouseAnchorBody = b2CreateBody(impl_->worldId, &anchorDef);
        }
        if (!b2Body_IsValid(impl_->mouseAnchorBody)) return false;

        b2MouseJointDef jointDef = b2DefaultMouseJointDef();
        jointDef.bodyIdA = impl_->mouseAnchorBody;
        jointDef.bodyIdB = body->getId();
        jointDef.target = {target.x(), target.y()};
        jointDef.hertz = std::clamp(hertz, 0.1f, 60.0f);
        jointDef.dampingRatio = std::clamp(dampingRatio, 0.0f, 10.0f);
        jointDef.maxForce = std::max(1.0f, maxForce);
        const b2JointId jointId = b2CreateMouseJoint(impl_->worldId, &jointDef);
        if (B2_IS_NULL(jointId)) return false;
        impl_->joints.push_back(jointId);
        impl_->mouseJoints.add(Impl::LayerJoint{owner, jointId});
        body->setAwake(true);
        return true;
    }

    bool Physics2D::updateMouseDrag(LayerID owner, QVector2D target) {
        if (!std::isfinite(target.x()) || !std::isfinite(target.y())) return false;
        for (const auto& joint : impl_->mouseJoints) {
            if (joint.owner != owner || !b2Joint_IsValid(joint.id)) continue;
            b2MouseJoint_SetTarget(joint.id, {target.x(), target.y()});
            return true;
        }
        return false;
    }

    void Physics2D::endMouseDrag(LayerID owner) {
        std::vector<b2JointId> joints;
        for (const auto& joint : impl_->mouseJoints) {
            if (joint.owner == owner) joints.push_back(joint.id);
        }
        for (const b2JointId joint : joints) removeJoint(joint);
        impl_->mouseJoints.removeIf(
            [owner](const Impl::LayerJoint& joint) { return joint.owner == owner; });
    }

    bool Physics2D::hasMouseDrag(LayerID owner) const {
        for (const auto& joint : impl_->mouseJoints) {
            if (joint.owner == owner && b2Joint_IsValid(joint.id)) return true;
        }
        return false;
    }

    b2JointId Physics2D::addRevoluteJoint(SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
                                          QVector2D anchor, bool enableAngleLimit,
                                          float lowerAngleDegrees, float upperAngleDegrees,
                                          bool enableMotor, float motorSpeedDegreesPerSecond,
                                          float maxMotorTorque) {
        if (!bodyA || !bodyB || !std::isfinite(anchor.x()) ||
            !std::isfinite(anchor.y())) return b2_nullJointId;
        return addRevoluteJointWithLocalAnchors(
            bodyA, bodyB, bodyA->worldToLocalPoint(anchor),
            bodyB->worldToLocalPoint(anchor), enableAngleLimit,
            lowerAngleDegrees, upperAngleDegrees, enableMotor,
            motorSpeedDegreesPerSecond, maxMotorTorque);
    }

    b2JointId Physics2D::addRevoluteJointWithLocalAnchors(
        SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
        QVector2D localAnchorA, QVector2D localAnchorB,
        bool enableAngleLimit, float lowerAngleDegrees,
        float upperAngleDegrees, bool enableMotor,
        float motorSpeedDegreesPerSecond, float maxMotorTorque) {
        if (!bodyA || !bodyB || bodyA == bodyB ||
            !b2Body_IsValid(bodyA->getId()) || !b2Body_IsValid(bodyB->getId())) return b2_nullJointId;
        if (b2StoreWorldId(b2Body_GetWorld(bodyA->getId())) != b2StoreWorldId(impl_->worldId) ||
            b2StoreWorldId(b2Body_GetWorld(bodyB->getId())) != b2StoreWorldId(impl_->worldId)) return b2_nullJointId;
        if (!std::isfinite(localAnchorA.x()) || !std::isfinite(localAnchorA.y()) ||
            !std::isfinite(localAnchorB.x()) || !std::isfinite(localAnchorB.y()) ||
            !std::isfinite(lowerAngleDegrees) || !std::isfinite(upperAngleDegrees) ||
            !std::isfinite(motorSpeedDegreesPerSecond) ||
            !std::isfinite(maxMotorTorque)) return b2_nullJointId;

        b2RevoluteJointDef jointDef = b2DefaultRevoluteJointDef();
        jointDef.bodyIdA = bodyA->getId();
        jointDef.bodyIdB = bodyB->getId();
        jointDef.localAnchorA = {localAnchorA.x(), localAnchorA.y()};
        jointDef.localAnchorB = {localAnchorB.x(), localAnchorB.y()};
        jointDef.referenceAngle = bodyB->angle() - bodyA->angle();
        jointDef.enableLimit = enableAngleLimit;
        constexpr float kDegreesToRadians = 0.01745329251994329577f;
        constexpr float kMaxLimitDegrees = 178.2f;
        if (enableAngleLimit) {
            jointDef.lowerAngle = std::clamp(
                std::min(lowerAngleDegrees, upperAngleDegrees),
                -kMaxLimitDegrees, kMaxLimitDegrees) * kDegreesToRadians;
            jointDef.upperAngle = std::clamp(
                std::max(lowerAngleDegrees, upperAngleDegrees),
                -kMaxLimitDegrees, kMaxLimitDegrees) * kDegreesToRadians;
        }
        jointDef.enableMotor = enableMotor && maxMotorTorque > 0.0f;
        jointDef.motorSpeed = motorSpeedDegreesPerSecond * kDegreesToRadians;
        jointDef.maxMotorTorque = std::max(0.0f, maxMotorTorque);

        const b2JointId jointId = b2CreateRevoluteJoint(impl_->worldId, &jointDef);
        if (!B2_IS_NULL(jointId)) {
            impl_->joints.push_back(jointId);
        }
        return jointId;
    }

    b2JointId Physics2D::addPrismaticJoint(
        SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
        QVector2D anchor, QVector2D axis, bool enableLimit, float lowerLimit,
        float upperLimit, bool enableMotor, float motorSpeed, float maxMotorForce) {
        if (!bodyA || !bodyB || !std::isfinite(anchor.x()) ||
            !std::isfinite(anchor.y())) return b2_nullJointId;
        return addPrismaticJointWithLocalAnchors(
            bodyA, bodyB, bodyA->worldToLocalPoint(anchor),
            bodyB->worldToLocalPoint(anchor), axis, enableLimit, lowerLimit,
            upperLimit, enableMotor, motorSpeed, maxMotorForce);
    }

    b2JointId Physics2D::addPrismaticJointWithLocalAnchors(
        SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
        QVector2D localAnchorA, QVector2D localAnchorB, QVector2D axis,
        bool enableLimit, float lowerLimit, float upperLimit,
        bool enableMotor, float motorSpeed, float maxMotorForce) {
        if (!bodyA || !bodyB || bodyA == bodyB ||
            !b2Body_IsValid(bodyA->getId()) || !b2Body_IsValid(bodyB->getId())) return b2_nullJointId;
        if (b2StoreWorldId(b2Body_GetWorld(bodyA->getId())) != b2StoreWorldId(impl_->worldId) ||
            b2StoreWorldId(b2Body_GetWorld(bodyB->getId())) != b2StoreWorldId(impl_->worldId)) return b2_nullJointId;
        if (!std::isfinite(localAnchorA.x()) || !std::isfinite(localAnchorA.y()) ||
            !std::isfinite(localAnchorB.x()) || !std::isfinite(localAnchorB.y()) ||
            !std::isfinite(axis.x()) || !std::isfinite(axis.y()) ||
            !std::isfinite(lowerLimit) || !std::isfinite(upperLimit) ||
            !std::isfinite(motorSpeed) || !std::isfinite(maxMotorForce)) return b2_nullJointId;
        if (axis.lengthSquared() < 0.000001f) axis = QVector2D(1.0f, 0.0f);
        else axis.normalize();
        b2PrismaticJointDef jointDef = b2DefaultPrismaticJointDef();
        jointDef.bodyIdA = bodyA->getId();
        jointDef.bodyIdB = bodyB->getId();
        jointDef.localAnchorA = {localAnchorA.x(), localAnchorA.y()};
        jointDef.localAnchorB = {localAnchorB.x(), localAnchorB.y()};
        jointDef.localAxisA = b2Body_GetLocalVector(bodyA->getId(), {axis.x(), axis.y()});
        jointDef.referenceAngle = bodyB->angle() - bodyA->angle();
        jointDef.enableLimit = enableLimit;
        jointDef.lowerTranslation = std::min(lowerLimit, upperLimit);
        jointDef.upperTranslation = std::max(lowerLimit, upperLimit);
        jointDef.enableMotor = enableMotor && maxMotorForce > 0.0f;
        jointDef.motorSpeed = motorSpeed;
        jointDef.maxMotorForce = std::max(0.0f, maxMotorForce);
        const b2JointId jointId = b2CreatePrismaticJoint(impl_->worldId, &jointDef);
        if (!B2_IS_NULL(jointId)) impl_->joints.push_back(jointId);
        return jointId;
    }

    b2JointId Physics2D::addWheelJointWithLocalAnchors(
        SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
        QVector2D localAnchorA, QVector2D localAnchorB, QVector2D axis,
        bool enableSpring, float springHertz, float dampingRatio,
        bool enableLimit, float lowerLimit, float upperLimit,
        bool enableMotor, float motorSpeedDegreesPerSecond,
        float maxMotorTorque) {
        if (!bodyA || !bodyB || bodyA == bodyB ||
            !b2Body_IsValid(bodyA->getId()) || !b2Body_IsValid(bodyB->getId())) return b2_nullJointId;
        if (b2StoreWorldId(b2Body_GetWorld(bodyA->getId())) != b2StoreWorldId(impl_->worldId) ||
            b2StoreWorldId(b2Body_GetWorld(bodyB->getId())) != b2StoreWorldId(impl_->worldId)) return b2_nullJointId;
        if (!std::isfinite(localAnchorA.x()) || !std::isfinite(localAnchorA.y()) ||
            !std::isfinite(localAnchorB.x()) || !std::isfinite(localAnchorB.y()) ||
            !std::isfinite(axis.x()) || !std::isfinite(axis.y()) ||
            !std::isfinite(springHertz) || !std::isfinite(dampingRatio) ||
            !std::isfinite(lowerLimit) || !std::isfinite(upperLimit) ||
            !std::isfinite(motorSpeedDegreesPerSecond) ||
            !std::isfinite(maxMotorTorque)) return b2_nullJointId;
        if (axis.lengthSquared() < 0.000001f) axis = QVector2D(1.0f, 0.0f);
        else axis.normalize();

        b2WheelJointDef jointDef = b2DefaultWheelJointDef();
        jointDef.bodyIdA = bodyA->getId();
        jointDef.bodyIdB = bodyB->getId();
        jointDef.localAnchorA = {localAnchorA.x(), localAnchorA.y()};
        jointDef.localAnchorB = {localAnchorB.x(), localAnchorB.y()};
        jointDef.localAxisA = b2Body_GetLocalVector(bodyA->getId(),
                                                    {axis.x(), axis.y()});
        jointDef.enableSpring = enableSpring && springHertz > 0.0f;
        jointDef.hertz = std::clamp(springHertz, 0.0f, 120.0f);
        jointDef.dampingRatio = std::clamp(dampingRatio, 0.0f, 10.0f);
        jointDef.enableLimit = enableLimit;
        jointDef.lowerTranslation = std::min(lowerLimit, upperLimit);
        jointDef.upperTranslation = std::max(lowerLimit, upperLimit);
        constexpr float kDegreesToRadians = 0.01745329251994329577f;
        jointDef.enableMotor = enableMotor && maxMotorTorque > 0.0f;
        jointDef.motorSpeed = motorSpeedDegreesPerSecond * kDegreesToRadians;
        jointDef.maxMotorTorque = std::max(0.0f, maxMotorTorque);

        const b2JointId jointId = b2CreateWheelJoint(impl_->worldId, &jointDef);
        if (!B2_IS_NULL(jointId)) impl_->joints.push_back(jointId);
        return jointId;
    }

    b2JointId Physics2D::addWeldJointWithLocalAnchors(
        SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
        QVector2D localAnchorA, QVector2D localAnchorB,
        float linearHertz, float angularHertz, float dampingRatio) {
        if (!bodyA || !bodyB || bodyA == bodyB ||
            !b2Body_IsValid(bodyA->getId()) || !b2Body_IsValid(bodyB->getId())) return b2_nullJointId;
        if (b2StoreWorldId(b2Body_GetWorld(bodyA->getId())) != b2StoreWorldId(impl_->worldId) ||
            b2StoreWorldId(b2Body_GetWorld(bodyB->getId())) != b2StoreWorldId(impl_->worldId)) return b2_nullJointId;
        if (!std::isfinite(localAnchorA.x()) || !std::isfinite(localAnchorA.y()) ||
            !std::isfinite(localAnchorB.x()) || !std::isfinite(localAnchorB.y()) ||
            !std::isfinite(linearHertz) || !std::isfinite(angularHertz) ||
            !std::isfinite(dampingRatio)) return b2_nullJointId;

        b2WeldJointDef jointDef = b2DefaultWeldJointDef();
        jointDef.bodyIdA = bodyA->getId();
        jointDef.bodyIdB = bodyB->getId();
        jointDef.localAnchorA = {localAnchorA.x(), localAnchorA.y()};
        jointDef.localAnchorB = {localAnchorB.x(), localAnchorB.y()};
        jointDef.referenceAngle = bodyB->angle() - bodyA->angle();
        jointDef.linearHertz = std::clamp(linearHertz, 0.0f, 120.0f);
        jointDef.angularHertz = std::clamp(angularHertz, 0.0f, 120.0f);
        jointDef.linearDampingRatio = std::clamp(dampingRatio, 0.0f, 10.0f);
        jointDef.angularDampingRatio = jointDef.linearDampingRatio;

        const b2JointId jointId = b2CreateWeldJoint(impl_->worldId, &jointDef);
        if (!B2_IS_NULL(jointId)) impl_->joints.push_back(jointId);
        return jointId;
    }

    void Physics2D::clear() {
        clearJoints();
        impl_->contactEvents.clear();
        for (const auto& body : impl_->bodies) {
            if (!body) continue;
            if (b2Body_IsValid(body->bodyId)) {
                b2Body_SetUserData(body->bodyId, nullptr);
            }
            body->bodyId = b2_nullBodyId;
        }
        impl_->floorBody.reset();
        impl_->mouseAnchorBody = b2_nullBodyId;
        impl_->bodies.clear();
        if (b2World_IsValid(impl_->worldId)) {
            b2DestroyWorld(impl_->worldId);
        }
        b2WorldDef worldDef = b2DefaultWorldDef();
        worldDef.gravity = impl_->gravity;
        impl_->worldId = b2CreateWorld(&worldDef);
    }

    std::vector<SharedPtr<RigidBody2D>> Physics2D::getBodies() const {
        return impl_->bodies.toStdVector();
    }

    std::span<const SharedPtr<RigidBody2D>>
    Physics2D::getBodiesView() const noexcept {
        return {impl_->bodies.data(), impl_->bodies.size()};
    }

    SharedPtr<RigidBody2D> Physics2D::findLayerBody(
        LayerID owner, int cloneIndex) const {
        for (const auto& body : impl_->bodies) {
            if (body && body->ownerLayerId == owner &&
                body->cloneIndex == cloneIndex) {
                return body;
            }
        }
        return nullptr;
    }

    SharedPtr<RigidBody2D> Physics2D::findFirstRenderableLayerBody(
        LayerID owner) const {
        for (const auto& body : impl_->bodies) {
            if (body && body->ownerLayerId == owner && body->cloneIndex >= -1) {
                return body;
            }
        }
        return nullptr;
    }

    std::size_t Physics2D::bodyCount() const noexcept {
        return impl_->bodies.size();
    }

    const SharedPtr<RigidBody2D>& Physics2D::bodyAt(
        const std::size_t index) const noexcept {
        static const SharedPtr<RigidBody2D> empty;
        return index < impl_->bodies.size() ? impl_->bodies[index] : empty;
    }

    bool Physics2D::hasBodies() const {
        for (const auto& body : impl_->bodies) {
            if (body) return true;
        }
        return false;
    }

}
