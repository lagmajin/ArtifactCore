module;
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <box2d/box2d.h>
#include <QVector2D>
#include <QVector3D>
#include <QMatrix4x4>
#include "../../Define/DllExportMacro.hpp"

export module Physics2D;

import Memory.SharedPtr;
import Utils.Id;
import Core.ArtifactArray;

export namespace ArtifactCore {

    enum class PhysicsContactPhase : std::uint8_t {
        Begin,
        End,
        Hit
    };

    // A copied, layer-addressable view of Box2D's transient contact buffers.
    // A nil layer ID denotes a static world shape such as the composition floor.
    struct PhysicsContactEvent {
        PhysicsContactPhase phase = PhysicsContactPhase::Begin;
        LayerID firstLayerId;
        LayerID secondLayerId;
        QVector2D point;
        QVector2D normal;
        float approachSpeed = 0.0f;
    };

    // ─────────────────────────────────────────────────────────
    // RigidBody2D
    // Box2D v3のb2BodyIdをラップし、状態同期と制御をまとめる薄い本体
    // ─────────────────────────────────────────────────────────
    class RigidBody2D {
    public:
        enum class Type {
            Static,
            Kinematic,
            Dynamic
        };

        b2BodyId bodyId{};
        int cloneIndex = -1; // Clonerの何番目のクローンとリンクしているか
        LayerID ownerLayerId; // composition world 内での所有レイヤー
        static constexpr int MaximumPolygonColliderVertices = 8;
        // Reserved negative clone indices identify bounded fracture shard
        // bodies. Ordinary layer bodies remain -1 and joint proxies remain -2.
        static constexpr int FractureShardCloneIndexBase = -1000000;
        static constexpr int MaximumFractureShardBodies = 256;
        static constexpr bool isFractureShardCloneIndex(int index) noexcept {
            return index <= FractureShardCloneIndexBase &&
                   index > FractureShardCloneIndexBase -
                               MaximumFractureShardBodies;
        }

        int polygonColliderVertexCount() const {
            return polygonColliderVertexCount_;
        }

        QVector2D polygonColliderVertexAt(int index) const {
            if (index < 0 || index >= polygonColliderVertexCount_) return {};
            return polygonColliderVertices_[static_cast<std::size_t>(index)];
        }

        void setPolygonColliderVertices(const b2Vec2* vertices, int count) {
            polygonColliderVertexCount_ = 0;
            if (!vertices || count < 3) return;
            polygonColliderVertexCount_ = std::min(
                count, MaximumPolygonColliderVertices);
            for (int index = 0; index < polygonColliderVertexCount_; ++index) {
                polygonColliderVertices_[static_cast<std::size_t>(index)] =
                    QVector2D(vertices[index].x, vertices[index].y);
            }
        }

        QVector2D worldToLocalPoint(QVector2D point) const {
            if (!b2Body_IsValid(bodyId)) return {};
            const auto local = b2Body_GetLocalPoint(bodyId, {point.x(), point.y()});
            return {local.x, local.y};
        }
        
        QVector2D position() const {
            if (!b2Body_IsValid(bodyId)) return {0,0};
            b2Vec2 pos = b2Body_GetPosition(bodyId);
            return {pos.x, pos.y};
        }
        
        float angle() const {
            if (!b2Body_IsValid(bodyId)) return 0.0f;
            // Box2D v3 uses b2Rot for rotation, we can get angle by getting rotation
            // Actually b2Body_GetRotation exists, let's use it
            b2Rot rot = b2Body_GetRotation(bodyId);
            return std::atan2(rot.s, rot.c); 
        }

        QVector2D linearVelocity() const {
            if (!b2Body_IsValid(bodyId)) return {0, 0};
            b2Vec2 vel = b2Body_GetLinearVelocity(bodyId);
            return {vel.x, vel.y};
        }

        float angularVelocity() const {
            if (!b2Body_IsValid(bodyId)) return 0.0f;
            return b2Body_GetAngularVelocity(bodyId);
        }

        Type type() const {
            if (!b2Body_IsValid(bodyId)) return Type::Static;
            switch (b2Body_GetType(bodyId)) {
            case b2_staticBody: return Type::Static;
            case b2_kinematicBody: return Type::Kinematic;
            case b2_dynamicBody: return Type::Dynamic;
            default: return Type::Static;
            }
        }

        float mass() const {
            return b2Body_IsValid(bodyId) ? b2Body_GetMass(bodyId) : 0.0f;
        }

        void setMassAndInertia(float mass, float inertiaScale = 1.0f) {
            if (!b2Body_IsValid(bodyId) ||
                b2Body_GetType(bodyId) != b2_dynamicBody ||
                !std::isfinite(mass) || !std::isfinite(inertiaScale)) {
                return;
            }
            b2MassData massData = b2Body_GetMassData(bodyId);
            if (!std::isfinite(massData.mass) || massData.mass <= 0.0f ||
                !std::isfinite(massData.rotationalInertia)) {
                return;
            }
            const float targetMass = std::clamp(mass, 0.001f, 1000000.0f);
            const float safeInertiaScale =
                std::clamp(inertiaScale, 0.01f, 10.0f);
            massData.rotationalInertia = std::max(
                0.000001f,
                massData.rotationalInertia * (targetMass / massData.mass) *
                    safeInertiaScale);
            massData.mass = targetMass;
            b2Body_SetMassData(bodyId, massData);
        }

        void setType(Type type) {
            if (!b2Body_IsValid(bodyId)) return;
            const b2BodyType nativeType = type == Type::Static ? b2_staticBody :
                (type == Type::Kinematic ? b2_kinematicBody : b2_dynamicBody);
            b2Body_SetType(bodyId, nativeType);
        }

        void applyForce(const QVector2D& force, const QVector2D& point) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_ApplyForce(bodyId, b2Vec2{force.x(), force.y()}, b2Vec2{point.x(), point.y()}, true);
            }
        }

        void applyImpulse(const QVector2D& impulse, const QVector2D& point) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_ApplyLinearImpulse(bodyId, b2Vec2{impulse.x(), impulse.y()}, b2Vec2{point.x(), point.y()}, true);
            }
        }

        void applyTorque(float torque) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_ApplyTorque(bodyId, torque, true);
            }
        }

        void setTransform(const QVector2D& pos, float angle) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetTransform(bodyId, b2Vec2{pos.x(), pos.y()}, b2MakeRot(angle));
            }
        }

        void setLinearDamping(float damping) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetLinearDamping(bodyId, damping);
            }
        }

        void setAngularDamping(float damping) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetAngularDamping(bodyId, damping);
            }
        }

        void setGravityScale(float scale) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetGravityScale(bodyId, scale);
            }
        }

        void setLinearVelocity(const QVector2D& vel) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetLinearVelocity(bodyId, b2Vec2{vel.x(), vel.y()});
            }
        }

        void setAngularVelocity(float vel) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetAngularVelocity(bodyId, vel);
            }
        }

        void setAwake(bool awake) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetAwake(bodyId, awake);
            }
        }

        void enableSleep(bool enabled) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_EnableSleep(bodyId, enabled);
            }
        }

        void setSleepThreshold(float threshold) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetSleepThreshold(bodyId, std::max(0.0f, threshold));
            }
        }

        void setContinuousCollision(bool enabled) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetBullet(bodyId, enabled);
            }
        }

        void simplifyCollisionMesh() {
            if (!b2Body_IsValid(bodyId) || collisionMeshSimplified_) return;
            const int shapeCount = b2Body_GetShapeCount(bodyId);
            if (shapeCount <= 0) return;
            ArtifactArray<b2ShapeId> shapes;
            shapes.resize(static_cast<std::size_t>(shapeCount));
            const int count = b2Body_GetShapes(bodyId, shapes.data(), shapeCount);
            for (int i = 0; i < count; ++i) {
                if (!b2Shape_IsValid(shapes[static_cast<std::size_t>(i)]) ||
                    b2Shape_GetType(shapes[static_cast<std::size_t>(i)]) != b2_polygonShape) {
                    continue;
                }
                const b2Polygon polygon = b2Shape_GetPolygon(shapes[static_cast<std::size_t>(i)]);
                if (polygon.count < 3) continue;
                float minX = polygon.vertices[0].x;
                float maxX = minX;
                float minY = polygon.vertices[0].y;
                float maxY = minY;
                for (int v = 1; v < polygon.count; ++v) {
                    minX = std::min(minX, polygon.vertices[v].x);
                    maxX = std::max(maxX, polygon.vertices[v].x);
                    minY = std::min(minY, polygon.vertices[v].y);
                    maxY = std::max(maxY, polygon.vertices[v].y);
                }
                const b2SurfaceMaterial material = b2Shape_GetSurfaceMaterial(shapes[static_cast<std::size_t>(i)]);
                const float density = b2Shape_GetDensity(shapes[static_cast<std::size_t>(i)]);
                collisionPolygonBackups_.push_back({polygon, material, density});
                b2ShapeDef shapeDef = b2DefaultShapeDef();
                shapeDef.density = density;
                shapeDef.material = material;
                shapeDef.filter = currentCollisionFilter();
                b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
                const b2Polygon box = b2MakeOffsetBox(
                    std::max(0.001f, (maxX - minX) * 0.5f),
                    std::max(0.001f, (maxY - minY) * 0.5f),
                    b2Vec2{(minX + maxX) * 0.5f, (minY + maxY) * 0.5f},
                    b2MakeRot(0.0f));
                if (collisionPolygonBackups_.size() == 1) {
                    setPolygonColliderVertices(box.vertices, box.count);
                } else {
                    polygonColliderVertexCount_ = 0;
                }
                b2CreatePolygonShape(bodyId, &shapeDef, &box);
            }
            collisionMeshSimplified_ = true;
            b2Body_ApplyMassFromShapes(bodyId);
        }

        void restoreCollisionMesh() {
            if (!b2Body_IsValid(bodyId) || !collisionMeshSimplified_) return;
            const int shapeCount = b2Body_GetShapeCount(bodyId);
            ArtifactArray<b2ShapeId> shapes;
            if (shapeCount > 0) {
                shapes.resize(static_cast<std::size_t>(shapeCount));
            }
            const int count = shapeCount > 0 ? b2Body_GetShapes(bodyId, shapes.data(), shapeCount) : 0;
            for (int i = 0; i < count; ++i) {
                const auto shape = shapes[static_cast<std::size_t>(i)];
                if (b2Shape_IsValid(shape) && b2Shape_GetType(shape) == b2_polygonShape) {
                    b2DestroyShape(shape, false);
                }
            }
            for (const auto& backup : collisionPolygonBackups_) {
                b2ShapeDef shapeDef = b2DefaultShapeDef();
                shapeDef.density = backup.density;
                shapeDef.material = backup.material;
                shapeDef.filter = currentCollisionFilter();
                b2CreatePolygonShape(bodyId, &shapeDef, &backup.polygon);
            }
            if (collisionPolygonBackups_.size() == 1) {
                const auto& polygon = collisionPolygonBackups_.front().polygon;
                setPolygonColliderVertices(polygon.vertices, polygon.count);
            } else {
                polygonColliderVertexCount_ = 0;
            }
            collisionPolygonBackups_.clear();
            collisionMeshSimplified_ = false;
            b2Body_ApplyMassFromShapes(bodyId);
        }

        void setFixedRotation(bool fixed) {
            if (b2Body_IsValid(bodyId)) {
                b2Body_SetFixedRotation(bodyId, fixed);
            }
        }

        void setCollisionFilter(std::uint64_t categoryBits,
                                std::uint64_t maskBits) {
            collisionCategoryBits_ = categoryBits;
            collisionMaskBits_ = maskBits;
            if (!b2Body_IsValid(bodyId)) return;
            const int shapeCount = b2Body_GetShapeCount(bodyId);
            if (shapeCount <= 0) return;
            // This is a cold settings path. Box2D exposes shape IDs as a
            // caller-owned contiguous buffer, so size it to the body's
            // bounded collider count and update every fixture consistently.
            ArtifactArray<b2ShapeId> shapes;
            shapes.resize(static_cast<std::size_t>(shapeCount));
            const int count = b2Body_GetShapes(
                bodyId, shapes.data(), shapeCount);
            const b2Filter filter = currentCollisionFilter();
            for (int index = 0; index < count; ++index) {
                const b2ShapeId shape =
                    shapes[static_cast<std::size_t>(index)];
                if (b2Shape_IsValid(shape)) {
                    b2Shape_SetFilter(shape, filter);
                }
            }
        }

        void addBoxCollider(float width, float height, float density = 1.0f) {
            if (!b2Body_IsValid(bodyId)) return;
            b2Polygon box = b2MakeBox(width * 0.5f, height * 0.5f);
            b2ShapeDef shapeDef = b2DefaultShapeDef();
            shapeDef.density = density;
            shapeDef.filter = currentCollisionFilter();
            b2CreatePolygonShape(bodyId, &shapeDef, &box);
        }

        void addCircleCollider(float radius, float density = 1.0f) {
            if (!b2Body_IsValid(bodyId)) return;
            b2Circle circle = { {0.0f, 0.0f}, radius };
            b2ShapeDef shapeDef = b2DefaultShapeDef();
            shapeDef.density = density;
            shapeDef.filter = currentCollisionFilter();
            b2CreateCircleShape(bodyId, &shapeDef, &circle);
        }

        b2BodyId getId() const { return bodyId; }

    private:
        b2Filter currentCollisionFilter() const {
            b2Filter filter = b2DefaultShapeDef().filter;
            filter.categoryBits = collisionCategoryBits_;
            filter.maskBits = collisionMaskBits_;
            return filter;
        }

        struct CollisionPolygonBackup {
            b2Polygon polygon;
            b2SurfaceMaterial material;
            float density = 0.0f;
        };
        bool collisionMeshSimplified_ = false;
        std::uint64_t collisionCategoryBits_ = 1;
        std::uint64_t collisionMaskBits_ = ~std::uint64_t{0};
        std::vector<CollisionPolygonBackup> collisionPolygonBackups_;
        std::array<QVector2D, MaximumPolygonColliderVertices>
            polygonColliderVertices_{};
        int polygonColliderVertexCount_ = 0;
    };

    // Box2D ids are runtime handles and must not be used as cache identity.
    // These records capture only state that can be restored while the world
    // topology remains unchanged.
    struct RigidBodySnapshot2D {
        std::size_t bodyIndex = 0;
        LayerID ownerLayerId;
        int cloneIndex = -1;
        QVector2D position;
        float angle = 0.0f;
        QVector2D linearVelocity;
        float angularVelocity = 0.0f;
        RigidBody2D::Type type = RigidBody2D::Type::Static;
        bool awake = true;
    };

    struct Physics2DSnapshot {
        QVector2D gravity{0.0f, 9.8f};
        std::vector<RigidBodySnapshot2D> bodies;
    };

    // Authored controls for a layer-owned joint. Values are applied in place
    // so animated controls do not destroy and recreate the constraint.
    struct Physics2DJointSettings {
        int type = 0;
        bool collideConnected = false;
        float length = 0.0f;
        float springHertz = 5.0f;
        float dampingRatio = 0.7f;
        bool springEnabled = false;
        float springTargetAngleDegrees = 0.0f;
        bool angleLimitEnabled = false;
        float lowerAngleDegrees = -45.0f;
        float upperAngleDegrees = 45.0f;
        bool linearLimitEnabled = false;
        float lowerTranslation = -100.0f;
        float upperTranslation = 100.0f;
        bool motorEnabled = false;
        float motorSpeed = 0.0f;
        float motorForce = 100.0f;
    };

    // ─────────────────────────────────────────────────────────
    // Physics2DWorld
    // Box2D v3のb2WorldIdを管理し、シミュレーションを進める
    // ─────────────────────────────────────────────────────────
    class LIBRARY_DLL_API Physics2D {
    private:
        class Impl;
        Impl* impl_;

    public:
        Physics2D();
        ~Physics2D();

        // 重力の設定
        void setGravity(float gx, float gy);
        
        // シミュレーションを1ステップ進める (deltaTime = 1.0f/60.0f など)
        void step(float deltaTime, int subStepCount = 4);
        std::vector<PhysicsContactEvent> takeContactEvents();

        Physics2DSnapshot snapshot() const;
        // Read-only internal view; iterate synchronously without body mutation.
        std::span<const SharedPtr<RigidBody2D>> getBodiesView() const noexcept;
        bool canRestoreSnapshot(const Physics2DSnapshot& snapshot) const;
        bool restoreSnapshot(const Physics2DSnapshot& snapshot);

        // 床(スタティックな壁)の追加
        void addStaticBox(float x, float y, float width, float height, float friction = 0.3f);

        // レイヤー物理用の再利用可能な床 collider。既存の床を置き換える。
        void setStaticFloor(float topY, float width, float thickness = 20.0f,
                            float friction = 0.3f);

        // スタティックな円の追加
        void addStaticCircle(float x, float y, float radius, float friction = 0.3f);

        // ジョイント用の静的アンカー(プロキシ)追加
        SharedPtr<RigidBody2D> addStaticAnchor(float x, float y, float radius = 8.0f);

        // 動的な四角形(クローン等)の追加
        SharedPtr<RigidBody2D> addDynamicBox(float x, float y, float width, float height, float density = 1.0f, float friction = 0.3f, float restitution = 0.5f);
        
        // 動的な円の追加
        SharedPtr<RigidBody2D> addDynamicCircle(float x, float y, float radius, float density = 1.0f, float friction = 0.3f, float restitution = 0.5f);

        // 複雑な形状(ポリゴン)の追加
        SharedPtr<RigidBody2D> addPolygonBody(float x, float y, const std::vector<QVector2D>& vertices, bool isDynamic = true, float density = 1.0f, float friction = 0.3f, float restitution = 0.5f);

        // 生成済みのボディを取り除く
        void removeBody(const SharedPtr<RigidBody2D>& body);

        // ジョイントの追加
        b2JointId addDistanceJoint(SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB, float length, float damping = 0.5f, float stiffness = 1.0f,
            bool spring = false, bool rope = false, QVector2D localAnchorA = {}, QVector2D localAnchorB = {});
        b2JointId addRevoluteJoint(SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
                                   QVector2D anchor, bool enableAngleLimit = false,
                                   float lowerAngleDegrees = 0.0f,
                                   float upperAngleDegrees = 0.0f,
                                   bool enableMotor = false,
                                   float motorSpeedDegreesPerSecond = 0.0f,
                                   float maxMotorTorque = 0.0f);
        b2JointId addRevoluteJointWithLocalAnchors(
            SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
            QVector2D localAnchorA, QVector2D localAnchorB,
            bool enableAngleLimit, float lowerAngleDegrees,
            float upperAngleDegrees, bool enableMotor,
            float motorSpeedDegreesPerSecond, float maxMotorTorque);
        b2JointId addPrismaticJoint(SharedPtr<RigidBody2D> bodyA,
                                    SharedPtr<RigidBody2D> bodyB,
                                    QVector2D anchor, QVector2D axis,
                                    bool enableLimit, float lowerLimit,
                                    float upperLimit, bool enableMotor,
                                    float motorSpeed, float maxMotorForce);
        b2JointId addPrismaticJointWithLocalAnchors(
            SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
            QVector2D localAnchorA, QVector2D localAnchorB, QVector2D axis,
            bool enableLimit, float lowerLimit, float upperLimit,
            bool enableMotor, float motorSpeed, float maxMotorForce);
        b2JointId addWheelJointWithLocalAnchors(
            SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
            QVector2D localAnchorA, QVector2D localAnchorB, QVector2D axis,
            bool enableSpring, float springHertz, float dampingRatio,
            bool enableLimit, float lowerLimit, float upperLimit,
            bool enableMotor, float motorSpeedDegreesPerSecond,
            float maxMotorTorque);
        b2JointId addWeldJointWithLocalAnchors(
            SharedPtr<RigidBody2D> bodyA, SharedPtr<RigidBody2D> bodyB,
            QVector2D localAnchorA, QVector2D localAnchorB,
            float linearHertz, float angularHertz, float dampingRatio);

        // 生成済みのジョイントを取り除く / 全破棄
        void removeJoint(b2JointId jointId);
        void clearJoints();
        // One component-owned joint per layer; unrelated joints stay alive.
        void setLayerJoint(LayerID owner, b2JointId jointId);
        void setLayerJoint(LayerID owner, b2JointId jointId, int type);
        bool hasLayerJoint(LayerID owner) const;
        void removeLayerJoint(LayerID owner);
        bool updateLayerJointSettings(
            LayerID owner, const Physics2DJointSettings& settings);
        float layerJointForce(LayerID owner) const;
        float layerJointTorque(LayerID owner) const;

        // Runtime-only cursor constraint. This is deliberately separate from
        // component-owned joints so it cannot replace or break a saved joint.
        bool startMouseDrag(LayerID owner, SharedPtr<RigidBody2D> body,
                            QVector2D target, float hertz, float dampingRatio,
                            float maxForce);
        bool updateMouseDrag(LayerID owner, QVector2D target);
        void endMouseDrag(LayerID owner);
        bool hasMouseDrag(LayerID owner) const;

        // 登録されている全ジョイントを取得
        const std::vector<b2JointId>& getJoints() const;

        // 状態のリセット
        void clear();

        // 登録されている全ボディを取得
        std::vector<SharedPtr<RigidBody2D>> getBodies() const;

        // Look up one owned body without allocating the getBodies() copy.
        SharedPtr<RigidBody2D> findLayerBody(LayerID owner,
                                             int cloneIndex) const;
        // Return the first non-proxy body for a layer in storage order. The
        // result remains valid until the world removes or replaces that body.
        SharedPtr<RigidBody2D> findFirstRenderableLayerBody(
            LayerID owner) const;

        // Allocation-free indexed access for fixed-step synchronization.
        std::size_t bodyCount() const noexcept;
        const SharedPtr<RigidBody2D>& bodyAt(std::size_t index) const noexcept;

        // PERF: getBodies() は全コピー (alloc + refcount) のため、空判定専用の
        // 軽量クエリ。tick 毎の step/評価スキップ判定に使う。
        bool hasBodies() const;
    };

}
