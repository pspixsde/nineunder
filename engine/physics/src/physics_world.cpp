#include "nu/physics/physics_world.hpp"

#include "layers.hpp"
#include "nu/core/log.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace nu {

// Defined in character_controller.cpp
void registerPhysicsSystemForCharacter(JPH::PhysicsSystem* system, JPH::TempAllocator* allocator);

class CollisionMesh {
public:
    explicit CollisionMesh(JPH::ShapeRefC s) : shape(std::move(s)) {}
    JPH::ShapeRefC shape;
};

class DebrisShape {
public:
    explicit DebrisShape(JPH::ShapeRefC s) : shape(std::move(s)) {}
    JPH::ShapeRefC shape;
};

namespace {

static void joltTrace(const char* fmt, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    NU_LOG_TRACE("[Jolt] {}", buffer);
}

#ifdef JPH_ENABLE_ASSERTS
static bool joltAssert(const char* expr, const char* msg, const char* file, uint32_t line) {
    NU_LOG_ERROR("Jolt assert: {} {} ({}:{})", expr, msg ? msg : "", file, line);
    return true;
}
#endif

} // namespace

namespace {

/// Loose pieces pass through what the application's filter rejects (invisible walls).
class DebrisContacts final : public JPH::ContactListener {
public:
    RayBodyFilter filter;

    JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg,
                                          const JPH::CollideShapeResult&) override {
        for (const JPH::Body* body : {&a, &b}) {
            if (body->GetObjectLayer() != kDebrisLayer && filter && !filter(body->GetUserData())) {
                return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
            }
        }
        return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
    }
};

/// Rays find everything but loose pieces.
class NoDebris final : public JPH::ObjectLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer != kDebrisLayer; }
};

} // namespace

struct PhysicsWorld::Impl {
    DebrisContacts debrisContacts;
    bool debrisMoving = true;
    JPH::TempAllocatorImpl* tempAllocator = nullptr;
    JPH::JobSystemThreadPool* jobSystem = nullptr;
    JPH::PhysicsSystem physicsSystem;
    JPH::BodyInterface* bodyInterface = nullptr;
    bool registered = false;

    struct BodyRecord {
        JPH::BodyID id;
        bool alive = false;
    };
    std::vector<BodyRecord> bodies;
};

PhysicsWorld::PhysicsWorld() : impl_(std::make_unique<Impl>()) {}

PhysicsWorld::~PhysicsWorld() {
    shutdown();
}

void PhysicsWorld::init() {
    if (!impl_->registered) {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        JPH::Trace = joltTrace;
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = joltAssert;
#endif
        impl_->registered = true;
    }

    impl_->tempAllocator = new JPH::TempAllocatorImpl(32 * 1024 * 1024);
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency() - 1);
    impl_->jobSystem = new JPH::JobSystemThreadPool(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);

    constexpr JPH::uint cMaxBodies = 4096;
    constexpr JPH::uint cNumBodyMutexes = 0;
    constexpr JPH::uint cMaxBodyPairs = 65536;
    constexpr JPH::uint cMaxContactConstraints = 10240;

    // One broadphase layer; the object layers are in layers.hpp.
    class BPLayerInterface final : public JPH::BroadPhaseLayerInterface {
    public:
        JPH::uint GetNumBroadPhaseLayers() const override { return 1; }
        JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer) const override {
            return JPH::BroadPhaseLayer(0);
        }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
        const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Default"; }
#endif
    };

    class ObjectVsBP final : public JPH::ObjectVsBroadPhaseLayerFilter {
    public:
        bool ShouldCollide(JPH::ObjectLayer, JPH::BroadPhaseLayer) const override { return true; }
    };

    class ObjectLayerPair final : public JPH::ObjectLayerPairFilter {
    public:
        bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
            const auto pair = [&](JPH::ObjectLayer x, JPH::ObjectLayer y) { return (a == x && b == y) || (a == y && b == x); };
            return pair(kSolidLayer, kSolidLayer) || pair(kSolidLayer, kCharacterLayer) || pair(kDebrisLayer, kSolidLayer) ||
                   pair(kDebrisLayer, kQueryLayer) || pair(kDebrisLayer, kDebrisLayer);
        }
    };

    static BPLayerInterface bpLayers;
    static ObjectVsBP objVsBp;
    static ObjectLayerPair objPair;

    impl_->physicsSystem.Init(cMaxBodies, cNumBodyMutexes, cMaxBodyPairs, cMaxContactConstraints, bpLayers, objVsBp,
                              objPair);
    impl_->physicsSystem.SetGravity(JPH::Vec3(0, -18.0f, 0));
    impl_->physicsSystem.SetContactListener(&impl_->debrisContacts);
    JPH::PhysicsSettings tuned = impl_->physicsSystem.GetPhysicsSettings();
    tuned.mPenetrationSlop = 0.004f; // thin bars would sink half their width into the ground
    impl_->physicsSystem.SetPhysicsSettings(tuned);
    impl_->bodyInterface = &impl_->physicsSystem.GetBodyInterface();
    registerPhysicsSystemForCharacter(&impl_->physicsSystem, impl_->tempAllocator);

    NU_LOG_INFO("Jolt physics initialized ({} job threads)", threads);
}

void PhysicsWorld::shutdown() {
    if (!impl_) {
        return;
    }
    registerPhysicsSystemForCharacter(nullptr, nullptr);
    if (impl_->bodyInterface) {
        for (auto& b : impl_->bodies) {
            if (b.alive) {
                impl_->bodyInterface->RemoveBody(b.id);
                impl_->bodyInterface->DestroyBody(b.id);
                b.alive = false;
            }
        }
        impl_->bodies.clear();
    }
    delete impl_->jobSystem;
    impl_->jobSystem = nullptr;
    delete impl_->tempAllocator;
    impl_->tempAllocator = nullptr;
    impl_->bodyInterface = nullptr;
}

void PhysicsWorld::update(float dt) {
    if (!impl_->tempAllocator || !impl_->debrisMoving) { // characters move themselves: only debris needs the step
        return;
    }
    impl_->physicsSystem.Update(dt, 1, impl_->tempAllocator, impl_->jobSystem);
}

PhysicsBodyId PhysicsWorld::addBox(const Vec3& halfExtents, const Vec3& position, bool staticBody) {
    return addBox(halfExtents, position, Quat{1.0f, 0.0f, 0.0f, 0.0f}, staticBody);
}

PhysicsBodyId PhysicsWorld::addBox(const Vec3& halfExtents, const Vec3& position, const Quat& rotation,
                                   bool staticBody) {
    JPH::BoxShapeSettings shapeSettings(JPH::Vec3(halfExtents.x, halfExtents.y, halfExtents.z));
    shapeSettings.SetEmbedded();
    JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
    JPH::ShapeRefC shape = shapeResult.Get();

    JPH::BodyCreationSettings settings(
        shape, JPH::RVec3(position.x, position.y, position.z),
        JPH::Quat(rotation.x, rotation.y, rotation.z, rotation.w).Normalized(),
        staticBody ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic, 0);
    JPH::Body* body = impl_->bodyInterface->CreateBody(settings);
    impl_->bodyInterface->AddBody(body->GetID(), JPH::EActivation::DontActivate);

    PhysicsBodyId id{};
    id.index = static_cast<uint32_t>(impl_->bodies.size());
    id.valid = true;
    impl_->bodies.push_back({body->GetID(), true});
    return id;
}

PhysicsBodyId PhysicsWorld::addCylinder(float halfHeight, float radius, const Vec3& position) {
    JPH::CylinderShapeSettings shapeSettings(halfHeight, radius, std::min(0.05f, radius * 0.5f));
    shapeSettings.SetEmbedded();
    JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
    if (shapeResult.HasError()) {
        NU_LOG_ERROR("PhysicsWorld::addCylinder failed: {}", shapeResult.GetError().c_str());
        return {};
    }
    JPH::BodyCreationSettings settings(shapeResult.Get(), JPH::RVec3(position.x, position.y, position.z),
                                       JPH::Quat::sIdentity(), JPH::EMotionType::Static, 0);
    JPH::Body* body = impl_->bodyInterface->CreateBody(settings);
    impl_->bodyInterface->AddBody(body->GetID(), JPH::EActivation::DontActivate);

    PhysicsBodyId id{};
    id.index = static_cast<uint32_t>(impl_->bodies.size());
    id.valid = true;
    impl_->bodies.push_back({body->GetID(), true});
    return id;
}

void PhysicsWorld::removeBody(PhysicsBodyId& id) {
    if (id.valid && impl_->bodyInterface && id.index < impl_->bodies.size() && impl_->bodies[id.index].alive) {
        impl_->bodyInterface->RemoveBody(impl_->bodies[id.index].id);
        impl_->bodyInterface->DestroyBody(impl_->bodies[id.index].id);
        impl_->bodies[id.index].alive = false;
    }
    id = {};
}

PhysicsBodyId PhysicsWorld::addPlane(const Vec3& position, float size) {
    return addBox(Vec3{size * 0.5f, 0.25f, size * 0.5f}, position - Vec3{0.0f, 0.25f, 0.0f}, true);
}

CollisionMeshPtr PhysicsWorld::buildMesh(const std::vector<Vec3>& vertices, const std::vector<uint32_t>& indices) {
    if (vertices.empty() || indices.size() < 3) {
        return nullptr;
    }
    JPH::VertexList verts;
    verts.reserve(vertices.size());
    for (const Vec3& v : vertices) {
        verts.push_back(JPH::Float3(v.x, v.y, v.z));
    }
    JPH::IndexedTriangleList tris;
    tris.reserve(indices.size() / 3);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        tris.push_back(JPH::IndexedTriangle(indices[i], indices[i + 1], indices[i + 2]));
    }
    JPH::MeshShapeSettings shapeSettings(std::move(verts), std::move(tris));
    shapeSettings.mBuildQuality = JPH::MeshShapeSettings::EBuildQuality::FavorBuildSpeed; // few rays, many triangles
    shapeSettings.SetEmbedded();
    JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
    if (shapeResult.HasError()) {
        NU_LOG_WARN("Physics mesh not built: {}", shapeResult.GetError().c_str());
        return nullptr;
    }
    return std::make_shared<const CollisionMesh>(shapeResult.Get());
}

PhysicsBodyId PhysicsWorld::addMesh(const std::vector<Vec3>& vertices, const std::vector<uint32_t>& indices) {
    return addMesh(buildMesh(vertices, indices), Vec3{0.0f}, Quat{1.0f, 0.0f, 0.0f, 0.0f}, 1.0f);
}

PhysicsBodyId PhysicsWorld::addMesh(const CollisionMeshPtr& mesh, const Vec3& position, const Quat& rotation, float scale,
                                    bool solid) {
    if (!mesh || !impl_->bodyInterface) {
        return {};
    }
    JPH::ShapeRefC shape = mesh->shape;
    if (scale != 1.0f) {
        shape = new JPH::ScaledShape(shape, JPH::Vec3::sReplicate(scale));
    }
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z),
                                       JPH::Quat(rotation.x, rotation.y, rotation.z, rotation.w).Normalized(),
                                       JPH::EMotionType::Static, solid ? kSolidLayer : kQueryLayer);
    JPH::Body* body = impl_->bodyInterface->CreateBody(settings);
    if (body == nullptr) {
        return {};
    }
    impl_->bodyInterface->AddBody(body->GetID(), JPH::EActivation::DontActivate);
    PhysicsBodyId id{};
    id.index = static_cast<uint32_t>(impl_->bodies.size());
    id.valid = true;
    impl_->bodies.push_back({body->GetID(), true});
    return id;
}

DebrisShapePtr PhysicsWorld::buildDebris(const std::vector<std::vector<Vec3>>& parts) {
    JPH::StaticCompoundShapeSettings compound;
    compound.SetEmbedded();
    JPH::ShapeRefC only;
    int built = 0;
    for (const std::vector<Vec3>& points : parts) {
        JPH::Array<JPH::Vec3> hull;
        hull.reserve(points.size());
        for (const Vec3& p : points) {
            hull.push_back(JPH::Vec3(p.x, p.y, p.z));
        }
        JPH::ConvexHullShapeSettings settings(hull, 0.006f);
        settings.SetEmbedded();
        const JPH::ShapeSettings::ShapeResult result = settings.Create();
        if (result.HasError()) {
            continue; // flat, or a few points in a row
        }
        only = result.Get();
        compound.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), only);
        ++built;
    }
    if (built == 0) {
        return nullptr;
    }
    if (built == 1) {
        return std::make_shared<const DebrisShape>(only);
    }
    const JPH::ShapeSettings::ShapeResult result = compound.Create();
    if (result.HasError()) {
        NU_LOG_WARN("Debris shape not built: {}", result.GetError().c_str());
        return nullptr;
    }
    return std::make_shared<const DebrisShape>(result.Get());
}

PhysicsBodyId PhysicsWorld::addDebris(const DebrisShapePtr& shape, const Vec3& position, const Quat& rotation, float scale,
                                      const Vec3& velocity, const Vec3& spin) {
    if (!shape || !impl_->bodyInterface) {
        return {};
    }
    JPH::ShapeRefC scaled = shape->shape;
    if (scale != 1.0f) {
        scaled = new JPH::ScaledShape(scaled, JPH::Vec3::sReplicate(scale));
    }
    JPH::BodyCreationSettings settings(scaled, JPH::RVec3(position.x, position.y, position.z),
                                       JPH::Quat(rotation.x, rotation.y, rotation.z, rotation.w).Normalized(),
                                       JPH::EMotionType::Dynamic, kDebrisLayer);
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast; // a bar is thinner than its way in one step
    settings.mFriction = 0.55f;
    settings.mRestitution = 0.12f;
    settings.mAngularDamping = 0.25f;
    settings.mLinearVelocity = JPH::Vec3(velocity.x, velocity.y, velocity.z);
    settings.mAngularVelocity = JPH::Vec3(spin.x, spin.y, spin.z);
    JPH::Body* body = impl_->bodyInterface->CreateBody(settings);
    if (body == nullptr) {
        return {};
    }
    impl_->bodyInterface->AddBody(body->GetID(), JPH::EActivation::Activate);
    PhysicsBodyId id{};
    id.index = static_cast<uint32_t>(impl_->bodies.size());
    id.valid = true;
    impl_->bodies.push_back({body->GetID(), true});
    return id;
}

DebrisPose PhysicsWorld::debrisPose(PhysicsBodyId id) const {
    DebrisPose pose;
    if (!id.valid || id.index >= impl_->bodies.size() || !impl_->bodies[id.index].alive) {
        return pose;
    }
    const JPH::BodyID body = impl_->bodies[id.index].id;
    JPH::RVec3 p;
    JPH::Quat q;
    impl_->bodyInterface->GetPositionAndRotation(body, p, q);
    const JPH::Vec3 v = impl_->bodyInterface->GetLinearVelocity(body);
    pose.position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
    pose.rotation = Quat{q.GetW(), q.GetX(), q.GetY(), q.GetZ()};
    pose.velocity = {v.GetX(), v.GetY(), v.GetZ()};
    pose.awake = impl_->bodyInterface->IsActive(body);
    return pose;
}

void PhysicsWorld::setDebrisFilter(RayBodyFilter filter) {
    impl_->debrisContacts.filter = std::move(filter);
}

void PhysicsWorld::setDebrisMoving(bool moving) {
    impl_->debrisMoving = moving;
}

void PhysicsWorld::setUserData(PhysicsBodyId id, uint64_t userData) {
    if (!id.valid || !impl_->bodyInterface || id.index >= impl_->bodies.size() || !impl_->bodies[id.index].alive) {
        return;
    }
    impl_->bodyInterface->SetUserData(impl_->bodies[id.index].id, userData);
}

Vec3 PhysicsWorld::getBodyPosition(PhysicsBodyId id) const {
    if (!id.valid || id.index >= impl_->bodies.size() || !impl_->bodies[id.index].alive) {
        return {};
    }
    const JPH::RVec3 p = impl_->bodyInterface->GetCenterOfMassPosition(impl_->bodies[id.index].id);
    return {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
}

namespace {

/// Lets the ray through bodies whose user data the caller's filter rejects.
class UserDataBodyFilter final : public JPH::BodyFilter {
public:
    explicit UserDataBodyFilter(const RayBodyFilter& filter) : filter_(filter) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override { return !filter_ || filter_(body.GetUserData()); }

private:
    const RayBodyFilter& filter_;
};

} // namespace

std::optional<RayHit> PhysicsWorld::raycast(const Vec3& origin, const Vec3& dir, float maxDistance,
                                            const RayBodyFilter& filter) const {
    const float len = glm::length(dir);
    if (!impl_->registered || len < 1.0e-6f || maxDistance <= 0.0f) {
        return std::nullopt;
    }
    const Vec3 d = dir / len * maxDistance;
    const JPH::RRayCast ray{JPH::RVec3{origin.x, origin.y, origin.z}, JPH::Vec3{d.x, d.y, d.z}};
    const UserDataBodyFilter bodyFilter(filter);
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> closest;
    impl_->physicsSystem.GetNarrowPhaseQuery().CastRay(ray, JPH::RayCastSettings{}, closest, {}, NoDebris{}, bodyFilter);
    if (!closest.HadHit()) {
        return std::nullopt;
    }
    const JPH::RayCastResult& result = closest.mHit;
    const JPH::RVec3 p = ray.GetPointOnRay(result.mFraction);
    RayHit hit;
    hit.position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
    hit.distance = result.mFraction * maxDistance;
    JPH::BodyLockRead lock(impl_->physicsSystem.GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded()) {
        const JPH::Vec3 n = lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, p);
        hit.normal = {n.GetX(), n.GetY(), n.GetZ()};
        hit.userData = lock.GetBody().GetUserData();
    }
    return hit;
}

} // namespace nu
