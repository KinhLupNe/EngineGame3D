#include "engine/scene/Pick.h"
#include <algorithm>

std::optional<Bounds> boundsOf(const Model &model) {
  if (!model.mesh || model.mesh->vertices.empty())
    return std::nullopt;
  Bounds box{model.mesh->vertices[0].positon, model.mesh->vertices[0].positon};
  for (const Vertex &vertex : model.mesh->vertices) {
    const Vec3 &p = vertex.positon;
    box.min = Vec3((std::min)(box.min.x, p.x), (std::min)(box.min.y, p.y), (std::min)(box.min.z, p.z));
    box.max = Vec3((std::max)(box.max.x, p.x), (std::max)(box.max.y, p.y), (std::max)(box.max.z, p.z));
  }
  return box;
}

Vec3 rayThrough(const Camera &camera, float x, float y) {
  const float high = std::tan(camera.fovY * 0.5f), wide = high * camera.aspect;
  return (camera.getForward() + camera.getRight() * (x * wide) + camera.getUp() * (y * high)).normalize();
}

std::optional<Picked> pickModel(const Scene &scene, const Vec3 &from, const Vec3 &direction) {
  std::optional<Picked> best;
  for (Model *model : scene.get_models()) {
    if (!model->mesh || !model->visible)
      continue;
    const Mat4 world = model->getWorldMatrix();
    const Mesh &mesh = *model->mesh;
    std::vector<Vec3> places;
    places.reserve(mesh.vertices.size());
    for (const Vertex &vertex : mesh.vertices) {
      const Vec4 p = world * Vec4(vertex.positon.x, vertex.positon.y, vertex.positon.z, 1);
      places.emplace_back(p.x, p.y, p.z);
    }
    for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
      const Vec3 &a = places[mesh.indices[k]];
      const Vec3 ab = places[mesh.indices[k + 1]] - a, ac = places[mesh.indices[k + 2]] - a;
      const Vec3 p = direction * ac;
      const float facing = Vec3::multi(ab, p);
      if (facing <= 1e-12f)
        continue; // mặt sau thì mắt không thấy
      const Vec3 d = from - a;
      const float b = Vec3::multi(d, p) / facing;
      const Vec3 q = d * ab;
      const float c = Vec3::multi(direction, q) / facing;
      const float distance = Vec3::multi(ac, q) / facing;
      if (b >= 0 && c >= 0 && b + c <= 1 && distance > 1e-3f && (!best || distance < best->distance))
        best = Picked{model, distance, from + direction * distance, (ab * ac).normalize()};
    }
  }
  return best;
}
