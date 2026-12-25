/**
 * @file Foe.h
 * @brief Quái xương: ngủ, tỉnh dậy, áp sát, đứng vờn chờ lượt, ra đòn có báo trước, loạng choạng, tan thành tro
 * @detail Cả bầy chỉ một hai con được đánh cùng lúc, số còn lại vờn quanh. Main phát lượt bằng canStrike.
 */
#ifndef FOE_H
#define FOE_H
#include "games/mat_troi_vo/Hero.h"

struct FoeKind {
  struct Blow {
    const char *clip;
    float rate, damage, reach, push;
    float lunge = 0; // lao tới trước bao nhiêu mét mỗi giây lúc ra đòn
    bool round = false; // quét cả vòng, đứng sau lưng cũng trúng
  };
  const char *name, *file, *weapon, *shield; // weapon, shield trống là tay không
  float size, health, speed, poise;
  float rest;  // nghỉ giữa hai lượt đánh, giây
  bool boss = false;
  std::vector<Blow> blows;

  static const FoeKind &minion();
  static const FoeKind &rogue();
  static const FoeKind &warden(); // Kẻ Canh Rừng
};

class Foe {
public:
  enum class State { SLEEP, WAKE, CHASE, WAIT, ATTACK, STAGGER, TAUNT, DEAD, GONE };

private:
  Realm &realm;
  const FoeKind &kind;
  std::unique_ptr<Character> body;
  AnimatedModel bones;
  std::vector<Model> gear; // vũ khí, khiên
  std::vector<Strike> strikes; // khớp với kind.blows
  SwingTrail trail;
  PointLight eyes{Vec3(), 3.5f, Vec3(1, 0.35f, 0.1f), 0};

  State state = State::SLEEP;
  float time = 0;
  Vec3 home, walk, shove;
  float homeFacing = 0, facing = 0;
  float cooldown = 0, freeze = 0, flash = 0, wear = 0, side = 1, untilSwitch = 0, staggerTime = 0;
  size_t blow = 0;
  bool landed = false, wantsStrike = false, second = false, buried = false;
  uint32_t dice;

  float random(float low, float high);

  void become(State next);

  void carry(const char *file, const char *slot);

  void approach(float seconds, const Vec3 &wanted, float rate);

public:
  float health;
  bool canStrike = false; // main cho phép ra đòn
  bool summoned = false;  // do trùm gọi lên, chết rồi thì thôi

  Foe(Realm &realm, const FoeKind &kind, const Vec3 &place, float yaw, uint32_t seed, bool underground = false);

  ~Foe();

  Foe(const Foe &) = delete;
  Foe &operator=(const Foe &) = delete;

  void update(float seconds, Hero &hero, const std::vector<Foe *> &others);

  void takeHit(float damage, const Vec3 &from, bool heavy);

  // bị đỡ đúng lúc: mất đà
  void reel(float seconds);

  void rouse(); // đánh thức ngay

  void rest(); // về chỗ cũ, đầy máu, ngủ tiếp

  void setVisible(bool visible);

  const FoeKind &getKind() const { return kind; }
  State getState() const { return state; }
  Vec3 getPosition() const;
  Vec3 getChest() const { return getPosition() + Vec3(0, 1.0f * kind.size / 0.78f, 0); }
  const Vec3 &getHome() const { return home; }
  float getRadius() const { return 0.38f * kind.size / 0.78f; }
  float getFacing() const { return facing; }
  float getHealthShare() const { return health / kind.health; }
  bool isAlive() const { return state != State::DEAD && state != State::GONE; }
  bool isFighting() const { return isAlive() && state != State::SLEEP; }
  bool isStriking() const { return state == State::ATTACK; }
  bool wants() const { return wantsStrike; }
  // còn bao nhiêu giây nữa thì đòn chạm, âm là không có đòn nào. Cho máy tự chơi biết mà né.
  float untilHit() const;
  bool takeSecondWind(); // trùm vừa còn nửa máu, chỉ trả về true đúng một lần
};
#endif
