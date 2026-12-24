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
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <tuple>

static JPH::Vec3 toJolt(const Vec3 &v) { return {v.x, v.y, v.z}; }
static JPH::Quat toJolt(const Quat &q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
static Vec3 fromJolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
static Quat fromJolt(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

// Mỗi nhóm va chạm có ba lớp của Jolt: đứng yên, di chuyển, vùng cảm ứng. Vật đứng yên không cần
// kiểm tra va chạm với nhau, vùng cảm ứng chỉ để ý tới vật di chuyển.
static const JPH::uint STILL = 0, MOVING = 1, ZONE = 2, KINDS = 3, GROUPS = 32;

static JPH::ObjectLayer layerOf(JPH::uint group, JPH::uint kind) { return static_cast<JPH::ObjectLayer>(group * KINDS + kind); }

// tia bắn đi: bỏ qua một vật và mọi vùng cảm ứng
class RayFilter : public JPH::BodyFilter {
private:
  JPH::BodyID ignore;

public:
  explicit RayFilter(BodyId ignore) : ignore(ignore) {}

  bool ShouldCollide(const JPH::BodyID &id) const override { return id != ignore; }

  bool ShouldCollideLocked(const JPH::Body &body) const override { return !body.IsSensor(); }
};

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
  JPH::BroadPhaseLayerInterfaceTable layers{KINDS * GROUPS, 2};
  JPH::ObjectLayerPairFilterTable pairs{KINDS * GROUPS};
  std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> broadPairs;
  JPH::PhysicsSystem system;

  // danh sách một vật: vật bị hủy thì tự trống. seen: chỗ đã ghi vào lần trước, vật nằm chỗ khác
  // nghĩa là có người dời nó bằng tay.
  struct Follower {
    std::unique_ptr<Roster<Model>> model = std::make_unique<Roster<Model>>();
    Vec3 position;
    Quat orientation;
  };
  std::unordered_map<BodyId, Follower> models;
  // vật GUIDED đang trên đường tới đâu, còn bao nhiêu giây
  struct Trip {
    Vec3 position;
    Quat orientation;
    float left;
  };
  std::unordered_map<BodyId, Trip> trips;
  // hình của từng vật, chỉ để vẽ khung va chạm. lift: tâm hình cao hơn gốc của vật bao nhiêu
  struct Outline {
    Shape shape;
    float lift = 0;
  };
  std::unordered_map<BodyId, Outline> outlines;
  struct Joint {
    BodyId a, b;
    JPH::Ref<JPH::TwoBodyConstraint> constraint;
  };
  std::vector<Joint> joints;

  struct Water {
    Vec3 low, high, flow;
  };
  std::vector<Water> waters;
  std::unordered_map<BodyId, float> lifts; // vật FREE: sức nổi, 1 là lơ lửng, hơn 1 là nổi

  float depthAt(const Vec3 &p) const {
    float deepest = 0;
    for (const Water &water : waters)
      if (p.x >= water.low.x && p.x <= water.high.x && p.z >= water.low.z && p.z <= water.high.z && p.y >= water.low.y - 0.1f)
        deepest = (std::max)(deepest, water.high.y - p.y);
    return deepest;
  }

  // đẩy những vật đang ở trong nước lên. Jolt tự tính phần chìm của từng hình.
  void floatBodies(float seconds) {
    for (const Water &water : waters) {
      JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> found;
      system.GetBroadPhaseQuery().CollideAABox(JPH::AABox(toJolt(water.low), toJolt(water.high)), found);
      for (const JPH::BodyID &id : found.mHits) {
        const auto lift = lifts.find(id.GetIndexAndSequenceNumber());
        if (lift == lifts.end() || !bodies().IsActive(id))
          continue;
        const JPH::Vec3 surface(bodies().GetPosition(id).GetX(), water.high.y, bodies().GetPosition(id).GetZ());
        bodies().ApplyBuoyancyImpulse(id, surface, JPH::Vec3::sAxisY(), lift->second, 0.6f, 0.08f, toJolt(water.flow), system.GetGravity(), seconds);
      }
    }
  }

  std::mutex contactMutex; // Jolt báo va chạm từ nhiều luồng
  std::vector<Contact> arriving, contacts;

  std::vector<std::string> groups{""}; // số thứ tự là số của nhóm
  // Trong mỗi vùng đang có những vật nào, và chạm ở mấy chỗ: vật ghép từ nhiều hình thì báo nhiều lần
  std::unordered_map<BodyId, std::unordered_map<BodyId, int>> zones;
  std::vector<std::pair<std::pair<BodyId, BodyId>, int>> zoneChanges; // (vùng, vật), +1 hoặc -1
  std::vector<ZoneEvent> zoneEvents;

  explicit Impl(const Vec3 &gravity) {
    for (JPH::uint group = 0; group < GROUPS; group++)
      for (JPH::uint kind = 0; kind < KINDS; kind++)
        layers.MapObjectToBroadPhaseLayer(layerOf(group, kind), JPH::BroadPhaseLayer(kind == STILL ? 0 : 1));
    for (JPH::uint a = 0; a < GROUPS; a++)
      for (JPH::uint b = a; b < GROUPS; b++)
        setPair(a, b, true);
    // lập lúc mọi nhóm còn đụng nhau, nên sau này cấm cặp nào thì bảng này vẫn đúng
    broadPairs = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(layers, 2, pairs, KINDS * GROUPS);
    system.Init(16384, 0, 32768, 16384, layers, *broadPairs, pairs);
    system.SetGravity(toJolt(gravity));
    system.SetContactListener(this);
  }

  void setPair(JPH::uint a, JPH::uint b, bool collide) {
    for (const auto &[x, y] : {std::pair(STILL, MOVING), std::pair(MOVING, STILL), std::pair(MOVING, MOVING),
                               std::pair(ZONE, MOVING), std::pair(MOVING, ZONE)}) {
      if (collide)
        pairs.EnableCollision(layerOf(a, x), layerOf(b, y));
      else
        pairs.DisableCollision(layerOf(a, x), layerOf(b, y));
    }
  }

  // số của nhóm, -1 nếu chưa ai nhắc tới
  int findGroup(const std::string &name) const {
    const auto found = std::find(groups.begin(), groups.end(), name);
    return found == groups.end() ? -1 : static_cast<int>(found - groups.begin());
  }

  JPH::uint groupNumber(const std::string &name) {
    if (const int found = findGroup(name); found >= 0)
      return static_cast<JPH::uint>(found);
    if (groups.size() >= GROUPS)
      throw std::invalid_argument("Too many collision groups");
    groups.push_back(name);
    return static_cast<JPH::uint>(groups.size() - 1);
  }

  void OnContactAdded(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &manifold,
                      JPH::ContactSettings &) override {
    if (a.IsSensor() || b.IsSensor()) {
      noteZone(a.GetID(), b.GetID(), 1);
      return;
    }
    const JPH::RVec3 point = manifold.GetWorldSpaceContactPointOn1(0);
    const JPH::Vec3 approach = a.GetPointVelocity(point) - b.GetPointVelocity(point);
    const Contact contact{a.GetID().GetIndexAndSequenceNumber(),
                          b.GetID().GetIndexAndSequenceNumber(), fromJolt(JPH::Vec3(point)),
                          std::abs(approach.Dot(manifold.mWorldSpaceNormal)),
                          fromJolt(-manifold.mWorldSpaceNormal)};
    const std::lock_guard lock(contactMutex);
    arriving.push_back(contact);
  }

  // Jolt cấm đụng tới vật trong lúc này, vì nó có thể vừa bị hủy
  void OnContactRemoved(const JPH::SubShapeIDPair &pair) override { noteZone(pair.GetBody1ID(), pair.GetBody2ID(), -1); }

  void noteZone(JPH::BodyID a, JPH::BodyID b, int change) {
    BodyId zone = a.GetIndexAndSequenceNumber(), body = b.GetIndexAndSequenceNumber();
    if (!zones.contains(zone))
      std::swap(zone, body);
    if (!zones.contains(zone)) // hai vật thường
      return;
    const std::lock_guard lock(contactMutex);
    zoneChanges.push_back({{zone, body}, change});
  }

  // gộp các thay đổi: chỉ báo khi vật thật sự vào hẳn hay ra hẳn
  void countZones() {
    zoneEvents.clear();
    std::vector<std::pair<BodyId, BodyId>> touched;
    std::unordered_map<BodyId, std::unordered_map<BodyId, bool>> before;
    for (const auto &[pair, change] : zoneChanges) {
      int &count = zones[pair.first][pair.second];
      if (before[pair.first].try_emplace(pair.second, count > 0).second)
        touched.push_back(pair);
      count += change;
    }
    zoneChanges.clear();
    std::sort(touched.begin(), touched.end()); // nhiều luồng báo lẫn lộn, xếp lại cho lần nào cũng như nhau
    for (const auto &[zone, body] : touched) {
      const bool now = zones[zone][body] > 0;
      if (now != before[zone][body])
        zoneEvents.push_back({zone, body, now});
      if (!now)
        zones[zone].erase(body);
    }
  }

  JPH::BodyInterface &bodies() { return system.GetBodyInterface(); }

  // Jolt không tự đánh thức vật đang ngủ khi thứ đỡ nó biến mất
  void wakeAround(BodyId id) {
    JPH::AABox area = bodies().GetTransformedShape(JPH::BodyID(id)).GetWorldSpaceBounds();
    area.ExpandBy(JPH::Vec3::sReplicate(0.1f));
    bodies().ActivateBodiesInAABox(area, {}, {});
  }

  void place(BodyId id, const Vec3 &position, const Quat &orientation) {
    trips.erase(id);
    wakeAround(id);
    bodies().SetPositionAndRotation(JPH::BodyID(id), toJolt(position), toJolt(orientation), JPH::EActivation::Activate);
  }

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
  case Shape::Kind::HULL: {
    JPH::Array<JPH::Vec3> points;
    for (const Vertex &v : shape.mesh->vertices)
      points.push_back(toJolt(v.positon));
    result = solid(JPH::ConvexHullShapeSettings(points, 0.02f));
    break;
  }
  case Shape::Kind::COMPOUND: {
    JPH::StaticCompoundShapeSettings all;
    all.SetEmbedded();
    for (const ShapePart &part : *shape.parts)
      all.AddShape(toJolt(part.position), toJolt(part.orientation), makeShape(part.shape));
    result = all.Create();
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
  std::erase_if(impl->models, [](const auto &item) { return item.second.model->getMembers().empty(); });
  for (auto &[id, follower] : impl->models) {
    const Model &model = *follower.model->getMembers()[0];
    const Quat &a = model.orientation, &b = follower.orientation;
    if (model.position == follower.position && a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w)
      continue;
    const Vec3 way = model.position - follower.position;
    static const float TOO_FAST = 100; // m/s, nhanh hơn thế thì là đặt sang chỗ khác chứ không phải đi
    if (getMotion(id) == Motion::GUIDED && Vec3::multi(way, way) < TOO_FAST * seconds * TOO_FAST * seconds)
      impl->trips[id] = {model.position, a.normalized(), 0};
    else
      impl->place(id, model.position, a.normalized());
  }
  std::erase_if(impl->trips, [&](auto &item) {
    Impl::Trip &trip = item.second;
    if (trip.left < 0) { // bước trước đã tới nơi, không đứng lại thì trôi mãi
      impl->bodies().SetLinearAndAngularVelocity(JPH::BodyID(item.first), JPH::Vec3::sZero(), JPH::Vec3::sZero());
      return true;
    }
    if (seconds <= 0)
      return false;
    impl->bodies().MoveKinematic(JPH::BodyID(item.first), toJolt(trip.position), toJolt(trip.orientation),
                                 (std::max)(trip.left, seconds));
    trip.left -= seconds;
    if (trip.left < seconds * 0.01f)
      trip.left = -1;
    return false;
  });
  impl->arriving.clear();
  // Bước dài hơn 1/60 giây (tua nhanh, game 30 bước) thì chia nhỏ, không thì tháp thùng tự đổ
  const int parts = std::clamp(static_cast<int>(std::ceil(seconds * 60 - 0.01f)), 1, 8);
  if (seconds > 0)
    impl->floatBodies(seconds);
  impl->system.Update(seconds, parts, &impl->memory, &impl->jobs);
  impl->contacts.swap(impl->arriving);
  std::sort(impl->contacts.begin(), impl->contacts.end(), [](const Contact &x, const Contact &y) {
    return std::tie(y.speed, x.a, x.b) < std::tie(x.speed, y.a, y.b); // luồng nào báo trước cũng ra một thứ tự
  });
  impl->countZones();
  for (auto &[id, follower] : impl->models) {
    Model &model = *follower.model->getMembers()[0];
    model.position = follower.position = getPosition(id);
    model.orientation = follower.orientation = getOrientation(id);
  }
}

BodyId PhysicsWorld::add(const Shape &shape, const Vec3 &position, const Quat &orientation,
                         const BodySettings &settings) {
  if (shape.kind == Shape::Kind::MESH && settings.motion == Motion::FREE)
    throw std::invalid_argument("Triangle shapes cannot be FREE");
  const JPH::EMotionType motion = settings.motion == Motion::FIXED  ? JPH::EMotionType::Static
                                  : settings.motion == Motion::FREE ? JPH::EMotionType::Dynamic
                                                                    : JPH::EMotionType::Kinematic;
  JPH::BodyCreationSettings body(makeShape(shape), toJolt(position), toJolt(orientation), motion,
                                 layerOf(impl->groupNumber(settings.group), settings.motion == Motion::FIXED ? STILL : MOVING));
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
  impl->outlines[id.GetIndexAndSequenceNumber()] = {shape};
  if (settings.motion == Motion::FREE) {
    const float perKilo = impl->bodies().GetShape(id)->GetVolume() * [&] {
      const JPH::BodyLockRead lock(impl->system.GetBodyLockInterface(), id);
      return lock.Succeeded() ? lock.GetBody().GetMotionProperties()->GetInverseMass() : 0.0f;
    }();
    impl->lifts[id.GetIndexAndSequenceNumber()] = (std::min)(8.0f, 1000 * perKilo * settings.floats); // nước nặng 1000 kg một mét khối
  }
  return id.GetIndexAndSequenceNumber();
}

void PhysicsWorld::addWater(const Vec3 &center, const Vec3 &size, const Vec3 &flow) {
  impl->waters.push_back({center - size * 0.5f, center + size * 0.5f, flow});
}

float PhysicsWorld::getWaterDepth(const Vec3 &point) const { return impl->depthAt(point); }

BodyId PhysicsWorld::addZone(const Shape &shape, const Vec3 &position, const Quat &orientation,
                             const std::string &group) {
  if (shape.kind == Shape::Kind::MESH)
    throw std::invalid_argument("Triangle shapes cannot be zones");
  JPH::BodyCreationSettings body(makeShape(shape), toJolt(position), toJolt(orientation),
                                 JPH::EMotionType::Kinematic, layerOf(impl->groupNumber(group), ZONE));
  body.mIsSensor = true;
  body.mAllowSleeping = false; // ngủ thì không thấy được vật đang nằm im bên trong
  const JPH::BodyID id = impl->bodies().CreateAndAddBody(body, JPH::EActivation::Activate);
  if (id.IsInvalid())
    throw std::runtime_error("Too many physics bodies");
  impl->outlines[id.GetIndexAndSequenceNumber()] = {shape};
  impl->zones[id.GetIndexAndSequenceNumber()];
  return id.GetIndexAndSequenceNumber();
}

const std::vector<PhysicsWorld::ZoneEvent> &PhysicsWorld::getZoneEvents() const { return impl->zoneEvents; }

std::vector<BodyId> PhysicsWorld::getInside(BodyId zone) const {
  std::vector<BodyId> inside;
  if (const auto found = impl->zones.find(zone); found != impl->zones.end())
    for (const auto &[body, count] : found->second)
      if (count > 0)
        inside.push_back(body);
  std::sort(inside.begin(), inside.end());
  return inside;
}

void PhysicsWorld::setCollision(const std::string &a, const std::string &b, bool collide) {
  if (getCollision(a, b) == collide)
    return;
  impl->setPair(impl->groupNumber(a), impl->groupNumber(b), collide);
  // vật đang ngủ trên một thứ vừa thành xuyên qua được thì phải rơi xuống
  JPH::BodyIDVector all;
  impl->system.GetBodies(all);
  for (const JPH::BodyID &id : all)
    if (impl->bodies().GetMotionType(id) == JPH::EMotionType::Dynamic)
      impl->bodies().ActivateBody(id);
}

bool PhysicsWorld::getCollision(const std::string &a, const std::string &b) const {
  const int x = impl->findGroup(a), y = impl->findGroup(b);
  return x < 0 || y < 0 || impl->pairs.ShouldCollide(layerOf(x, MOVING), layerOf(y, MOVING));
}

void PhysicsWorld::setGroup(BodyId body, const std::string &group) {
  const JPH::uint kind = impl->body(body).GetObjectLayer() % KINDS;
  impl->bodies().SetObjectLayer(JPH::BodyID(body), layerOf(impl->groupNumber(group), kind));
  impl->wakeAround(body);
}

std::string PhysicsWorld::getGroup(BodyId body) const {
  return impl->groups[impl->body(body).GetObjectLayer() / KINDS];
}

void PhysicsWorld::remove(BodyId body) {
  if (!has(body))
    return; // đã gỡ rồi
  std::erase_if(impl->joints, [&](const Impl::Joint &joint) {
    if (joint.a != body && joint.b != body)
      return false;
    impl->system.RemoveConstraint(joint.constraint);
    return true;
  });
  impl->wakeAround(body);
  impl->models.erase(body);
  impl->trips.erase(body);
  impl->outlines.erase(body);
  impl->lifts.erase(body);
  impl->zones.erase(body);
  impl->bodies().RemoveBody(JPH::BodyID(body));
  impl->bodies().DestroyBody(JPH::BodyID(body));
}

void PhysicsWorld::attach(BodyId body, Model &model) {
  Impl::Follower &follower = impl->models[body];
  follower.model->clear();
  follower.model->add(&model);
  model.position = follower.position = getPosition(body);
  model.orientation = follower.orientation = getOrientation(body);
}

bool PhysicsWorld::has(BodyId body) const { return body != NO_BODY && impl->bodies().IsAdded(JPH::BodyID(body)); }

Vec3 PhysicsWorld::getPosition(BodyId body) const {
  return fromJolt(JPH::Vec3(impl->bodies().GetPosition(JPH::BodyID(body))));
}

Quat PhysicsWorld::getOrientation(BodyId body) const {
  return fromJolt(impl->bodies().GetRotation(JPH::BodyID(body)));
}

Vec3 PhysicsWorld::getVelocity(BodyId body) const {
  return fromJolt(impl->bodies().GetLinearVelocity(JPH::BodyID(body)));
}

void PhysicsWorld::setPosition(BodyId body, const Vec3 &position, const Quat &orientation) {
  impl->place(body, position, orientation);
}

Motion PhysicsWorld::getMotion(BodyId body) const {
  const JPH::EMotionType type = impl->body(body).GetMotionType();
  return type == JPH::EMotionType::Static ? Motion::FIXED : type == JPH::EMotionType::Dynamic ? Motion::FREE : Motion::GUIDED;
}

void PhysicsWorld::setVelocity(BodyId body, const Vec3 &velocity) {
  impl->trips.erase(body);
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
  impl->trips[body] = {position, orientation, (std::max)(0.0f, seconds)};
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
                                                             BodyId ignore,
                                                             const std::string &as) const {
  const JPH::RRayCast ray{toJolt(origin), toJolt(direction * maxDistance)};
  JPH::RayCastResult hit;
  const RayFilter filter(ignore);
  const JPH::DefaultObjectLayerFilter groups(impl->pairs, layerOf((std::max)(0, impl->findGroup(as)), MOVING));
  if (!impl->system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, groups, filter))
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
                                                                bool fixedOnly,
                                                                const std::string &as) const {
  JPH::SphereShape sphere(radius);
  sphere.SetEmbedded();
  const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1),
                             JPH::RMat44::sTranslation(toJolt(origin)),
                             toJolt(direction * maxDistance));
  JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
  const RayFilter filter(ignore);
  const JPH::DefaultObjectLayerFilter groups(impl->pairs, layerOf((std::max)(0, impl->findGroup(as)), MOVING));
  const JPH::SpecifiedBroadPhaseLayerFilter onlyStill(JPH::BroadPhaseLayer(0));
  const JPH::BroadPhaseLayerFilter everything;
  impl->system.GetNarrowPhaseQuery().CastShape(
      cast, {}, JPH::RVec3::sZero(), hit,
      fixedOnly ? static_cast<const JPH::BroadPhaseLayerFilter &>(onlyStill) : everything, groups, filter);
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

void PhysicsWorld::setAwake(BodyId body, bool awake) {
  if (awake)
    impl->bodies().ActivateBody(JPH::BodyID(body));
  else
    impl->bodies().DeactivateBody(JPH::BodyID(body));
}

bool PhysicsWorld::isAwake(BodyId body) const { return impl->bodies().IsActive(JPH::BodyID(body)); }

int PhysicsWorld::getAwakeCount() const {
  // vùng cảm ứng lúc nào cũng thức, không tính
  return static_cast<int>(impl->system.GetNumActiveBodies(JPH::EBodyType::RigidBody) - impl->zones.size());
}

std::vector<Line> PhysicsWorld::debugLines(const Vec3 &center, float radius) const {
  std::vector<Line> lines;
  for (const auto &[id, outline] : impl->outlines) {
    const JPH::Body &body = impl->body(id);
    const JPH::AABox bounds = body.GetWorldSpaceBounds();
    if (bounds.GetSqDistanceTo(toJolt(center)) > radius * radius)
      continue;
    const Color color = body.IsSensor()      ? Color{200, 110, 255}
                        : body.IsStatic()    ? Color{150, 150, 150}
                        : body.IsKinematic() ? Color{255, 220, 60}
                        : body.IsActive()    ? Color{90, 255, 110}
                                             : Color{90, 150, 255};
    const Vec3 origin = getPosition(id);
    const Quat turn = getOrientation(id);
    const auto line = [&](const Vec3 &a, const Vec3 &b) {
      const Vec3 up(0, outline.lift, 0);
      lines.push_back({origin + turn.rotate(a + up), origin + turn.rotate(b + up), color});
    };
    // cung tròn từ góc first tới last, u và v là hai trục của mặt phẳng chứa nó
    const auto arc = [&](const Vec3 &middle, const Vec3 &u, const Vec3 &v, float first, float last) {
      static const int PARTS = 16;
      const auto at = [&](int i) {
        const float angle = first + (last - first) * i / PARTS;
        return middle + u * std::cos(angle) + v * std::sin(angle);
      };
      for (int i = 0; i < PARTS; i++)
        line(at(i), at(i + 1));
    };
    static const float HALF = 3.1415927f;
    const Vec3 &size = outline.shape.size;
    const Vec3 x(size.x, 0, 0), z(0, 0, size.x), y(0, size.x, 0);
    switch (outline.shape.kind) {
    case Shape::Kind::BOX:
      for (const Line &edge : boxLines(size * -0.5f, size * 0.5f, color))
        line(edge.from, edge.to);
      break;
    case Shape::Kind::SPHERE:
      arc(Vec3(), x, y, 0, HALF * 2);
      arc(Vec3(), z, y, 0, HALF * 2);
      arc(Vec3(), x, z, 0, HALF * 2);
      break;
    case Shape::Kind::CYLINDER:
    case Shape::Kind::CAPSULE: {
      const bool round = outline.shape.kind == Shape::Kind::CAPSULE;
      const Vec3 end(0, size.y / 2 - (round ? size.x : 0), 0);
      arc(end, x, z, 0, HALF * 2);
      arc(end * -1, x, z, 0, HALF * 2);
      for (const Vec3 &side : {x, x * -1, z, z * -1})
        line(end + side, end * -1 + side);
      if (round)
        for (const Vec3 &side : {x, z}) {
          arc(end, side, y, 0, HALF);
          arc(end * -1, side, y, HALF, HALF * 2);
        }
      break;
    }
    case Shape::Kind::HULL:
    case Shape::Kind::COMPOUND:
    case Shape::Kind::MESH: {
      // hỏi lại Jolt, vì lưới gốc của game có thể không còn
      JPH::Shape::GetTrianglesContext context;
      body.GetShape()->GetTrianglesStart(context, bounds, body.GetCenterOfMassPosition(),
                                         body.GetRotation(), JPH::Vec3::sReplicate(1));
      JPH::Float3 corners[3 * 64];
      while (const int count = body.GetShape()->GetTrianglesNext(context, 64, corners))
        for (int i = 0; i < count; i++) {
          const auto at = [&](int k) {
            const JPH::Float3 &p = corners[i * 3 + k];
            return Vec3(p.x, p.y, p.z);
          };
          lines.push_back({at(0), at(1), color});
          lines.push_back({at(1), at(2), color});
          lines.push_back({at(2), at(0), color});
        }
      break;
    }
    }
  }
  for (const Impl::Joint &joint : impl->joints) {
    const auto end = [&](BodyId body, const JPH::Mat44 &offset) {
      const JPH::Vec3 local = offset.GetTranslation();
      return fromJolt(JPH::Vec3(impl->body(body).GetCenterOfMassTransform() * local));
    };
    const Vec3 point = end(joint.a, joint.constraint->GetConstraintToBody1Matrix());
    const Vec3 d = point - center;
    if (Vec3::multi(d, d) <= radius * radius)
      lines.push_back({point, fromJolt(JPH::Vec3(impl->body(joint.b).GetCenterOfMassPosition())),
                       Color{255, 150, 40}});
  }
  return lines;
}

// ---------------------------- Character ----------------------------

struct Character::Impl {
  PhysicsWorld::Impl &world;
  JPH::Ref<JPH::CharacterVirtual> character;
  float stepHeight;
  JPH::ObjectLayer layer;
  float rising = 0; // vận tốc lên xuống còn giữ được sau khi đụng trần, đụng đất
  Vec3 carried;     // đà ngang của bệ lúc rời khỏi nó
  Vec3 real;        // vận tốc thật của bước vừa rồi
  float height = 1.8f;
  float radius = 0.3f;
  bool swimming = false;
  std::optional<float> bank; // đang trèo từ dưới nước lên bờ cao chừng này
  float climbing = 0;        // trèo được bao lâu rồi

  // Bơi tới sát bờ thì mặt bờ ở độ cao nào. Bờ cao hơn mặt nước quá nửa mét thì không trèo được.
  std::optional<float> findBank(const JPH::Vec3 &feet, const JPH::Vec3 &ahead, float surface) const {
    const JPH::RVec3 from = feet + ahead * (radius + 0.3f) + JPH::Vec3(0, surface + 0.5f - feet.GetY(), 0);
    const JPH::RRayCast ray{from, JPH::Vec3(0, -1.4f, 0)};
    JPH::RayCastResult hit;
    const RayFilter filter(character->GetInnerBodyID().GetIndexAndSequenceNumber());
    const JPH::DefaultObjectLayerFilter groups(world.pairs, layer);
    if (!world.system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, groups, filter) || hit.mFraction <= 0)
      return std::nullopt;
    const float top = ray.GetPointOnRay(hit.mFraction).GetY();
    return top > feet.GetY() + stepHeight * 0.5f ? std::optional(top) : std::nullopt;
  }
};

Character::Character(PhysicsWorld &world, const Vec3 &position, const Settings &settings) {
  // viên nhộng, dời lên để gốc nằm ở bàn chân
  const JPH::RefConst<JPH::Shape> body = JPH::RotatedTranslatedShapeSettings(
      JPH::Vec3(0, settings.height / 2, 0), JPH::Quat::sIdentity(),
      makeShape(Shape::capsule(settings.radius, settings.height))).Create().Get();
  JPH::Ref<JPH::CharacterVirtualSettings> options = new JPH::CharacterVirtualSettings();
  options->mShape = body;
  options->mInnerBodyShape = body; // để vật bay trúng người và tia bắn trúng người
  const JPH::ObjectLayer layer = layerOf(world.impl->groupNumber(settings.group), MOVING);
  options->mInnerBodyLayer = layer;
  options->mMass = settings.mass;
  options->mMaxStrength = settings.strength;
  options->mMaxSlopeAngle = settings.maxSlope;
  options->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -settings.radius);
  impl = std::make_unique<Impl>(Impl{*world.impl,
                                     new JPH::CharacterVirtual(options, toJolt(position),
                                                               JPH::Quat::sIdentity(),
                                                               &world.impl->system),
                                     settings.stepHeight, layer});
  impl->height = settings.height;
  impl->radius = settings.radius;
  impl->world.outlines[getBody()] = {Shape::capsule(settings.radius, settings.height),
                                     settings.height / 2};
}

Character::~Character() { impl->world.outlines.erase(getBody()); }

void Character::move(const Vec3 &walk, float jump, float seconds) {
  JPH::CharacterVirtual &character = *impl->character;
  JPH::PhysicsSystem &system = impl->world.system;
  character.UpdateGroundVelocity();
  const JPH::Vec3 ground = character.GetGroundVelocity();
  const JPH::Vec3 start(character.GetPosition());

  // đứng trên đất thì đi theo đất (ví dụ thang máy), đang ở trên không thì giữ đà rơi
  JPH::Vec3 velocity(impl->carried.x, impl->rising, impl->carried.z);
  if (isOnGround() && impl->rising - ground.GetY() < 0.1f) {
    velocity = ground + JPH::Vec3(0, jump, 0);
    impl->carried = Vec3(ground.GetX(), 0, ground.GetZ()); // nhảy lên vẫn trôi cùng với bệ
  }
  // nước tới ngực thì bơi, tới gối thì lội chậm lại. Đang phóng lên khỏi mặt nước thì thôi không ghìm.
  const float depth = impl->world.depthAt(fromJolt(start)), chest = impl->height * 0.62f;
  impl->swimming = depth > (impl->swimming ? chest * 0.8f : chest) && impl->rising < 4;
  if (impl->swimming) {
    const float wanted = jump > 0 ? 2.6f : std::clamp((depth - impl->height * 0.74f) * 3, -1.2f, 1.6f);
    velocity = JPH::Vec3(walk.x * 0.6f, impl->rising + (wanted - impl->rising) * (std::min)(1.0f, seconds * 6), walk.z * 0.6f);
    impl->carried = Vec3();
    // cứ bơi tới mà bị chặn thì trèo lên bờ
    const JPH::Vec3 way(walk.x, 0, walk.z);
    const float pace = way.Length(), gained = impl->real.x * walk.x + impl->real.z * walk.z;
    if (!impl->bank && pace > 0.5f && gained < pace * pace * 0.3f) {
      impl->bank = impl->findBank(start, way / pace, start.GetY() + depth);
      impl->climbing = 0;
    }
  }
  if (impl->bank) {
    impl->climbing += seconds;
    if (start.GetY() > *impl->bank + 0.05f || impl->climbing > 0.9f || (walk.x == 0 && walk.z == 0))
      impl->bank.reset();
    else
      velocity = JPH::Vec3(walk.x * 0.6f, 3.2f, walk.z * 0.6f);
  }
  if (!impl->swimming && !impl->bank) {
    const float wade = depth > 0.35f ? 0.75f : 1.0f;
    velocity += system.GetGravity() * seconds + JPH::Vec3(walk.x * wade, 0, walk.z * wade);
  }
  character.SetLinearVelocity(velocity);

  JPH::CharacterVirtual::ExtendedUpdateSettings update;
  update.mWalkStairsStepUp = JPH::Vec3(0, impl->stepHeight, 0);
  update.mStickToFloorStepDown = JPH::Vec3(0, -impl->stepHeight, 0);
  character.ExtendedUpdate(seconds, system.GetGravity(), update,
                           system.GetDefaultBroadPhaseLayerFilter(impl->layer),
                           system.GetDefaultLayerFilter(impl->layer), {}, {}, impl->world.memory);
  if (seconds <= 0)
    return;
  // Jolt không ghi va chạm vào vận tốc. Đụng trần mà cứ giữ vận tốc cũ thì dính luôn trên trần.
  impl->real = fromJolt((JPH::Vec3(character.GetPosition()) - start) / seconds);
  const float asked = velocity.GetY();
  impl->rising = asked > 0 ? std::clamp(impl->real.y, 0.0f, asked) : std::clamp(impl->real.y, asked, 0.0f);
}

void Character::teleport(const Vec3 &position) {
  impl->character->SetPosition(toJolt(position));
  impl->character->SetLinearVelocity(JPH::Vec3::sZero());
  impl->rising = 0;
  impl->carried = impl->real = Vec3();
}

void Character::launch(float rise) {
  if (isOnGround()) { // rời đất thì vẫn trôi theo bệ vừa đứng
    const JPH::Vec3 ground = impl->character->GetGroundVelocity();
    impl->carried = Vec3(ground.GetX(), 0, ground.GetZ());
  }
  impl->rising = rise;
}

Vec3 Character::getPosition() const {
  return fromJolt(JPH::Vec3(impl->character->GetPosition()));
}

Vec3 Character::getVelocity() const { return impl->real; }

Vec3 Character::getGroundVelocity() const {
  return isOnGround() ? fromJolt(impl->character->GetGroundVelocity()) : Vec3();
}

bool Character::isOnGround() const {
  return impl->character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
}

bool Character::isSwimming() const { return impl->swimming || impl->bank; }

BodyId Character::getBody() const {
  return impl->character->GetInnerBodyID().GetIndexAndSequenceNumber();
}
