#include "engine/physics/StageBodies.h"
#include "engine/platform/Log.h"
#include <algorithm>

static bool wantsBody(const StageObject &object) {
  return object.body != StageBody::NONE || object.kind == StageKind::ZONE;
}

// NO_BODY nếu không dựng được, lý do nằm trong nhật ký
static BodyId addObject(PhysicsWorld &world, StageObject *object) {
  Model &model = object->model;
  const std::string label = "Vật \"" + model.name + "\"";
  const Mat4 matrix = model.getWorldMatrix();
  const auto column = [&](int i) { return Vec3(matrix.m[0][i], matrix.m[1][i], matrix.m[2][i]); };
  const auto length = [&](int i) { return std::sqrt(Vec3::multi(column(i), column(i))); };
  const Vec3 size((std::max)(0.01f, length(0)), (std::max)(0.01f, length(1)), (std::max)(0.01f, length(2)));
  const Quat turn = Quat::fromAxes(column(0).normalize(), column(1).normalize(), column(2).normalize());
  Vec3 position = column(3);

  BodySettings settings;
  settings.mass = object->mass;
  settings.group = object->group;
  settings.motion = object->body == StageBody::FIXED ? Motion::FIXED : Motion::FREE;
  if (settings.motion == Motion::FREE && model.getParent()) {
    Log::warn(label + " đang gắn vào vật khác nên không rơi tự do được, coi như đứng yên");
    settings.motion = Motion::FIXED;
  }

  Mesh merged; // cho mô hình đọc từ file
  Shape shape = Shape::box(size);
  switch (object->kind) {
  case StageKind::BOX:
  case StageKind::ZONE: break;
  case StageKind::BALL: shape = Shape::sphere((std::max)({size.x, size.y, size.z}) / 2); break;
  case StageKind::CYLINDER: shape = Shape::cylinder((std::max)(size.x, size.z) / 2, size.y); break;
  case StageKind::QUAD: shape = Shape::box(Vec3(size.x, size.y, 0.05f)); break;
  case StageKind::FIGURE: {
    if (!object->figure)
      return NO_BODY;
    for (const Model &part : object->figure->getParts()) {
      if (!part.mesh)
        continue;
      const uint32_t first = static_cast<uint32_t>(merged.vertices.size());
      for (const Vertex &vertex : part.mesh->vertices)
        merged.vertices.emplace_back(vertex.positon * object->figure->scale, vertex.normalize);
      for (const uint32_t index : part.mesh->indices)
        merged.indices.push_back(first + index);
    }
    if (merged.vertices.empty())
      return NO_BODY;
    if (settings.motion == Motion::FIXED) {
      shape = Shape::triangles(merged);
      break;
    }
    Log::warn(label + ": mô hình rơi tự do chưa hỗ trợ, coi như đứng yên");
    settings.motion = Motion::FIXED;
    shape = Shape::triangles(merged);
    break;
  }
  default:
    Log::warn(label + " là " + nameOf(object->kind) + " nên không có thân vật lý");
    return NO_BODY;
  }
  try {
    if (object->kind == StageKind::ZONE)
      return world.addZone(shape, position, turn, object->group);
    const BodyId body = world.add(shape, position, turn, settings);
    if (!model.getParent() && object->kind != StageKind::FIGURE)
      world.attach(body, model);
    return body;
  } catch (const std::exception &error) {
    Log::error(label + ": " + error.what());
    return NO_BODY;
  }
}

std::map<int, BodyId> addStage(PhysicsWorld &world, const Stage &stage) {
  std::map<int, BodyId> bodies;
  for (const auto &[a, b] : stage.getApart())
    world.setCollision(a, b, false);
  for (const auto &object : stage.getObjects())
    if (wantsBody(*object))
      if (const BodyId body = addObject(world, object.get()); body != NO_BODY)
        bodies[object->id] = body;
  return bodies;
}

bool StageBodies::Source::operator==(const Source &other) const {
  if (place.size() != other.place.size())
    return false;
  for (size_t i = 0; i < place.size(); i++)
    if (std::abs(place[i] - other.place[i]) > 1e-4f)
      return false;
  return made == other.made && body == other.body && mass == other.mass && group == other.group &&
         scale == other.scale && figure == other.figure && figureVersion == other.figureVersion;
}

static StageBodies::Source sourceOf(const StageObject &object) {
  const Model &model = object.model;
  StageBodies::Source source{object.made, object.body, object.mass, object.group, model.scale};
  if (model.getParent() || object.kind == StageKind::FIGURE || object.kind == StageKind::ZONE) {
    const Mat4 world = model.getWorldMatrix();
    for (int row = 0; row < 3; row++)
      source.place.insert(source.place.end(), world.m[row], world.m[row] + 4);
  }
  if (object.figure) {
    source.figure = object.figure.get();
    source.figureVersion = object.figure->getFile().version;
  }
  return source;
}

void StageBodies::update(PhysicsWorld &world, const Stage &stage) {
  if (stage.getVersion() == version && stage.getRun() == run)
    return;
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
  for (const auto &object : stage.getObjects())
    if (wantsBody(*object))
      wanted.emplace(object->id, sourceOf(*object));
  std::erase_if(built, [&](const auto &item) {
    const auto found = wanted.find(item.first);
    if (!fresh && found != wanted.end() && found->second == item.second.source)
      return false;
    if (item.second.body != NO_BODY)
      world.remove(item.second.body);
    return true;
  });
  for (const auto &object : stage.getObjects())
    if (const auto found = wanted.find(object->id); found != wanted.end() && !built.contains(object->id)) {
      const BodyId body = addObject(world, object.get());
      built.emplace(object->id, Built{body, std::move(found->second)});
    }
}

StageObject *StageBodies::find(const Stage &stage, BodyId body) const {
  if (body == NO_BODY)
    return nullptr;
  for (const auto &[id, own] : built)
    if (own.body == body)
      return stage.find(id);
  return nullptr;
}

BodyId StageBodies::get(const StageObject &object) const {
  const auto found = built.find(object.id);
  return found == built.end() ? NO_BODY : found->second.body;
}
