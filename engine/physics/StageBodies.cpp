#include "engine/physics/StageBodies.h"
#include "engine/platform/Log.h"
#include <algorithm>

std::map<int, BodyId> addStage(PhysicsWorld &world, const Stage &stage) {
  std::map<int, BodyId> bodies;
  for (const auto &[a, b] : stage.getApart())
    world.setCollision(a, b, false);
  for (const auto &object : stage.getObjects()) {
    if (object->body == StageBody::NONE && object->kind != StageKind::ZONE)
      continue;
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
        continue;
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
        continue;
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
      continue;
    }
    try {
      if (object->kind == StageKind::ZONE) {
        bodies[object->id] = world.addZone(shape, position, turn, object->group);
        continue;
      }
      const BodyId body = world.add(shape, position, turn, settings);
      bodies[object->id] = body;
      if (!model.getParent() && object->kind != StageKind::FIGURE)
        world.attach(body, model);
    } catch (const std::exception &error) {
      Log::error(label + ": " + error.what());
    }
  }
  return bodies;
}

void StageBodies::update(PhysicsWorld &world, const Stage &stage) {
  if (stage.getVersion() == version)
    return;
  version = stage.getVersion();
  for (const auto &[id, body] : bodies)
    world.remove(body);
  for (const auto &[a, b] : apart)
    world.setCollision(a, b, true);
  apart = stage.getApart();
  bodies = addStage(world, stage);
}

StageObject *StageBodies::find(const Stage &stage, BodyId body) const {
  for (const auto &[id, own] : bodies)
    if (own == body)
      return stage.find(id);
  return nullptr;
}

BodyId StageBodies::get(const StageObject &object) const {
  const auto found = bodies.find(object.id);
  return found == bodies.end() ? NO_BODY : found->second;
}
