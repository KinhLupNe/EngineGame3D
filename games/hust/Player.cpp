#include "games/hust/Player.h"
#include <algorithm>

static const float STEP = 1.0f / 60; // một bước logic dài bao nhiêu giây
static const float EYE_HEIGHT = 1.62f;
static const float WALK_SPEED = 4.5f; // khối mỗi giây
static const float RUN_SPEED = 7.0f;
static const float FLY_SPEED = 9.0f;
static const float GRAVITY = 28.0f;
static const float JUMP_SPEED = 8.4f; // vừa đủ lên cao 1,25 khối
static const float TURN_SPEED = 0.03f;         // phím mũi tên, radian
static const float MOUSE_SENSITIVITY = 0.003f; // radian mỗi điểm ảnh chuột đi qua
static const float MAX_PITCH = 1.5f;           // gần thẳng đứng, quá nữa là lộn ngược

void Player::init(Camera *cam, const Vec3 &spawn) {
  this->cam = cam;
  this->spawn = spawn;
  body.position = spawn;
  cam->pos = spawn + Vec3(0, EYE_HEIGHT, 0);
}

void Player::update(const Input &input, const Actions &actions, const ObstacleFinder &findObstacles) {
  // 1 nếu giữ phím dương, -1 nếu giữ phím âm, 0 nếu không giữ hoặc giữ cả hai
  const auto axis = [&](Key positive, Key negative) {
    return static_cast<float>(input.isDown(positive) - input.isDown(negative));
  };

  cam->yaw -= axis(Key::Right, Key::Left) * TURN_SPEED + input.getMouseX() * MOUSE_SENSITIVITY;
  cam->pitch += axis(Key::Up, Key::Down) * TURN_SPEED - input.getMouseY() * MOUSE_SENSITIVITY;
  cam->pitch = std::clamp(cam->pitch, -MAX_PITCH, MAX_PITCH);

  if (actions.wasPressed("bật tắt bay"))
    flying = !flying;

  // đi theo hướng nhìn nhưng luôn nằm ngang, ngước lên trời vẫn đi bình thường
  const Vec3 forward(-std::sin(cam->yaw), 0, -std::cos(cam->yaw));
  const Vec3 right(std::cos(cam->yaw), 0, -std::sin(cam->yaw));
  // normalize để đi chéo không nhanh hơn đi thẳng
  const Vec3 direction =
      (forward * actions.axis("tới trước", "lùi lại") + right * actions.axis("sang phải", "sang trái")).normalize();
  const float speed = flying ? FLY_SPEED : actions.isDown("chạy") ? RUN_SPEED : WALK_SPEED;

  // lấy đà và hãm dần cho mượt, trên không thì khó đổi hướng hơn
  const float grip = flying || body.onGround ? 0.25f : 0.06f;
  Vec3 &velocity = body.velocity;
  velocity.x += (direction.x * speed - velocity.x) * grip;
  velocity.z += (direction.z * speed - velocity.z) * grip;
  if (flying) {
    velocity.y += (actions.axis("nhảy, đang bay thì lên", "đang bay thì xuống") * FLY_SPEED - velocity.y) * grip;
  } else {
    if (actions.isDown("nhảy, đang bay thì lên") && body.onGround)
      velocity.y = JUMP_SPEED;
    velocity.y -= GRAVITY * STEP;
  }

  moveBody(body, findObstacles, STEP);
  if (body.position.y < -25) {
    body.position = spawn;
    body.velocity = Vec3();
  }
  cam->pos = body.position + Vec3(0, EYE_HEIGHT, 0);
}
