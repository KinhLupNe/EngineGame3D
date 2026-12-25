#include "games/mat_troi_vo/Foe.h"

const FoeKind &FoeKind::minion() {
  static const FoeKind kind{"Lính Xương", "skeleton_minion.glb", "Skeleton_Blade.gltf", nullptr, 0.76f, 46, 2.9f, 0, 1.5f, false,
                            {{"1H_Melee_Attack_Slice_Diagonal", 1.0f, 15, 2.0f, 4, 2.2f}, {"1H_Melee_Attack_Chop", 1.0f, 19, 2.1f, 5, 2.6f}}};
  return kind;
}

const FoeKind &FoeKind::rogue() {
  static const FoeKind kind{"Trinh Sát Xương", "skeleton_rogue.glb", "Skeleton_Blade.gltf", "Skeleton_Shield_Small_A.gltf", 0.8f, 72, 3.8f, 0, 1.1f, false,
                            {{"1H_Melee_Attack_Slice_Horizontal", 1.15f, 17, 2.1f, 4, 3},
                             {"1H_Melee_Attack_Stab", 1.25f, 16, 2.5f, 4, 4},
                             {"1H_Melee_Attack_Jump_Chop", 1.0f, 26, 2.5f, 7, 5}}};
  return kind;
}

const FoeKind &FoeKind::warden() {
  static const FoeKind kind{"Kẻ Canh Rừng", "skeleton_warrior.glb", "Skeleton_Axe.gltf", nullptr, 1.3f, 420, 3.1f, 70, 1.0f, true,
                            {{"2H_Melee_Attack_Slice", 0.95f, 27, 3.3f, 8, 3},
                             {"2H_Melee_Attack_Chop", 0.95f, 36, 3.5f, 10, 3.5f},
                             {"2H_Melee_Attack_Spin", 1.25f, 24, 3.4f, 9, 2.5f, true}}};
  return kind;
}

static const Color BONE_EYE{255, 120, 50};

Foe::Foe(Realm &realm, const FoeKind &kind, const Vec3 &place, float yaw, uint32_t seed, bool underground)
  : realm(realm), kind(kind), bones(realm.engine.assets.model(kind.file)), trail(realm), home(place), homeFacing(yaw), dice(seed * 2654435761u | 1), health(kind.health) {
  bones.scale = kind.size;
  bones.addTo(realm.scene);
  for (Model &part : bones.getParts()) {
    part.takesDecals = false;
    if (part.name.find("Eyes") != std::string::npos)
      part.color = BONE_EYE;
  }
  gear.reserve(2);
  carry(kind.weapon, "handslot.r");
  if (kind.shield)
    carry(kind.shield, "handslot.l");
  for (const FoeKind::Blow &one : kind.blows)
    strikes.push_back(findStrike(realm.engine.assets.model(kind.file), one.clip));
  if (kind.boss)
    eyes.setRadius(6);
  realm.scene.addLight(&eyes);
  buried = underground;
  summoned = underground;
  rest();
  if (underground) {
    become(State::WAKE);
    bones.replay("Spawn_Ground_Skeletons", 0, 1.5f);
    realm.burst(realm.dust, place, 24);
    realm.sound(realm.wake, place, 0.7f);
  }
}

Foe::~Foe() {
  realm.scene.removeLight(&eyes);
  for (Model &one : gear)
    realm.scene.removeModel(&one);
  bones.removeFrom(realm.scene);
}

float Foe::random(float low, float high) {
  dice ^= dice << 13;
  dice ^= dice >> 17;
  dice ^= dice << 5;
  return low + (high - low) * static_cast<float>(dice >> 8) / 16777216.0f;
}

void Foe::carry(const char *file, const char *slot) {
  if (!file)
    return;
  const auto shape = realm.engine.assets.model(file);
  Model &one = gear.emplace_back(Vec3(), std::make_shared<Mesh>(shape->parts.front().mesh));
  static_cast<Look &>(one) = shape->parts.front().look;
  one.gloss = 0.5f;
  one.takesDecals = false;
  one.name = file;
  one.attachTo(bones.getBone(slot));
  realm.scene.addModel(&one);
}

void Foe::setVisible(bool visible) {
  bones.setVisible(visible);
  for (Model &one : gear)
    one.visible = visible;
}

Vec3 Foe::getPosition() const { return body ? body->getPosition() : bones.position; }

void Foe::become(State next) {
  state = next;
  time = 0;
}

void Foe::rest() {
  Character::Settings settings;
  settings.radius = getRadius();
  settings.height = 1.7f * kind.size / 0.78f;
  settings.group = "quái";
  settings.mass = kind.boss ? 300.0f : 70.0f;
  settings.strength = 300;
  body.reset();
  body = std::make_unique<Character>(realm.physics, home, settings);
  health = kind.health;
  facing = homeFacing;
  cooldown = freeze = flash = wear = 0;
  walk = shove = Vec3();
  canStrike = wantsStrike = landed = second = false;
  become(State::SLEEP);
  setVisible(true);
  bones.play("Skeletons_Inactive_Floor_Pose", 0);
  bones.position = home;
  bones.orientation = Quat::around(Vec3(0, 1, 0), facing + PI);
  bones.update(0);
}

void Foe::rouse() {
  if (state != State::SLEEP)
    return;
  become(State::WAKE);
  bones.replay("Skeletons_Awaken_Floor", 0.1f, 1.35f);
  realm.sound(realm.wake, home, 0.8f, kind.boss ? 0.6f : 1.0f);
  realm.burst(realm.dust, home + Vec3(0, 0.2f, 0), 16);
}

bool Foe::takeSecondWind() {
  if (!kind.boss || second || !isAlive() || health > kind.health / 2)
    return false;
  second = true;
  wantsStrike = false;
  become(State::TAUNT);
  bones.replay("Taunt_Longer", 0.15f, 1.3f);
  realm.sound(realm.growl, getChest(), 1.0f);
  realm.rig.shake(0.5f);
  return true;
}

float Foe::untilHit() const {
  if (state != State::ATTACK || time > strikes[blow].to)
    return -1;
  return (strikes[blow].from - time) / kind.blows[blow].rate;
}

void Foe::reel(float seconds) {
  if (!isAlive())
    return;
  become(State::STAGGER);
  staggerTime = kind.boss ? seconds * 0.8f : seconds;
  wantsStrike = false;
  bones.replay("Hit_B", 0.08f, 0.87f / staggerTime);
}

void Foe::takeHit(float damage, const Vec3 &from, bool heavy) {
  if (!isAlive())
    return;
  if (state == State::SLEEP) { // đang ngủ mà bị chém thì đau gấp đôi
    damage *= 2;
    rouse();
  }
  if (state == State::STAGGER)
    damage *= 1.4f;
  health -= damage;
  flash = 1;
  freeze = heavy ? 0.08f : 0.05f;
  const Vec3 way = flat(getPosition() - from).normalize();
  const Vec3 middle = getChest();
  realm.sound(realm.cut, middle, 0.8f, random(0.85f, 1.15f));
  realm.burst(realm.bones, middle, heavy ? 18 : 9, way + Vec3(0, 0.8f, 0));
  if (health <= 0) {
    health = 0;
    become(State::DEAD);
    wantsStrike = false;
    body.reset();
    bones.play("Death_C_Skeletons", 0.08f, false, kind.boss ? 0.7f : 1.2f);
    realm.burst(realm.bones, middle, 26);
    realm.sound(realm.death, middle, kind.boss ? 1.0f : 0.5f, kind.boss ? 0.8f : 1.5f);
    if (kind.boss)
      realm.rig.shake(0.8f);
    return;
  }
  if (!kind.boss)
    shove = way * (heavy ? 6.0f : 3.0f);
  // Trùm phải ăn đủ đòn mới loạng choạng. Lính thì trúng là khựng, trừ lúc đòn của nó đã vung.
  wear += damage;
  const bool swinging = state == State::ATTACK && time > strikes[blow].from - 0.12f;
  if (state != State::WAKE && state != State::TAUNT && (kind.boss ? wear > kind.poise && !swinging : !swinging)) {
    wear = 0;
    become(State::STAGGER);
    staggerTime = kind.boss ? 1.1f : heavy ? 0.7f : 0.42f;
    wantsStrike = false;
    bones.replay(heavy || kind.boss ? "Hit_B" : "Hit_A", 0.06f, (heavy || kind.boss ? 0.87f : 0.67f) / staggerTime);
  }
}

void Foe::approach(float seconds, const Vec3 &wanted, float rate) {
  walk = walk + (wanted - walk) * (std::min)(1.0f, seconds * 9);
  shove = shove * (std::max)(0.0f, 1 - seconds * 6);
  body->move(walk + shove, 0, seconds);
  (void)rate;
}

void Foe::update(float seconds, Hero &hero, const std::vector<Foe *> &others) {
  if (state == State::GONE)
    return;
  flash = (std::max)(0.0f, flash - seconds * 7);
  const float tempo = second ? 1.22f : 1.0f; // còn nửa máu thì trùm nhanh hẳn lên
  if (freeze > 0) {
    freeze -= seconds;
    seconds = 0;
  }
  time += seconds;
  cooldown -= seconds;
  wear = (std::max)(0.0f, wear - seconds * 6);

  const Vec3 way = flat(hero.getPosition() - getPosition());
  const float far = flatLength(way), size = kind.size / 0.78f;
  const Vec3 toHero = way.normalize();
  Vec3 wanted;
  float eye = 0.35f; // mắt sáng cỡ nào

  if (hero.isDead() && (state == State::CHASE || state == State::WAIT)) {
    wantsStrike = false;
    wanted = Vec3();
    bones.play(kind.boss ? "2H_Melee_Idle" : "Idle_Combat", 0.3f);
    approach(seconds, wanted, 0);
  } else {
    switch (state) {
    case State::SLEEP:
      eye = 0;
      break;
    case State::WAKE:
      eye = (std::min)(0.6f, time * 0.4f);
      if (time > (buried ? 2.4f : 1.75f)) {
        buried = false;
        become(State::CHASE);
        cooldown = random(0.2f, 0.9f);
      }
      break;
    case State::TAUNT:
      eye = 1.5f;
      facing = turnTo(facing, yawOf(toHero), 3, seconds);
      if (time > 2.2f)
        become(State::CHASE);
      break;
    case State::CHASE:
    case State::WAIT: {
      wantsStrike = cooldown <= 0 && far < 9;
      const FoeKind::Blow &next = kind.blows[blow];
      facing = turnTo(facing, yawOf(toHero), 7, seconds);
      if (wantsStrike && canStrike) { // tới lượt mình: xông vào
        if (far < next.reach - 0.35f) {
          become(State::ATTACK);
          landed = false;
          bones.replay(next.clip, 0.12f, next.rate * tempo);
          break;
        }
        wanted = toHero * (kind.speed * tempo);
      } else { // chưa tới lượt: giữ khoảng cách, đi vòng quanh
        const float ring = 3.2f * size + 0.6f;
        untilSwitch -= seconds;
        if (untilSwitch < 0) {
          side = random(-1, 1) > 0 ? 1.0f : -1.0f;
          untilSwitch = random(1.2f, 3.0f);
        }
        const Vec3 across(-toHero.z * side, 0, toHero.x * side);
        if (far > ring + 1.4f)
          wanted = toHero * (kind.speed * (far > 7 ? 1.0f : 0.8f));
        else
          wanted = (across * 0.9f + toHero * std::clamp(far - ring, -1.0f, 1.0f)) * (kind.speed * 0.42f);
      }
      for (const Foe *other : others) { // đừng dồn cục vào nhau
        if (other == this || !other->isAlive())
          continue;
        const Vec3 apart = flat(getPosition() - other->getPosition());
        const float gap = flatLength(apart), need = getRadius() + other->getRadius() + 0.7f;
        if (gap < need && gap > 0.01f)
          wanted = wanted + apart.normalize() * ((need - gap) * 3);
      }
      const float pace = flatLength(getPosition() - home) > 0 ? flatLength(body->getVelocity()) : 0;
      if (pace < 0.35f)
        bones.play(kind.boss ? "2H_Melee_Idle" : "Idle_Combat", 0.2f);
      else if (Vec3::multi(flat(body->getVelocity()), toHero) > pace * 0.6f)
        bones.play(pace / size > 2.4f ? "Running_A" : "Walking_D_Skeletons", 0.2f, true, (std::max)(0.6f, pace / size / (pace / size > 2.4f ? 3.6f : 1.3f)));
      else
        bones.play("Walking_D_Skeletons", 0.2f, true, (std::max)(0.7f, pace / size / 1.2f));
      eye = wantsStrike && canStrike ? 0.8f : 0.4f;
      break;
    }
    case State::ATTACK: {
      const FoeKind::Blow &one = kind.blows[blow];
      const Strike &strike = strikes[blow];
      time += seconds * (one.rate * tempo - 1);
      if (time < strike.from - 0.1f) { // lấy đà: mắt rực lên báo trước, vẫn còn quay theo người chơi
        facing = turnTo(facing, yawOf(toHero), 5, seconds);
        eye = 0.8f + 2.6f * std::clamp(time / strike.from, 0.0f, 1.0f);
      } else {
        eye = 1.4f;
      }
      if (time > strike.from - 0.28f && time < strike.from + 0.05f && far > 1.1f * size)
        wanted = forwardOf(facing) * (one.lunge * tempo);
      if (time >= strike.from && time <= strike.to + 0.03f && !landed) {
        const bool aimed = one.round || std::abs(turnBetween(facing, yawOf(toHero))) < 1.0f;
        if (time - seconds * 2 * one.rate < strike.from)
          realm.sound(kind.boss ? realm.heavySwing : realm.swing, getChest(), 0.5f, kind.boss ? 0.75f : 0.9f);
        if (far < one.reach + 0.25f && aimed && std::abs(hero.getPosition().y - getPosition().y) < 1.8f) {
          const Hero::Outcome outcome = hero.takeHit(one.damage, getPosition(), one.push);
          landed = outcome != Hero::Outcome::MISSED;
          if (outcome == Hero::Outcome::PARRIED) {
            reel(1.7f);
            break;
          }
          if (landed)
            freeze = 0.05f;
        }
      }
      if (kind.boss && blow == 1 && time >= strike.to && time - seconds * one.rate * tempo < strike.to) { // bổ xuống đất
        const Vec3 place = getPosition() + forwardOf(facing) * 2.2f;
        realm.burst(realm.dust, place, 40);
        realm.sound(realm.thud, place, 1.0f);
        realm.rig.shake((std::max)(0.0f, 0.55f - far * 0.04f));
      }
      if (time > (std::min)(strike.length - 0.06f, strike.to + 0.55f)) {
        wantsStrike = false;
        cooldown = kind.rest * random(0.7f, 1.6f) / tempo;
        blow = static_cast<size_t>(random(0, static_cast<float>(kind.blows.size()) - 0.01f));
        become(State::WAIT);
      }
      break;
    }
    case State::STAGGER:
      eye = 0.15f;
      if (time > staggerTime) {
        cooldown = (std::max)(cooldown, random(0.3f, 0.8f));
        become(State::CHASE);
      }
      break;
    case State::DEAD: {
      eye = (std::max)(0.0f, 0.6f - time);
      const float fade = kind.boss ? 3.4f : 2.2f;
      if (time > fade) { // chìm dần, tan thành tàn lửa
        bones.position.y -= seconds * 0.45f;
        if (std::fmod(time, 0.09f) < seconds)
          realm.burst(realm.glitter, bones.position + Vec3(random(-0.6f, 0.6f) * size, 0.5f, random(-0.6f, 0.6f) * size), kind.boss ? 8 : 3);
      }
      if (time > fade + 1.6f) {
        become(State::GONE);
        setVisible(false);
        eyes.setIntensity(0);
        return;
      }
      break;
    }
    case State::GONE:
      break;
    }
    if (body)
      approach(seconds, wanted, 0);
  }

  if (body)
    bones.position = body->getPosition();
  bones.orientation = Quat::around(Vec3(0, 1, 0), facing + PI);
  for (Model &part : bones.getParts()) {
    const bool eyeball = part.name.find("Eyes") != std::string::npos;
    part.glow = eyeball ? eye * 1.2f : flash * 0.9f;
  }
  bones.update(seconds);
  if (seconds > 0)
    trail.update(state == State::ATTACK && time > strikes[blow].from - 0.1f && time < strikes[blow].to + 0.05f, bones.getBone("handslot.r"), 0.3f, 1.25f,
                 {255, 150, 90}, 0.8f);
  const Vec3 head = bones.getBonePosition("head") + forwardOf(facing) * 0.35f;
  eyes.setPosition(head + Vec3(0, 0.25f * size, 0));
  eyes.setIntensity(eye * (kind.boss ? 0.7f : 0.5f));
}
