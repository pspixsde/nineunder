#include "nu/physics/character_controller.hpp"

#include "layers.hpp"
#include "nu/core/log.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <memory>

namespace nu {
namespace {

constexpr float kStepUp = 0.4f;          // m: the highest step taken in stride
constexpr float kStepLeast = 0.02f;      // m forward onto it, at least
constexpr float kStepLook = 0.15f;       // m further on, where its top has to be flat
constexpr float kStepAcross = 0.2588190f; // cos 75 degrees: how squarely he has to meet it
constexpr float kTouch = 0.05f;           // m: nearer than this he stands on it
constexpr float kLeansOn = 0.1f;         // a contact whose normal points up this much carries weight
constexpr float kSqueezed = 0.01f;       // m he may rise in a tick with no foothold under him
constexpr float kSlideOff = 3.5f;        // m/s, off what is not a foothold

} // namespace

struct CharacterController::Impl {
    PhysicsWorld* world = nullptr;
    JPH::CharacterVirtual* character = nullptr;
    JPH::RefConst<JPH::Shape> standingShape;
    CharacterDesc desc{};
    Vec3 velocity{0.0f};
    float speedMul = 1.0f;
    std::unique_ptr<JPH::TempAllocator> scratch; ///< Its own, so that controllers can be updated on several threads at once.
    FootholdFilter foothold;
    VelocityFilter velocityFilter;

    [[nodiscard]] bool holds(const JPH::CharacterContact& contact) const { return !foothold || foothold(contact.mUserData); }
    [[nodiscard]] bool stands() const;
    void move(float dt, const JPH::Vec3& wanted, JPH::PhysicsSystem& system, JPH::TempAllocator& allocator);
    void climbStep(float dt, const JPH::Vec3& wanted, const JPH::RVec3& from, JPH::PhysicsSystem& system, JPH::TempAllocator& allocator);
    [[nodiscard]] JPH::Vec3 slideOff(JPH::PhysicsSystem& system) const;
};

struct SharedPhysics {
    JPH::PhysicsSystem* system = nullptr;
};

static SharedPhysics g_sharedPhysics;

void registerPhysicsSystemForCharacter(JPH::PhysicsSystem* system) {
    g_sharedPhysics.system = system;
}

bool CharacterController::Impl::stands() const {
    // By where the contact lies: Jolt may still list ground that he has left within the tick.
    const JPH::Real soles = character->GetPosition().GetY() - (std::max(0.05f, desc.halfHeight) + desc.radius);
    return std::any_of(character->GetActiveContacts().begin(), character->GetActiveContacts().end(), [&](const JPH::CharacterContact& c) {
        return c.mHadCollision && soles - c.mPosition.GetY() < kTouch && c.mSurfaceNormal.GetY() > kLeansOn && holds(c);
    });
}

/// One tick at `wanted`. Fast into the crease between two stones, he would be squeezed up it: then again, along the
/// ground, and if that is no better he stays where he is.
void CharacterController::Impl::move(float dt, const JPH::Vec3& wanted, JPH::PhysicsSystem& system, JPH::TempAllocator& allocator) {
    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mWalkStairsStepUp = JPH::Vec3::sZero(); // climbStep
    const auto broad = system.GetDefaultBroadPhaseLayerFilter(kCharacterLayer);
    const auto layers = system.GetDefaultLayerFilter(kCharacterLayer);
    const JPH::RVec3 from = character->GetPosition();
    const bool grounded = foothold && character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround && stands();
    JPH::Vec3 velocity = wanted;
    for (int attempt = 0;; ++attempt) {
        character->SetLinearVelocity(velocity);
        character->ExtendedUpdate(dt, system.GetGravity(), settings, broad, layers, {}, {}, allocator);
        climbStep(dt, velocity, from, system, allocator);
        if (!grounded || character->GetPosition().GetY() <= from.GetY() + kSqueezed || stands()) {
            return;
        }
        for (const JPH::CharacterContact& c : character->GetActiveContacts()) {
            if (c.mHadCollision && !holds(c)) {
                const JPH::Vec3 away = JPH::Vec3(c.mSurfaceNormal.GetX(), 0.0f, c.mSurfaceNormal.GetZ()).NormalizedOr(JPH::Vec3::sZero());
                velocity -= away * std::min(0.0f, velocity.Dot(away));
            }
        }
        character->SetPosition(from);
        character->RefreshContacts(broad, layers, {}, {}, allocator);
        if (attempt == 1) {
            character->SetLinearVelocity(JPH::Vec3::sZero());
            return;
        }
    }
}

/// Jolt's own stair walk (CharacterVirtual::ExtendedUpdate) asks only whether the top is flat, so an urn is as good as
/// a stair to it. This is the same walk, for footholds.
void CharacterController::Impl::climbStep(float dt, const JPH::Vec3& wanted, const JPH::RVec3& from, JPH::PhysicsSystem& system,
                                          JPH::TempAllocator& allocator) {
    const JPH::Vec3 step(wanted.GetX() * dt, 0.0f, wanted.GetZ() * dt);
    const float length = step.Length();
    if (length <= 0.0f) {
        return;
    }
    const JPH::Vec3 ahead = step / length;
    JPH::Vec3 moved(character->GetPosition() - from);
    moved.SetY(0.0f);
    const float achieved = std::max(0.0f, moved.Dot(ahead));
    if (achieved + 1.0e-4f >= length || !character->CanWalkStairs(wanted)) {
        return;
    }
    // Up the step he meets most squarely, so stairs taken at an angle work too.
    JPH::Vec3 way = ahead;
    float square = kStepAcross;
    bool any = false;
    for (const JPH::CharacterContact& c : character->GetActiveContacts()) {
        if (!c.mHadCollision || c.mWasDiscarded || !holds(c) || c.mSurfaceNormal.Dot(wanted - c.mLinearVelocity) >= 0.0f ||
            !character->IsSlopeTooSteep(c.mSurfaceNormal)) {
            continue;
        }
        any = true;
        const JPH::Vec3 into(-c.mSurfaceNormal.GetX(), 0.0f, -c.mSurfaceNormal.GetZ());
        const float flat = into.Length();
        if (flat > 1.0e-6f && into.Dot(ahead) / flat > square) {
            way = into / flat;
            square = way.Dot(ahead);
        }
    }
    if (!any) {
        return;
    }
    const auto broad = system.GetDefaultBroadPhaseLayerFilter(kCharacterLayer);
    const auto layers = system.GetDefaultLayerFilter(kCharacterLayer);
    const JPH::RVec3 before = character->GetPosition();
    if (!character->WalkStairs(dt, JPH::Vec3(0.0f, kStepUp, 0.0f), way * std::max(kStepLeast, length - achieved), way * kStepLook,
                               JPH::Vec3::sZero(), broad, layers, {}, {}, allocator)) {
        return;
    }
    for (const JPH::CharacterContact& c : character->GetActiveContacts()) {
        if (c.mHadCollision && !holds(c) && c.mSurfaceNormal.GetY() > kLeansOn) { // the step led onto something beside it
            character->SetPosition(before);
            character->RefreshContacts(broad, layers, {}, {}, allocator);
            return;
        }
    }
}

/// Nothing but what is no foothold under him: the way down from its middle.
JPH::Vec3 CharacterController::Impl::slideOff(JPH::PhysicsSystem& system) const {
    const JPH::CharacterContact* under = nullptr;
    for (const JPH::CharacterContact& c : character->GetActiveContacts()) {
        if (!c.mHadCollision || c.mSurfaceNormal.GetY() <= kLeansOn) {
            continue;
        }
        if (holds(c)) {
            return JPH::Vec3::sZero();
        }
        under = &c;
    }
    if (under == nullptr) {
        return JPH::Vec3::sZero();
    }
    JPH::BodyLockRead lock(system.GetBodyLockInterface(), under->mBodyB);
    if (!lock.Succeeded()) {
        return JPH::Vec3::sZero();
    }
    JPH::Vec3 out(character->GetPosition() - lock.GetBody().GetCenterOfMassPosition());
    out.SetY(0.0f);
    return out.NormalizedOr(JPH::Vec3::sAxisX()) * kSlideOff;
}

CharacterController::CharacterController() : impl_(std::make_unique<Impl>()) {}

CharacterController::~CharacterController() {
    shutdown();
}

void CharacterController::init(PhysicsWorld& world, const CharacterDesc& desc) {
    impl_->world = &world;
    impl_->desc = desc;

    if (!g_sharedPhysics.system) {
        NU_LOG_WARN("CharacterController: physics system not registered yet; using kinematic fallback");
    }

    const float capsuleHalf = std::max(0.05f, desc.halfHeight);
    impl_->standingShape = new JPH::CapsuleShape(capsuleHalf, desc.radius);

    if (g_sharedPhysics.system) {
        JPH::CharacterVirtualSettings settings;
        settings.mShape = impl_->standingShape;
        settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -desc.radius);
        settings.mMaxSlopeAngle = JPH::DegreesToRadians(50.0f);
        settings.mMass = 80.0f;

        impl_->scratch = std::make_unique<JPH::TempAllocatorImplWithMallocFallback>(256 * 1024);
        impl_->character = new JPH::CharacterVirtual(
            &settings, JPH::RVec3(desc.initialPosition.x, desc.initialPosition.y, desc.initialPosition.z),
            JPH::Quat::sIdentity(), 0, g_sharedPhysics.system);
    }

    NU_LOG_INFO("CharacterController ready at ({}, {}, {})", desc.initialPosition.x, desc.initialPosition.y,
                desc.initialPosition.z);
}

void CharacterController::shutdown() {
    if (impl_->character) {
        delete impl_->character;
        impl_->character = nullptr;
    }
    impl_->standingShape = nullptr;
    impl_->world = nullptr;
}

void CharacterController::update(float dt, const Vec3& wishDir, bool jump) {
    Vec3 dir = wishDir;
    const float len = glm::length(Vec2{dir.x, dir.z});
    if (len > 1.0f) {
        dir.x /= len;
        dir.z /= len;
    }

    const float speed = impl_->desc.moveSpeed * std::clamp(impl_->speedMul, 0.05f, 5.0f);

    if (impl_->character && g_sharedPhysics.system) {
        const JPH::Vec3 joltWish(dir.x, 0.0f, dir.z);
        JPH::Vec3 velocity = impl_->character->GetLinearVelocity();
        if (impl_->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround) {
            velocity = JPH::Vec3(joltWish.GetX() * speed, 0.0f, joltWish.GetZ() * speed);
            if (jump) {
                velocity.SetY(impl_->desc.jumpSpeed);
            }
        } else {
            velocity.SetX(joltWish.GetX() * speed * 0.85f);
            velocity.SetZ(joltWish.GetZ() * speed * 0.85f);
            velocity += g_sharedPhysics.system->GetGravity() * dt;
        }
        if (impl_->velocityFilter) {
            const Vec3 left = impl_->velocityFilter({velocity.GetX(), velocity.GetY(), velocity.GetZ()}, dt);
            velocity = {left.x, left.y, left.z};
        }
        if (impl_->foothold) {
            velocity += impl_->slideOff(*g_sharedPhysics.system);
        }
        impl_->move(dt, velocity, *g_sharedPhysics.system, *impl_->scratch);

        const JPH::Vec3 v = impl_->character->GetLinearVelocity();
        impl_->velocity = {v.GetX(), v.GetY(), v.GetZ()};
        return;
    }

    // Kinematic fallback.
    impl_->velocity.x = dir.x * speed;
    impl_->velocity.z = dir.z * speed;
    impl_->velocity.y -= 18.0f * dt;
    if (jump && onGround()) {
        impl_->velocity.y = impl_->desc.jumpSpeed;
    }
    impl_->desc.initialPosition += impl_->velocity * dt;
    if (impl_->desc.initialPosition.y < 1.0f) {
        impl_->desc.initialPosition.y = 1.0f;
        impl_->velocity.y = 0.0f;
    }
}

void CharacterController::setPosition(const Vec3& position) {
    impl_->velocity = {};
    impl_->desc.initialPosition = position;
    if (impl_->character) {
        impl_->character->SetPosition(JPH::RVec3(position.x, position.y, position.z));
        impl_->character->SetLinearVelocity(JPH::Vec3::sZero());
    }
}

void CharacterController::setMoveSpeedMultiplier(float multiplier) {
    impl_->speedMul = multiplier;
}

void CharacterController::setVelocityFilter(VelocityFilter filter) {
    impl_->velocityFilter = std::move(filter);
}

void CharacterController::setFoothold(FootholdFilter filter) {
    impl_->foothold = std::move(filter);
}

Vec3 CharacterController::position() const {
    if (impl_->character) {
        const JPH::RVec3 p = impl_->character->GetPosition();
        return {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()), static_cast<float>(p.GetZ())};
    }
    return impl_->desc.initialPosition;
}

Vec3 CharacterController::velocity() const {
    return impl_->velocity;
}

bool CharacterController::onGround() const {
    if (impl_->character) {
        return impl_->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
    }
    return impl_->desc.initialPosition.y <= 1.01f;
}

} // namespace nu
