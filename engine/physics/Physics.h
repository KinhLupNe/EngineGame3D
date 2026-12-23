/**
 * @file Physics.h
 * @brief Hệ thống vật lý: vật rơi, nảy, lăn, đổ, chồng lên nhau, bản lề, nhân vật đi trên dốc
 * @detail Bên dưới dùng Jolt Physics, nhưng game chỉ gọi các hàm ở đây.
 */
#ifndef PHYSICS_H
#define PHYSICS_H
#include "engine/math/Math.h"
#include "engine/math/Quat.h"
#include "engine/render/Line.h"
#include "engine/scene/Model.h"
#include <memory>
#include <optional>
#include <vector>

using BodyId = uint32_t;
constexpr BodyId NO_BODY = 0xFFFFFFFF;

// Hình dùng để tính va chạm, tâm nằm ở giữa. Hình trụ và viên nhộng đứng theo trục y.
struct Shape {
  enum class Kind { BOX, SPHERE, CYLINDER, CAPSULE, MESH };
  Kind kind = Kind::BOX;
  Vec3 size;
  const Mesh *mesh = nullptr;

  static Shape box(const Vec3 &size) { return {Kind::BOX, size}; }

  static Shape sphere(float radius) { return {Kind::SPHERE, Vec3(radius, 0, 0)}; }

  static Shape cylinder(float radius, float height) {
    return {Kind::CYLINDER, Vec3(radius, height, 0)};
  }

  // height tính cả hai đầu tròn
  static Shape capsule(float radius, float height) {
    return {Kind::CAPSULE, Vec3(radius, height, 0)};
  }

  // hình bất kỳ theo từng tam giác, ví dụ địa hình. Chỉ dùng cho vật đứng yên.
  static Shape triangles(const Mesh &mesh) { return {Kind::MESH, Vec3(), &mesh}; }
};

enum class Motion {
  FIXED,  // đứng yên mãi: sàn, tường
  FREE,   // chịu trọng lực và va đập
  GUIDED  // game tự lái bằng moveTo, đẩy được vật khác: thang máy, cửa tự động
};

struct BodySettings {
  Motion motion = Motion::FREE;
  float mass = 0;        // kg, 0 là tự tính theo thể tích, nặng cỡ gỗ
  float friction = 0.6f; // 0 trơn như băng, 1 rất nhám
  float bounce = 0;      // 0 không nảy, 1 nảy mãi
};

class PhysicsWorld {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;
  friend class Character;

public:
  // gravity tính bằng m/s mỗi giây
  explicit PhysicsWorld(const Vec3 &gravity = Vec3(0, -9.81f, 0));

  ~PhysicsWorld();

  // chạy một bước, xong thì mọi model đã gắn tự nằm đúng chỗ
  void step(float seconds);

  // ---------------- vật thể ----------------

  BodyId add(const Shape &shape, const Vec3 &position, const Quat &orientation = {},
             const BodySettings &settings = {});

  // gỡ luôn các khớp nối với nó
  void remove(BodyId body);

  // Model đi theo vật từ giờ trở đi. Dời model bằng tay thì vật cũng dời theo ở bước sau, model bị
  // hủy thì vật tự thôi ghi vào nó.
  void attach(BodyId body, Model &model);

  Vec3 getPosition(BodyId body) const;

  Quat getOrientation(BodyId body) const;

  Vec3 getVelocity(BodyId body) const;

  void setVelocity(BodyId body, const Vec3 &velocity);

  // đẩy một phát, impulse = khối lượng x vận tốc muốn thêm
  void push(BodyId body, const Vec3 &impulse);

  // đẩy vào một điểm trên vật, lệch tâm thì vật xoay
  void push(BodyId body, const Vec3 &impulse, const Vec3 &point);

  // chỉ cho vật GUIDED: đi tới đó trong đúng seconds giây
  void moveTo(BodyId body, const Vec3 &position, const Quat &orientation, float seconds);

  // ---------------- khớp nối, a = NO_BODY là nối vào thế giới ----------------

  // bản lề: b xoay quanh trục axis đi qua điểm point, như cánh cửa
  void addHinge(BodyId a, BodyId b, const Vec3 &point, const Vec3 &axis);

  // khớp cầu: b đung đưa tự do quanh point, như quả lắc
  void addBallJoint(BodyId a, BodyId b, const Vec3 &point);

  // ---------------- hỏi thế giới ----------------

  struct RayResult {
    BodyId body;
    Vec3 point, normal;
    float distance;
  };

  // direction phải dài 1, ignore là vật mà tia đi xuyên qua
  std::optional<RayResult> castRay(const Vec3 &origin, const Vec3 &direction, float maxDistance,
                                   BodyId ignore = NO_BODY) const;

  // Như castRay nhưng là một quả cầu bay đi, distance là quãng đường tâm cầu đi được.
  // fixedOnly: chỉ tính tường, sàn, bỏ qua đồ vật di chuyển được.
  std::optional<RayResult> castSphere(const Vec3 &origin, const Vec3 &direction, float radius,
                                      float maxDistance, BodyId ignore = NO_BODY,
                                      bool fixedOnly = false) const;

  struct Contact {
    BodyId a, b;
    Vec3 point;
    float speed; // hai vật lao vào nhau nhanh cỡ nào, dùng để chọn tiếng va to nhỏ
  };

  // những cú chạm mới xảy ra trong bước vừa rồi
  const std::vector<Contact> &getContacts() const;

  // số vật còn đang động đậy, vật nằm yên thì gần như không tốn gì
  int getAwakeCount() const;

  // Khung va chạm của mọi vật ở gần center, để nhìn xem có khớp với hình không. Xám là đứng yên,
  // xanh lá là đang chuyển động, xanh dương là đã ngủ, vàng là do game lái, cam là khớp nối.
  //   if (engine.debug) engine.render.setDebugLines(physics->debugLines(camera.pos, 30));
  std::vector<Line> debugLines(const Vec3 &center, float radius) const;
};

// Nhân vật do người chơi điều khiển: không ngã, leo được bậc thấp và dốc vừa,
// đẩy được đồ vật. Phải bị hủy trước PhysicsWorld.
class Character {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  struct Settings {
    float radius = 0.3f;
    float height = 1.8f;
    float mass = 70;
    float maxSlope = 0.87f;  // dốc hơn góc này (radian) thì trượt xuống, mặc định 50 độ
    float stepHeight = 0.4f; // bậc cao tới đây thì tự bước lên
    float strength = 200;    // đẩy đồ vật mạnh cỡ nào, tính bằng newton
  };

  // position là điểm giữa hai bàn chân
  Character(PhysicsWorld &world, const Vec3 &position, const Settings &settings);

  Character(PhysicsWorld &world, const Vec3 &position) : Character(world, position, Settings()) {}

  ~Character();

  // walk: vận tốc muốn đi, chỉ tính x và z. jump: vận tốc bật lên, 0 là không nhảy.
  // Trọng lực được tính sẵn bên trong.
  void move(const Vec3 &walk, float jump, float seconds);

  void teleport(const Vec3 &position);

  Vec3 getPosition() const;

  Vec3 getVelocity() const;

  bool isOnGround() const;

  // thân của nhân vật trong thế giới, đưa vào castRay để tia không trúng chính mình
  BodyId getBody() const;
};
#endif
