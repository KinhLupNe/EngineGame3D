#include "games/hust/Player.h"
#include <algorithm>

// tính cho mỗi bước logic, một giây có 60 bước
static const float MOVE_SPEED = 0.12f;
static const float TURN_SPEED = 0.03f;       // phím mũi tên, radian
static const float MOUSE_SENSITIVITY = 0.003f; // radian mỗi điểm ảnh chuột đi qua
static const float MAX_PITCH = 1.5f;         // gần thẳng đứng, quá nữa là lộn ngược

void Player::init(Camera *cam) { this->cam = cam; }

void Player::update(const Input &input) {
  // 1 nếu giữ phím dương, -1 nếu giữ phím âm, 0 nếu không giữ hoặc giữ cả hai
  const auto axis = [&](Key positive, Key negative) {
    return static_cast<float>(input.isDown(positive) - input.isDown(negative));
  };

  cam->yaw -= axis(Key::Right, Key::Left) * TURN_SPEED + input.getMouseX() * MOUSE_SENSITIVITY;
  cam->pitch += axis(Key::Up, Key::Down) * TURN_SPEED - input.getMouseY() * MOUSE_SENSITIVITY;
  cam->pitch = std::clamp(cam->pitch, -MAX_PITCH, MAX_PITCH);

  // đi theo hướng nhìn nhưng luôn nằm ngang, ngước lên trời vẫn đi bình thường
  const Vec3 forward(-std::sin(cam->yaw), 0, -std::cos(cam->yaw));
  const Vec3 right(std::cos(cam->yaw), 0, -std::sin(cam->yaw));
  const Vec3 direction = forward * axis(Key::W, Key::S) + right * axis(Key::D, Key::A) +
                         Vec3(0, 1, 0) * axis(Key::Space, Key::Shift);
  const float length = std::sqrt(Vec3::multi(direction, direction));
  if (length > 0) // chia độ dài để đi chéo không nhanh hơn đi thẳng
    cam->pos = cam->pos + direction * (MOVE_SPEED / length);
}
