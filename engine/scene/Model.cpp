#include "engine/scene/Model.h"
#include "engine/scene/Mesh.h"
#include <utility>

Model::Model(std::shared_ptr<Mesh> m) : mesh(std::move(m)) {}
Model::Model(const Vec3& pos): position(pos) {}
Model::Model(const Vec3& pos, std::shared_ptr<Mesh> m): mesh(std::move(m)), position(pos) {}

static Mat4 rotationOf(const Model &model) {
  const Mat4 angles = Mat4::getRotationMatrix(model.rotation);
  return model.orientation.isIdentity() ? angles : model.orientation.toMatrix() * angles;
}

Mat4 Model::getWorldMatrix() const {
  Mat4 res;
  Mat4 P = Mat4::getPositionMatrix(position);
  Mat4 R = rotationOf(*this);
  Mat4 S = Mat4::getScaleMatrix(scale);
  res = P * R * S;
  return getParent() ? getParent()->getWorldMatrix() * res : res;
}

Vec3 Model::getWorldPosition() const {
  if (!getParent())
    return position;
  const Mat4 world = getWorldMatrix();
  return Vec3(world.m[0][3], world.m[1][3], world.m[2][3]);
}

Mat4 Model::getNormalMatrix() const {
  if (getParent()) {
    // cha kéo lệch trục rồi con lại xoay thì không còn tách riêng được, phải tính từ ma trận chung
    const Mat4 world = getWorldMatrix();
    const auto column = [&](int i) { return Vec3(world.m[0][i], world.m[1][i], world.m[2][i]); };
    const Vec3 x = column(1) * column(2), y = column(2) * column(0), z = column(0) * column(1);
    float m[4][4] = {{x.x, y.x, z.x, 0}, {x.y, y.y, z.y, 0}, {x.z, y.z, z.z, 0}, {0, 0, 0, 1}};
    return Mat4(m);
  }
  // Bề mặt bị kéo dài theo trục nào thì pháp tuyến phải co lại theo trục đó.
  // Nhân chéo hai trục còn lại thay cho 1/scale nên không sợ chia cho 0.
  const Vec3 cofactor(scale.y * scale.z, scale.x * scale.z, scale.x * scale.y);
  return rotationOf(*this) * Mat4::getScaleMatrix(cofactor);
}

Color Model::getColor(size_t triangle) const {
  if (triangle >= mesh->triangleColors.size())
    return getLook().color;
  const Color &own = mesh->triangleColors[triangle];
  if (!material)
    return own;
  const auto tint = [](int a, int b) { return static_cast<uint8_t>((a * b + 127) / 255); };
  const Color &over = material->color;
  return {tint(own.r, over.r), tint(own.g, over.g), tint(own.b, over.b)};
}

const Texture *Model::getTexture(size_t triangle) const {
  if (mesh->cornerUVs.size() != mesh->indices.size())
    return nullptr; // lưới không có tọa độ dán
  if (material && material->texture && !material->texture->empty())
    return &material->texture->front();
  if (!mesh->textures)
    return nullptr;
  return &(*mesh->textures)[mesh->triangleTextures.empty() ? 0 : mesh->triangleTextures[triangle]];
}
