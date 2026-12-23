#include "engine/physics/Physics.h"
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

static JPH::Vec3 toJolt(const Vec3 &v) { return {v.x, v.y, v.z}; }
static JPH::Quat toJolt(const Quat &q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
static Vec3 fromJolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
static Quat fromJolt(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

// vật đứng yên không cần kiểm tra va chạm với nhau
static const JPH::ObjectLayer STILL = 0, MOVING = 1;

static void startJoltOnce() {
  static const bool started = [] {
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
    return true;
  }();
  (void)started;
}

struct StartJolt {
  StartJolt() { startJoltOnce(); }
};

struct PhysicsWorld::Impl : JPH::ContactListener {
  StartJolt start; // phải đứng trước mọi thứ của Jolt
  JPH::TempAllocatorImpl memory{16 * 1024 * 1024};
  JPH::JobSystemThreadPool jobs{
      JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers,
      std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 7)};
  JPH::BroadPhaseLayerInterfaceTable layers{2, 2};
  JPH::ObjectLayerPairFilterTable pairs{2};
  std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> broadPairs;
  JPH::PhysicsSystem system;

  std::unordered_map<BodyId, Model *> models;
  struct Joint {
    BodyId a, b;
    JPH::Ref<JPH::TwoBodyConstraint> constraint;
  };
  std::vector<Joint> joints;

  std::mutex contactMutex; // Jolt báo va chạm từ nhiều luồng
  std::vector<Contact> arriving, contacts;

  explicit Impl(const Vec3 &gravity) {
    layers.MapObjectToBroadPhaseLayer(STILL, JPH::BroadPhaseLayer(0));
    layers.MapObjectToBroadPhaseLayer(MOVING, JPH::BroadPhaseLayer(1));
    pairs.EnableCollision(STILL, MOVING);
    pairs.EnableCollision(MOVING, MOVING);
    broadPairs = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(layers, 2, pairs, 2);
    system.Init(16384, 0, 32768, 16384, layers, *broadPairs, pairs);
    system.SetGravity(toJolt(gravity));
    system.SetContactListener(this);
  }

  void OnContactAdded(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &manifold,
                      JPH::ContactSettings &) override {
    const JPH::RVec3 point = manifold.GetWorldSpaceContactPointOn1(0);
    const JPH::Vec3 approach = a.GetPointVelocity(point) - b.GetPointVelocity(point);
    const Contact contact{a.GetID().GetIndexAndSequenceNumber(),
                          b.GetID().GetIndexAndSequenceNumber(), fromJolt(JPH::Vec3(point)),
                          std::abs(approach.Dot(manifold.mWorldSpaceNormal))};
    const std::lock_guard lock(contactMutex);
    arriving.push_back(contact);
  }

  JPH::BodyInterface &bodies() { return system.GetBodyInterface(); }

  JPH::Body &body(BodyId id) {
    if (id == NO_BODY)
      return JPH::Body::sFixedToWorld;
    JPH::Body *found = system.GetBodyLockInterfaceNoLock().TryGetBody(JPH::BodyID(id));
    if (!found)
      throw std::invalid_argument("Unknown physics body");
    return *found;
  }

  void addJoint(BodyId a, BodyId b, const JPH::TwoBodyConstraintSettings &settings) {
    JPH::Ref<JPH::TwoBodyConstraint> constraint = settings.Create(body(a), body(b));
    system.AddConstraint(constraint);
    joints.push_back({a, b, constraint});
  }
};

// khối lượng riêng khi game không ghi mass, kg mỗi mét khối, cỡ gỗ
static const float DENSITY = 600;

template <typename Settings>
static JPH::ShapeSettings::ShapeResult solid(Settings settings) {
  settings.SetEmbedded(); // Jolt đếm số nơi đang dùng, biến tạm phải báo trước là không được hủy
  settings.mDensity = DENSITY;
  return settings.Create();
}

static JPH::RefConst<JPH::Shape> makeShape(const Shape &shape) {
  JPH::ShapeSettings::ShapeResult result;
  // Jolt bo tròn góc một chút cho va chạm êm, vật nhỏ thì bo ít lại
  const auto rounding = [](float smallest) { return std::min(0.05f, smallest * 0.2f); };
  const Vec3 &size = shape.size;
  switch (shape.kind) {
  case Shape::Kind::BOX:
    result = solid(JPH::BoxShapeSettings(toJolt(size * 0.5f),
                                         rounding(std::min({size.x, size.y, size.z}) / 2)));
    break;
  case Shape::Kind::SPHERE:
    result = solid(JPH::SphereShapeSettings(size.x));
    break;
  case Shape::Kind::CYLINDER:
    result = solid(JPH::CylinderShapeSettings(size.y / 2, size.x,
                                              rounding(std::min(size.x, size.y / 2))));
    break;
  case Shape::Kind::CAPSULE:
    result = solid(JPH::CapsuleShapeSettings(size.y / 2 - size.x, size.x));
    break;
  case Shape::Kind::MESH: {
    JPH::VertexList vertices;
    for (const Vertex &v : shape.mesh->vertices)
      vertices.push_back({v.positon.x, v.positon.y, v.positon.z});
    JPH::IndexedTriangleList triangles;
    const auto &indices = shape.mesh->indices;
    for (size_t k = 0; k + 2 < indices.size(); k += 3)
      triangles.push_back({indices[k], indices[k + 1], indices[k + 2], 0});
    result = JPH::MeshShapeSettings(std::move(vertices), std::move(triangles)).Create();
    break;
  }
  }
  if (result.HasError())
    throw std::invalid_argument(std::string("Bad physics shape: ") + result.GetError().c_str());
  return result.Get();
}

PhysicsWorld::PhysicsWorld(const Vec3 &gravity) {
  startJoltOnce();
  impl = std::make_unique<Impl>(gravity);
}

PhysicsWorld::~PhysicsWorld() = default;

void PhysicsWorld::step(float seconds) {
  impl->arriving.clear();
  impl->system.Update(seconds, 1, &impl->memory, &impl->jobs);
  impl->contacts.swap(impl->arriving);
  for (const auto &[id, model] : impl->models) {
    model->position = getPosition(id);
    model->orientation = getOrientation(id);
  }
}

BodyId PhysicsWorld::add(const Shape &shape, const Vec3 &position, const Quat &orientation,
                         const BodySettings &settings) {
  if (shape.kind == Shape::Kind::MESH && settings.motion != Motion::FIXED)
    throw std::invalid_argument("Triangle shapes must be FIXED");
  const JPH::EMotionType motion = settings.motion == Motion::FIXED  ? JPH::EMotionType::Static
                                  : settings.motion == Motion::FREE ? JPH::EMotionType::Dynamic
                                                                    : JPH::EMotionType::Kinematic;
  JPH::BodyCreationSettings body(makeShape(shape), toJolt(position), toJolt(orientation), motion,
                                 settings.motion == Motion::FIXED ? STILL : MOVING);
  body.mFriction = settings.friction;
  body.mRestitution = settings.bounce;
  body.mLinearDamping = 0; // không có lực cản không khí, rơi đúng công thức
  if (settings.motion == Motion::FREE) {
    body.mMotionQuality = JPH::EMotionQuality::LinearCast; // bay nhanh không xuyên tường
    if (settings.mass > 0) {
      body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
      body.mMassPropertiesOverride.mMass = settings.mass;
    }
  }
  const JPH::BodyID id = impl->bodies().CreateAndAddBody(
      body, settings.motion == Motion::FIXED ? JPH::EActivation::DontActivate
                                             : JPH::EActivation::Activate);
  if (id.IsInvalid())
    throw std::runtime_error("Too many physics bodies");
  return id.GetIndexAndSequenceNumber();
}

void PhysicsWorld::remove(BodyId body) {
  std::erase_if(impl->joints, [&](const Impl::Joint &joint) {
    if (joint.a != body && joint.b != body)
      return false;
    impl->system.RemoveConstraint(joint.constraint);
    return true;
  });
  impl->models.erase(body);
  impl->bodies().RemoveBody(JPH::BodyID(body));
  impl->bodies().DestroyBody(JPH::BodyID(body));
}

void PhysicsWorld::attach(BodyId body, Model &model) {
  impl->models[body] = &model;
  model.position = getPosition(body);
  model.orientation = getOrientation(body);
}

Vec3 PhysicsWorld::getPosition(BodyId body) const {
  return fromJolt(JPH::Vec3(impl->bodies().GetPosition(JPH::BodyID(body))));
}

Quat PhysicsWorld::getOrientation(BodyId body) const {
  return fromJolt(impl->bodies().GetRotation(JPH::BodyID(body)));
}

Vec3 PhysicsWorld::getVelocity(BodyId body) const {
  return fromJolt(impl->bodies().GetLinearVelocity(JPH::BodyID(body)));
}

void PhysicsWorld::setVelocity(BodyId body, const Vec3 &velocity) {
  impl->bodies().SetLinearVelocity(JPH::BodyID(body), toJolt(velocity));
}

void PhysicsWorld::push(BodyId body, const Vec3 &impulse) {
  impl->bodies().AddImpulse(JPH::BodyID(body), toJolt(impulse));
}

void PhysicsWorld::push(BodyId body, const Vec3 &impulse, const Vec3 &point) {
  impl->bodies().AddImpulse(JPH::BodyID(body), toJolt(impulse), toJolt(point));
}

void PhysicsWorld::moveTo(BodyId body, const Vec3 &position, const Quat &orientation,
                          float seconds) {
  impl->bodies().MoveKinematic(JPH::BodyID(body), toJolt(position), toJolt(orientation), seconds);
}

void PhysicsWorld::addHinge(BodyId a, BodyId b, const Vec3 &point, const Vec3 &axis) {
  JPH::HingeConstraintSettings settings;
  settings.mPoint1 = settings.mPoint2 = toJolt(point);
  settings.mHingeAxis1 = settings.mHingeAxis2 = toJolt(axis.normalize());
  settings.mNormalAxis1 = settings.mNormalAxis2 = settings.mHingeAxis1.GetNormalizedPerpendicular();
  impl->addJoint(a, b, settings);
}

void PhysicsWorld::addBallJoint(BodyId a, BodyId b, const Vec3 &point) {
  JPH::PointConstraintSettings settings;
  settings.mPoint1 = settings.mPoint2 = toJolt(point);
  impl->addJoint(a, b, settings);
}

std::optional<PhysicsWorld::RayResult> PhysicsWorld::castRay(const Vec3 &origin,
                                                             const Vec3 &direction,
                                                             float maxDistance,
                                                             BodyId ignore) const {
  const JPH::RRayCast ray{toJolt(origin), toJolt(direction * maxDistance)};
  JPH::RayCastResult hit;
  const JPH::IgnoreSingleBodyFilter filter{JPH::BodyID(ignore)};
  if (!impl->system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, filter))
    return std::nullopt;
  const JPH::RVec3 point = ray.GetPointOnRay(hit.mFraction);
  const BodyId body = hit.mBodyID.GetIndexAndSequenceNumber();
  const JPH::Vec3 normal = impl->body(body).GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, point);
  return RayResult{body, fromJolt(JPH::Vec3(point)), fromJolt(normal), hit.mFraction * maxDistance};
}

std::optional<PhysicsWorld::RayResult> PhysicsWorld::castSphere(const Vec3 &origin,
                                                                const Vec3 &direction,
                                                                float radius, float maxDistance,
                                                                BodyId ignore,
                                                                bool fixedOnly) const {
  JPH::SphereShape sphere(radius);
  sphere.SetEmbedded();
  const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1),
                             JPH::RMat44::sTranslation(toJolt(origin)),
                             toJolt(direction * maxDistance));
  JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
  const JPH::IgnoreSingleBodyFilter notIgnored{JPH::BodyID(ignore)};
  const JPH::SpecifiedObjectLayerFilter onlyStill(STILL);
  const JPH::ObjectLayerFilter everything;
  impl->system.GetNarrowPhaseQuery().CastShape(
      cast, {}, JPH::RVec3::sZero(), hit, {},
      fixedOnly ? static_cast<const JPH::ObjectLayerFilter &>(onlyStill) : everything, notIgnored);
  if (!hit.HadHit())
    return std::nullopt;
  return RayResult{hit.mHit.mBodyID2.GetIndexAndSequenceNumber(),
                   fromJolt(hit.mHit.mContactPointOn2),
                   fromJolt(-hit.mHit.mPenetrationAxis.NormalizedOr(toJolt(direction))),
                   hit.mHit.mFraction * maxDistance};
}

const std::vector<PhysicsWorld::Contact> &PhysicsWorld::getContacts() const {
  return impl->contacts;
}

int PhysicsWorld::getAwakeCount() const {
  return static_cast<int>(impl->system.GetNumActiveBodies(JPH::EBodyType::RigidBody));
}

// ---------------------------- Character ----------------------------

struct Character::Impl {
  PhysicsWorld::Impl &world;
  JPH::Ref<JPH::CharacterVirtual> character;
  float stepHeight;
};

Character::Character(PhysicsWorld &world, const Vec3 &position, const Settings &settings) {
  // viên nhộng, dời lên để gốc nằm ở bàn chân
  const JPH::RefConst<JPH::Shape> body = JPH::RotatedTranslatedShapeSettings(
      JPH::Vec3(0, settings.height / 2, 0), JPH::Quat::sIdentity(),
      makeShape(Shape::capsule(settings.radius, settings.height))).Create().Get();
  JPH::Ref<JPH::CharacterVirtualSettings> options = new JPH::CharacterVirtualSettings();
  options->mShape = body;
  options->mInnerBodyShape = body; // để vật bay trúng người và tia bắn trúng người
  options->mInnerBodyLayer = MOVING;
  options->mMass = settings.mass;
  options->mMaxStrength = settings.strength;
  options->mMaxSlopeAngle = settings.maxSlope;
  options->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -settings.radius);
  impl = std::make_unique<Impl>(Impl{*world.impl,
                                     new JPH::CharacterVirtual(options, toJolt(position),
                                                               JPH::Quat::sIdentity(),
                                                               &world.impl->system),
                                     settings.stepHeight});
}

Character::~Character() = default;

void Character::move(const Vec3 &walk, float jump, float seconds) {
  JPH::CharacterVirtual &character = *impl->character;
  JPH::PhysicsSystem &system = impl->world.system;
  character.UpdateGroundVelocity();
  const JPH::Vec3 ground = character.GetGroundVelocity();
  const float rising = character.GetLinearVelocity().GetY();

  // đứng trên đất thì đi theo đất (ví dụ thang máy), đang ở trên không thì giữ đà rơi
  JPH::Vec3 velocity(0, rising, 0);
  if (isOnGround() && rising - ground.GetY() < 0.1f)
    velocity = ground + JPH::Vec3(0, jump, 0);
  velocity += system.GetGravity() * seconds + JPH::Vec3(walk.x, 0, walk.z);
  character.SetLinearVelocity(velocity);

  JPH::CharacterVirtual::ExtendedUpdateSettings update;
  update.mWalkStairsStepUp = JPH::Vec3(0, impl->stepHeight, 0);
  update.mStickToFloorStepDown = JPH::Vec3(0, -impl->stepHeight, 0);
  character.ExtendedUpdate(seconds, system.GetGravity(), update,
                           system.GetDefaultBroadPhaseLayerFilter(MOVING),
                           system.GetDefaultLayerFilter(MOVING), {}, {}, impl->world.memory);
}

void Character::teleport(const Vec3 &position) {
  impl->character->SetPosition(toJolt(position));
  impl->character->SetLinearVelocity(JPH::Vec3::sZero());
}

Vec3 Character::getPosition() const {
  return fromJolt(JPH::Vec3(impl->character->GetPosition()));
}

Vec3 Character::getVelocity() const { return fromJolt(impl->character->GetLinearVelocity()); }

bool Character::isOnGround() const {
  return impl->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
}

BodyId Character::getBody() const {
  return impl->character->GetInnerBodyID().GetIndexAndSequenceNumber();
}
