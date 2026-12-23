#include "engine/scene/Camera.h"

Camera::Camera(Vec3 pos, float yaw, float pitch, float zNear, float zFar,
               float aspect, float fovY)
    : pos(pos), yaw(yaw), pitch(pitch), zNear(zNear), zFar(zFar),
      aspect(aspect), fovY(fovY) {}

// phải và lên khi chưa nghiêng đầu
static Vec3 levelRight(const Vec3 &forward) { return (forward * Vec3(0, 1, 0)).normalize(); }

Vec3 Camera::getRight() const {
  const Vec3 forward = getForward(), right = levelRight(forward);
  if (roll == 0)
    return right;
  return right * std::cos(roll) - right * forward * std::sin(roll);
}

Vec3 Camera::getUp() const {
  const Vec3 forward = getForward(), right = levelRight(forward);
  if (roll == 0)
    return right * forward;
  return right * forward * std::cos(roll) + right * std::sin(roll);
}

Mat4 Camera::getViewMatrix() const {
  return Mat4::lookAt(pos, pos + getForward(), getUp().normalize());
}

Mat4 Camera::getProjectionMatrix() const {
  float top = tanf(fovY * 0.5f) * zNear; // half height at near plane
  float right = top * aspect;            // half width
  float left = -right;
  float bottom = -top;
  return Mat4::persentive(zNear, zFar, right, left, top, bottom);
}

Vec3 Camera::getForward() const {
  Vec3 forward{
      std::cos(pitch) * std::sin(-yaw), std::sin(pitch),
      -std::cos(pitch) * std::cos(-yaw) // dấu + ở đây
  };
  forward = forward.normalize();
  return forward;
}
