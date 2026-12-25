/**
 * @file Hero.h
 * @brief Hiệp sĩ của người chơi: chạy, nhảy, chém ba nhát liền, lăn né, giơ khiên, uống thuốc
 */
#ifndef HERO_H
#define HERO_H
#include "games/mat_troi_vo/Realm.h"
#include <array>
#include <memory>

class Foe;

// Bước này muốn làm gì. Người chơi hay máy tự chơi đều điền vào đây.
struct Intent {
  Vec3 move; // hướng trong thế giới, dài nhất là 1
  bool attack = false, block = false, dodge = false, jump = false, drink = false;
};

class Hero {
public:
  enum class Act { FREE, ATTACK, DODGE, HURT, DRINK, DEAD };
  enum class Outcome { MISSED, PARRIED, BLOCKED, HIT };
  static constexpr float FULL = 100;

private:
  Realm &realm;
  std::unique_ptr<Character> body;
  AnimatedModel knight;
  PointLight glow{Vec3(), 5, Vec3(1, 0.7f, 0.3f), 0};
  SwingTrail trail;
  Decal shadow;

  struct Blow {
    const char *clip;
    float rate, damage, reach, cost;
    Strike strike;
  };
  std::array<Blow, 3> blows{{{"1H_Melee_Attack_Slice_Diagonal", 1.55f, 18, 2.15f, 13, {}},
                             {"1H_Melee_Attack_Slice_Horizontal", 1.6f, 18, 2.15f, 13, {}},
                             {"1H_Melee_Attack_Chop", 1.35f, 32, 2.35f, 18, {}}}};

  Act act = Act::FREE;
  float time = 0;      // của việc đang làm, tính theo giây trong động tác
  int combo = 0;
  bool queued = false; // đã bấm nhát kế tiếp
  std::vector<const Foe *> struck; // nhát này đã trúng ai rồi
  Vec3 walk, shove, dodgeWay;
  float facing = 0, tired = 0, freeze = 0, flash = 0, airTime = 0, blockTime = 0, sinceJump = 9;
  bool guarding = false, drank = false, swung = false;

  void swing(int number, const std::vector<Foe *> &foes);

  void hitFoes(const Blow &blow, const std::vector<Foe *> &foes);

  void spend(float amount);

  void animate(float seconds, const Foe *target);

public:
  float health = FULL, stamina = FULL;
  int flasks = 3, mostFlasks = 3;
  bool blazing = false; // đã có mảnh hổ phách: lưỡi kiếm cháy sáng
  int falls = 0;

  Hero(Realm &realm, const Vec3 &place);

  void update(float seconds, const Intent &intent, const std::vector<Foe *> &foes, const Foe *target);

  // Bị đánh. parry: khiên vừa giơ đúng lúc.
  Outcome takeHit(float damage, const Vec3 &from, float push);

  // về chỗ này, khỏe lại hẳn
  void rise(const Vec3 &place, float yaw);

  void refill();

  // làm một động tác khi không ai điều khiển: vui mừng, nhặt đồ
  void perform(const std::string &clip) { knight.play(clip, 0.25f, false); }

  // chỉ cập nhật hình, cho màn hình đầu và lúc diễn cảnh
  void idle(float seconds);

  Vec3 getPosition() const { return body->getPosition(); }
  Vec3 getVelocity() const { return body->getVelocity(); }
  Vec3 getChest() const { return body->getPosition() + Vec3(0, 0.95f, 0); }
  float getFacing() const { return facing; }
  void setFacing(float yaw) { facing = yaw; }
  bool isDead() const { return act == Act::DEAD; }
  bool isFree() const { return act == Act::FREE; }
  bool isGuarding() const { return guarding; }
  float getDeadTime() const { return act == Act::DEAD ? time : 0; }
  Act getAct() const { return act; }
  BodyId getBody() const { return body->getBody(); }
  AnimatedModel &getModel() { return knight; }
};
#endif
