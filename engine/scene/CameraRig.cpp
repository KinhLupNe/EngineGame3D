#include "engine/scene/CameraRig.h"
#include <algorithm>
#include <cmath>

void CameraRig::Spring::follow(float target, float time, float seconds) {
  if (time <= 0) {
    jump(target);
    return;
  }
  // lò xo giảm chấn tới hạn: x(t) = đích + (d + (v + k d) t) e^(-k t)
  const float k = 2 / time;
  const float d = value - target;
  const float c = (speed + k * d) * seconds;
  const float decay = std::exp(-k * seconds);
  value = target + (d + c) * decay;
  speed = (speed - k * c) * decay;
}

void CameraRig::turn(float yawChange, float pitchChange) {
  yaw += yawChange / lens.value;
  pitch = std::clamp(pitch + pitchChange / lens.value, -maxPitch, maxPitch);
}

void CameraRig::lookAt(const Vec3 &from, const Vec3 &point) {
  const Vec3 d = point - from;
  yaw = std::atan2(-d.x, -d.z);
  pitch = std::clamp(std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)), -maxPitch, maxPitch);
}

void CameraRig::shake(float strength) { trauma = std::clamp(trauma + strength, 0.0f, 1.0f); }

// dao động êm nhưng không lặp lại đều đều, từ -1 tới 1
static float wobble(float time, float seed) {
  return (std::sin(time * 31 + seed) + std::sin(time * 47.3f + seed * 2.7f) +
          std::sin(time * 19.7f + seed * 5.1f)) / 3;
}

void CameraRig::update(Camera &camera, const Vec3 &target, float seconds,
                       const FreePath &freePath) {
  if (!placed) {
    placed = true;
    x.jump(target.x), y.jump(target.y), z.jump(target.z);
    back.jump(distance), lens.jump(zoom);
    shownBack = distance;
  }
  x.follow(target.x, followTime, seconds);
  y.follow(target.y, followTime, seconds);
  z.follow(target.z, followTime, seconds);
  back.follow(distance, zoomTime, seconds);
  lens.follow(zoom, zoomTime, seconds);

  // đi từ from tới to, vướng thì dừng trước chỗ vướng
  const auto reach = [&](const Vec3 &from, const Vec3 &to) {
    const Vec3 path = to - from;
    const float length = std::sqrt(Vec3::multi(path, path));
    if (!freePath || length < 1e-4f)
      return to;
    const Vec3 direction = path * (1 / length);
    return from + direction * freePath(from, direction, length);
  };

  camera.yaw = yaw;
  camera.pitch = pitch;
  camera.roll = 0;
  const Vec3 forward = camera.getForward();

  // Càng gần góc thứ nhất thì càng bám sát, vì mắt mình mà trễ so với người là chóng mặt
  const float behind = std::clamp(back.value, 0.0f, 1.0f);
  Vec3 eye = reach(target, target + (Vec3(x.value, y.value, z.value) - target) * behind);
  eye = reach(eye, eye + (camera.getRight() * shoulder.x + Vec3(0, shoulder.y, 0) +
                          forward * shoulder.z) * behind);

  // Vướng tường thì tiến lên ngay lập tức, hết vướng mới từ từ lùi ra
  const float wanted = (std::max)(0.0f, back.value);
  const float allowed = freePath && wanted > 0 ? freePath(eye, forward * -1, wanted) : wanted;
  shownBack = (std::min)(allowed, shownBack + returnSpeed * seconds +
                                      (std::max)(0.0f, back.speed) * seconds);
  camera.pos = eye - forward * shownBack;

  camera.fovY = 2 * std::atan(std::tan(fieldOfView / 2) / lens.value);

  // bình phương để rung nhẹ thì rất nhẹ, rung mạnh thì ra mạnh
  shakeClock += seconds;
  const float amount = trauma * trauma * shakeAngle / lens.value;
  camera.yaw += amount * wobble(shakeClock, 1);
  camera.pitch += amount * wobble(shakeClock, 2);
  camera.roll = amount * wobble(shakeClock, 3);
  trauma = (std::max)(0.0f, trauma - seconds / shakeTime);
}
