#include "engine/scene/Model.h"
#include "engine/scene/Mesh.h"
#include <utility>

Model::Model() = default;
Model::~Model() = default;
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
  return res;
}

Mat4 Model::getNormalMatrix() const {
  // Bề mặt bị kéo dài theo trục nào thì pháp tuyến phải co lại theo trục đó.
  // Nhân chéo hai trục còn lại thay cho 1/scale nên không sợ chia cho 0.
  const Vec3 cofactor(scale.y * scale.z, scale.x * scale.z, scale.x * scale.y);
  return rotationOf(*this) * Mat4::getScaleMatrix(cofactor);
}
