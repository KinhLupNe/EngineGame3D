/**
 * @file Gadgets.h
 * @brief Các món trên đường đua: bệ di động, gạch sụp, gạch chớp tắt, thanh quay, búa lắc, đá lăn, bệ nhún
 */
#ifndef LEO_MAY_GADGETS_H
#define LEO_MAY_GADGETS_H
#include "engine/physics/Physics.h"
#include "engine/scene/Scene.h"
#include "modules/craft/Shapes.h"
#include <functional>
#include <optional>

static const float PI = 3.14159265f;

// người chơi, theo cách các món nhìn thấy
struct Runner {
  Vec3 feet;
  bool grounded = false;
};

// Bị đánh trúng thì văng về phía này. y là tốc độ hất lên.
using Knock = std::optional<Vec3>;

class Gadget {
public:
  virtual ~Gadget() = default;

  // clock: giây của ván chơi. Gọi trước khi vật lý chạy.
  virtual void update(float clock, float step, const Runner &runner) = 0;

  // chạm vào người đứng ở feet lúc clock không
  virtual Knock touch(float, const Vec3 &) const { return std::nullopt; }

  // nằm ở đâu, để ở xa quá thì khỏi chạy. Không trả lời là lúc nào cũng phải chạy.
  virtual const Vec3 *where() const { return nullptr; }

  // để máy tự chơi biết đường: món này nhảy qua được không, hay phải đứng chờ
  virtual bool canJumpOver() const { return false; }
};

// ---------------------------- chỗ đứng ----------------------------

// Bệ chạy theo một đường, chở người đứng trên
class Mover : public Gadget {
private:
  std::function<Vec3(float)> path;

public:
  Model model;

  Mover(Scene &scene, PhysicsWorld &world, std::shared_ptr<Mesh> mesh, const Vec3 &size, std::function<Vec3(float)> path)
    : path(std::move(path)), model(this->path(0), std::move(mesh)) {
    BodySettings settings;
    settings.motion = Motion::GUIDED;
    world.attach(world.add(Shape::box(size), model.position, {}, settings), model);
    model.name = "bệ di động";
    scene.addModel(&model);
  }

  const Vec3 *where() const override { return &model.position; }
  void update(float clock, float, const Runner &) override { model.position = path(clock); }
};

// Gạch đứng lên một lúc thì rung rồi rơi, lát sau mọc lại
class Crumble : public Gadget {
private:
  PhysicsWorld &world;
  Vec3 home, size;
  BodyId body = NO_BODY;
  float touched = -1; // bao lâu rồi kể từ lúc bị giẫm, âm là chưa

  void grow() {
    BodySettings settings;
    settings.motion = Motion::FIXED;
    body = world.add(Shape::box(size), home, {}, settings);
  }

public:
  static constexpr float HOLD = 0.75f, GONE = 3.2f;
  Model model;
  bool justFell = false; // bước này vừa vỡ, để game rắc mảnh ra

  const Vec3 &getHome() const { return home; }
  const Vec3 &getSize() const { return size; }

  Crumble(Scene &scene, PhysicsWorld &world, std::shared_ptr<Mesh> mesh, const Vec3 &center, const Vec3 &size)
    : world(world), home(center), size(size), model(center, std::move(mesh)) {
    grow();
    model.name = "gạch sụp";
    scene.addModel(&model);
  }

  bool isWhole() const { return touched < 0; }

  void update(float, float step, const Runner &runner) override {
    justFell = false;
    if (touched < 0) {
      const Vec3 d = runner.feet - home;
      if (runner.grounded && std::abs(d.x) < size.x / 2 + 0.3f && std::abs(d.z) < size.z / 2 + 0.3f && std::abs(d.y - size.y / 2) < 0.35f)
        touched = 0;
      return;
    }
    touched += step;
    if (touched < HOLD) {
      const float shiver = 0.05f * touched / HOLD;
      model.position = home + Vec3(std::sin(touched * 70) * shiver, 0, std::sin(touched * 83) * shiver);
    } else if (touched < GONE) {
      if (body != NO_BODY) {
        world.remove(body);
        body = NO_BODY;
        justFell = true;
      }
      const float fall = touched - HOLD;
      model.position = home - Vec3(0, 11 * fall * fall, 0);
      model.orientation = Quat::around(Vec3(1, 0, 0.6f), fall * 1.4f);
      model.visible = fall < 1.6f;
    } else {
      if (body == NO_BODY)
        grow();
      const float back = smoothStep((touched - GONE) / 0.3f);
      model.visible = true;
      model.position = home;
      model.orientation = Quat();
      model.scale = Vec3(back, back, back);
      if (back >= 1)
        touched = -1;
    }
  }
};

// Gạch pha lê chớp tắt theo nhịp, hai nhóm xen kẽ nhau
class Blink : public Gadget {
private:
  PhysicsWorld &world;
  Vec3 center, size;
  float shift;
  BodyId body = NO_BODY;

public:
  static constexpr float PERIOD = 3.4f, SOLID = 2.1f;
  Model model;

  Blink(Scene &scene, PhysicsWorld &world, std::shared_ptr<Mesh> mesh, const Vec3 &center, const Vec3 &size, float shift, const Color &color)
    : world(world), center(center), size(size), shift(shift), model(center, std::move(mesh)) {
    model.color = color;
    model.name = "gạch chớp tắt";
    scene.addModel(&model);
  }

  float phase(float clock) const { return std::fmod(clock + shift, PERIOD); }

  // còn đứng được ít nhất bấy lâu nữa
  bool lasts(float clock, float seconds) const { return phase(clock) < SOLID - seconds; }

  void update(float clock, float, const Runner &) override {
    const float now = phase(clock);
    const bool solid = now < SOLID;
    if (solid && body == NO_BODY) {
      BodySettings settings;
      settings.motion = Motion::FIXED;
      body = world.add(Shape::box(size), center, {}, settings);
    } else if (!solid && body != NO_BODY) {
      world.remove(body);
      body = NO_BODY;
    }
    const bool warning = solid && now > SOLID - 0.6f && std::fmod(now, 0.2f) < 0.1f; // sắp tắt thì nhấp nháy
    model.refraction = solid ? 0 : 1.02f; // tắt thì chỉ còn cái bóng trong mờ
    model.glow = solid && !warning ? 0.75f : 0.1f;
    model.castsShadow = solid;
  }
};

// ---------------------------- thứ cản đường ----------------------------

// Thanh gỗ quay quanh cột, nhảy qua
// Cũng là một vật thật nên hất văng mọi quả cầu trên sân, còn người thì tính riêng bằng touch
class Spinner : public Gadget {
private:
  Vec3 center; // giữa thanh
  float length, speed, start;

  float angle(float clock) const { return start + clock * speed; }

public:
  Model model;

  Spinner(Scene &scene, PhysicsWorld &world, std::shared_ptr<Mesh> mesh, const Vec3 &center, float length, float speed, float start = 0)
    : center(center), length(length), speed(speed), start(start), model(center, std::move(mesh)) {
    model.name = "thanh quay";
    scene.addModel(&model);
    BodySettings settings;
    settings.motion = Motion::GUIDED;
    settings.group = "thanh quay";
    world.attach(world.add(Shape::box(Vec3(length, 0.34f, 0.34f)), center, {}, settings), model);
  }

  const Vec3 *where() const override { return &center; }
  void update(float clock, float, const Runner &) override { model.orientation = Quat::around(Vec3(0, 1, 0), angle(clock)); }

  Knock touch(float clock, const Vec3 &feet) const override {
    if (feet.y > center.y + 0.2f || feet.y + 1.7f < center.y - 0.2f)
      return std::nullopt;
    const float a = angle(clock);
    const Vec3 along(std::cos(a), 0, -std::sin(a)), across(-along.z, 0, along.x);
    const Vec3 d = feet - center;
    const float far = Vec3::multi(d, along), side = Vec3::multi(d, across);
    if (std::abs(far) > length / 2 || std::abs(side) > 0.55f)
      return std::nullopt;
    // thanh đang quét về phía nào thì hất về phía đó
    const float push = (speed > 0 ? -1.0f : 1.0f) * (far > 0 ? 1.0f : -1.0f);
    return across * (push * 7.5f) + Vec3(0, 5.5f, 0);
  }

  bool canJumpOver() const override { return true; }
};

// Búa lắc ngang qua cầu, phải canh lúc nó sang bên kia
class Hammer : public Gadget {
private:
  Vec3 pivot;
  float length, swing, speed, start;

public:
  static constexpr float RADIUS = 1.05f;
  Model model;

  Hammer(Scene &scene, std::shared_ptr<Mesh> mesh, const Vec3 &pivot, float length, float swing, float speed, float start)
    : pivot(pivot), length(length), swing(swing), speed(speed), start(start), model(pivot, std::move(mesh)) {
    model.name = "búa lắc";
    scene.addModel(&model);
  }

  float angle(float clock) const { return swing * std::sin(clock * speed + start); }

  Vec3 ball(float clock) const { return pivot + Vec3(std::sin(angle(clock)), -std::cos(angle(clock)), 0) * length; }

  const Vec3 *where() const override { return &pivot; }
  void update(float clock, float, const Runner &) override { model.orientation = Quat::around(Vec3(0, 0, 1), angle(clock)); }

  Knock touch(float clock, const Vec3 &feet) const override {
    const Vec3 d = feet + Vec3(0, 0.9f, 0) - ball(clock);
    if (lengthOf(Vec3(d.x, d.y * 0.6f, d.z)) > RADIUS + 0.4f)
      return std::nullopt;
    const float way = std::cos(clock * speed + start) > 0 ? 1.0f : -1.0f;
    return Vec3(way * 10, 6, 0);
  }
};

// Đá tròn lăn xuống dốc, hết dốc thì quay lại đầu
class Boulder : public Gadget {
private:
  Vec3 top, bottom, edge; // lăn từ đỉnh xuống chân dốc, chạy tiếp trên sàn tới mép rồi mới rơi
  float radius, speed, start, lap;

  float gone(float clock) const { return std::fmod(clock * speed + start, lap); }

public:
  Model model;

  Boulder(Scene &scene, std::shared_ptr<Mesh> mesh, const Vec3 &top, const Vec3 &bottom, const Vec3 &edge, float radius, float speed, float start, float lap)
    : top(top), bottom(bottom), edge(edge), radius(radius), speed(speed), start(start), lap(lap), model(top, std::move(mesh)) {
    model.name = "đá lăn";
    scene.addModel(&model);
  }

  Vec3 place(float clock) const {
    const float went = gone(clock), slope = lengthOf(bottom - top), flat = lengthOf(edge - bottom);
    if (went < slope)
      return blend(top, bottom, went / slope);
    if (went < slope + flat)
      return blend(bottom, edge, (went - slope) / flat);
    const float fallen = (went - slope - flat) / speed;
    return edge + (edge - bottom).normalize() * (fallen * speed) - Vec3(0, 9 * fallen * fallen, 0);
  }

  void update(float clock, float, const Runner &) override {
    model.position = place(clock);
    const Vec3 way = (bottom - top).normalize();
    model.orientation = Quat::around(Vec3(0, 1, 0) * way, gone(clock) / radius);
    const float grown = smoothStep(gone(clock) / 1.5f);
    model.scale = Vec3(grown, grown, grown);
  }

  Knock touch(float clock, const Vec3 &feet) const override {
    const Vec3 d = feet + Vec3(0, 0.6f, 0) - place(clock);
    if (lengthOf(d) > radius + 0.4f)
      return std::nullopt;
    const Vec3 way = (bottom - top).normalize();
    return Vec3(way.x * 9, 5, way.z * 9);
  }

  bool canJumpOver() const override { return true; }
};
#endif
