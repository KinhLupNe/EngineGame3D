#include "engine/physics/StageBodies.h"
#include "engine/platform/Log.h"
#include <algorithm>

namespace {
// chỗ đứng trong thế giới, đã nhân với cha
struct Place {
  Vec3 position, size;
  Quat turn;

  explicit Place(const Model &model) {
    const Mat4 matrix = model.getWorldMatrix();
    const auto column = [&](int i) { return Vec3(matrix.m[0][i], matrix.m[1][i], matrix.m[2][i]); };
    const auto length = [&](int i) { return std::sqrt(Vec3::multi(column(i), column(i))); };
    position = column(3);
    size = Vec3(length(0), length(1), length(2));
    turn = Quat::fromAxes(column(0).normalize(), column(1).normalize(), column(2).normalize());
  }
};
} // namespace

static bool wantsBody(const StageObject &object) {
  return !object.leaving && (object.body != StageBody::NONE || object.kind == StageKind::ZONE);
}

static bool moves(const StageObject &object) { return object.body == StageBody::FREE || object.body == StageBody::GUIDED; }

// Vật cha gần gốc nhất mà biết di chuyển, vật này dính liền vào nó. nullptr nếu không có.
static StageObject *carrierOf(const Stage &stage, const StageObject &object) {
  StageObject *carrier = nullptr;
  for (const Model *above = object.model.getParent(); above; above = above->getParent())
    if (StageObject *owner = stage.ownerOf(above); owner && wantsBody(*owner) && owner->kind != StageKind::ZONE &&
                                                    (owner->body == StageBody::GUIDED || (owner->body == StageBody::FREE && !owner->model.getParent())))
      carrier = owner;
  return carrier;
}

// std::nullopt nếu vật này không có hình va chạm. merged: chỗ chứa lưới gộp, phải sống tới khi dựng xong.
static std::optional<Shape> shapeOf(const StageObject &object, const Vec3 &wanted, bool still, std::vector<std::unique_ptr<Mesh>> &meshes) {
  const Vec3 size((std::max)(0.01f, wanted.x), (std::max)(0.01f, wanted.y), (std::max)(0.01f, wanted.z));
  switch (object.kind) {
  case StageKind::BOX:
  case StageKind::ZONE: return Shape::box(size);
  case StageKind::BALL: return Shape::sphere((std::max)({size.x, size.y, size.z}) / 2);
  case StageKind::CYLINDER: return Shape::cylinder((std::max)(size.x, size.z) / 2, size.y);
  case StageKind::QUAD: return Shape::box(Vec3(size.x, size.y, 0.05f));
  case StageKind::FIGURE: {
    if (!object.figure)
      return std::nullopt;
    auto merged = std::make_unique<Mesh>();
    for (const Model &part : object.figure->getParts()) {
      if (!part.mesh)
        continue;
      const uint32_t first = static_cast<uint32_t>(merged->vertices.size());
      for (const Vertex &vertex : part.mesh->vertices)
        merged->vertices.emplace_back(vertex.positon * object.figure->scale, vertex.normalize);
      for (const uint32_t index : part.mesh->indices)
        merged->indices.push_back(first + index);
    }
    if (merged->vertices.empty())
      return std::nullopt;
    const Mesh &mesh = *meshes.emplace_back(std::move(merged));
    return still ? Shape::triangles(mesh) : Shape::hull(mesh); // lưới rỗng ruột thì không rơi được
  }
  default:
    Log::warn("Vật \"" + object.model.name + "\" là " + nameOf(object.kind) + " nên không có thân vật lý");
    return std::nullopt;
  }
}

// NO_BODY nếu không dựng được, lý do nằm trong nhật ký. welded: những vật dính liền vào nó.
static BodyId addObject(PhysicsWorld &world, StageObject &object, Motion motion, const std::vector<const StageObject *> &welded = {}) {
  Model &model = object.model;
  const Place place(model);
  std::vector<std::unique_ptr<Mesh>> meshes;
  try {
    std::optional<Shape> shape = shapeOf(object, place.size, motion == Motion::FIXED && welded.empty(), meshes);
    if (!shape)
      return NO_BODY;
    if (object.kind == StageKind::ZONE)
      return world.addZone(*shape, place.position, place.turn, object.group);
    if (!welded.empty()) {
      const Quat back{-place.turn.x, -place.turn.y, -place.turn.z, place.turn.w};
      std::vector<ShapePart> parts{{*shape, Vec3(), Quat()}};
      for (const StageObject *part : welded) {
        const Place own(part->model);
        if (const auto partShape = shapeOf(*part, own.size, false, meshes))
          parts.push_back({*partShape, back.rotate(own.position - place.position), back * own.turn});
      }
      if (parts.size() > 1)
        shape = Shape::compound(std::move(parts));
    }
    BodySettings settings;
    settings.motion = motion;
    settings.mass = object.mass;
    settings.friction = object.friction;
    settings.bounce = object.bounce;
    settings.group = object.group;
    const BodyId body = world.add(*shape, place.position, place.turn, settings);
    if (!model.getParent())
      world.attach(body, model);
    return body;
  } catch (const std::exception &error) {
    Log::error("Vật \"" + model.name + "\": " + error.what());
    return NO_BODY;
  }
}

static Motion motionOf(const StageObject &object) {
  if (object.body == StageBody::GUIDED)
    return Motion::GUIDED;
  if (object.body != StageBody::FREE)
    return Motion::FIXED;
  if (!object.model.getParent())
    return Motion::FREE;
  Log::warn("Vật \"" + object.model.name + "\" đang gắn vào vật khác nên không rơi tự do được, coi như đứng yên");
  return Motion::FIXED;
}

std::map<int, BodyId> addStage(PhysicsWorld &world, const Stage &stage) {
  StageBodies all;
  all.update(world, stage);
  std::map<int, BodyId> bodies;
  for (const auto &object : stage.getObjects())
    if (const BodyId body = all.get(*object); body != NO_BODY)
      bodies[object->id] = body;
  return bodies;
}

static bool closeTo(const std::vector<float> &a, const std::vector<float> &b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); i++)
    if (std::abs(a[i] - b[i]) > 1e-3f)
      return false;
  return true;
}

bool StageBodies::Source::operator==(const Source &other) const {
  return made == other.made && kind == other.kind && body == other.body && mass == other.mass && friction == other.friction &&
         bounce == other.bounce && group == other.group && carrier == other.carrier && figure == other.figure &&
         figureVersion == other.figureVersion && closeTo(numbers, other.numbers);
}

static StageBodies::Source sourceOf(const StageObject &object) {
  StageBodies::Source source{object.made, object.kind, object.body, object.mass, object.friction, object.bounce, object.group};
  const Vec3 size = Place(object.model).size;
  source.numbers = {size.x, size.y, size.z};
  if (object.figure) {
    source.figure = object.figure.get();
    source.figureVersion = object.figure->getFile().version;
  }
  return source;
}

void StageBodies::rebuild(PhysicsWorld &world, const Stage &stage) {
  const bool fresh = stage.getRun() != run;
  version = stage.getVersion();
  run = stage.getRun();
  if (fresh || apart != stage.getApart()) {
    for (const auto &[a, b] : apart)
      if (std::find(stage.getApart().begin(), stage.getApart().end(), std::pair(a, b)) == stage.getApart().end())
        world.setCollision(a, b, true);
    apart = stage.getApart();
    for (const auto &[a, b] : apart)
      world.setCollision(a, b, false);
  }

  std::map<int, Source> wanted;
  std::map<int, std::vector<const StageObject *>> welded; // số của vật chở -> những vật dính vào nó
  for (const auto &object : stage.getObjects()) {
    if (!wantsBody(*object))
      continue;
    Source &source = wanted[object->id] = sourceOf(*object);
    if (const StageObject *carrier = object->kind == StageKind::ZONE ? nullptr : carrierOf(stage, *object)) {
      source.carrier = carrier->id;
      welded[carrier->id].push_back(object.get());
    }
  }
  for (const auto &[id, parts] : welded) { // vật dính vào mà đổi thì cả khối phải dựng lại
    Source &source = wanted[id];
    const Place base(stage.find(id)->model);
    const Quat back{-base.turn.x, -base.turn.y, -base.turn.z, base.turn.w};
    for (const StageObject *part : parts) {
      const Place own(part->model);
      const Vec3 at = back.rotate(own.position - base.position), side = back.rotate(own.turn.rotate(Vec3(1, 0, 0))),
                 up = back.rotate(own.turn.rotate(Vec3(0, 1, 0)));
      for (const Vec3 &v : {at, side, up, own.size})
        source.numbers.insert(source.numbers.end(), {v.x, v.y, v.z});
      source.numbers.push_back(static_cast<float>(part->made % 100'000));
      source.numbers.push_back(static_cast<float>(part->kind));
    }
  }

  std::map<int, Vec3> speeds; // khối dựng lại giữa lúc đang bay thì bay tiếp
  std::erase_if(built, [&](const auto &item) {
    const Built &old = item.second;
    const auto found = wanted.find(item.first);
    if (!fresh && found != wanted.end() && found->second == old.source &&
        (old.source.carrier == 0 || built.contains(old.source.carrier)))
      return false;
    if (old.body != NO_BODY && old.source.carrier == 0) {
      if (!fresh && world.has(old.body) && world.getMotion(old.body) == Motion::FREE)
        speeds[item.first] = world.getVelocity(old.body);
      world.remove(old.body);
    }
    return true;
  });
  for (const auto &object : stage.getObjects()) {
    const auto found = wanted.find(object->id);
    if (found == wanted.end() || found->second.carrier != 0 || built.contains(object->id))
      continue;
    Built &made = built[object->id];
    const auto parts = welded.find(object->id);
    made.body = addObject(world, *object, object->kind == StageKind::ZONE ? Motion::GUIDED : motionOf(*object),
                          parts == welded.end() ? std::vector<const StageObject *>() : parts->second);
    made.source = std::move(found->second);
    made.follows = object->kind == StageKind::ZONE || object->model.getParent() != nullptr;
    const Place place(object->model);
    made.position = place.position;
    made.turn = place.turn;
    if (const auto speed = speeds.find(object->id); speed != speeds.end() && made.body != NO_BODY && moves(*object))
      world.setVelocity(made.body, speed->second);
  }
  for (const auto &[id, source] : wanted)
    if (source.carrier != 0)
      built[id] = {built[source.carrier].body, source};
}

void StageBodies::update(PhysicsWorld &world, const Stage &stage) {
  if (stage.getVersion() != version || stage.getRun() != run)
    rebuild(world, stage);
  // vùng cảm ứng, và vật gắn vào thứ đang được code dời đi
  for (auto &[id, item] : built) {
    if (!item.follows || item.body == NO_BODY)
      continue;
    StageObject *object = stage.find(id);
    if (!object)
      continue;
    const Place place(object->model);
    const Vec3 way = place.position - item.position;
    const float turned = std::abs(place.turn.x * item.turn.x + place.turn.y * item.turn.y + place.turn.z * item.turn.z + place.turn.w * item.turn.w);
    if (Vec3::multi(way, way) < 1e-8f && turned > 0.999999f)
      continue;
    item.position = place.position;
    item.turn = place.turn;
    if (object->kind == StageKind::ZONE) {
      world.setPosition(item.body, place.position, place.turn);
      continue;
    }
    if (world.getMotion(item.body) == Motion::FIXED) { // tưởng đứng yên mà hóa ra di chuyển
      world.remove(item.body);
      item.body = addObject(world, *object, Motion::GUIDED);
      continue;
    }
    world.moveTo(item.body, place.position, place.turn, 0);
  }
}

void StageBodies::setName(BodyId body, const std::string &name) {
  std::erase_if(names, [&](const auto &item) { return item.first == body || item.second == name; });
  names.emplace_back(body, name);
}

void StageBodies::tellZones(const PhysicsWorld &world, Stage &stage) const {
  for (const PhysicsWorld::ZoneEvent &event : world.getZoneEvents()) {
    const StageObject *zone = find(stage, event.zone);
    if (!zone)
      continue;
    Visit visit{event.entered};
    visit.body = event.body;
    if (const StageObject *who = find(stage, event.body)) {
      visit.id = who->id;
      visit.name = who->model.name;
    }
    for (const auto &[body, name] : names)
      if (body == event.body)
        visit.name = name;
    stage.addVisit(zone->id, std::move(visit));
  }
}

StageObject *StageBodies::find(const Stage &stage, BodyId body) const {
  if (body == NO_BODY)
    return nullptr;
  for (const auto &[id, own] : built)
    if (own.body == body && own.source.carrier == 0) {
      StageObject *object = stage.find(id);
      return object && object->made == own.source.made ? object : nullptr; // màn khác có thể dùng lại số này
    }
  return nullptr;
}

BodyId StageBodies::get(const StageObject &object) const {
  const auto found = built.find(object.id);
  return found == built.end() || found->second.source.made != object.made ? NO_BODY : found->second.body;
}
