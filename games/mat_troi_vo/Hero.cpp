#include "games/mat_troi_vo/Hero.h"
#include "games/mat_troi_vo/Foe.h"

static const float RUN = 4.8f, JUMP = 7.0f, DODGE_TIME = 0.42f;

Hero::Hero(Realm &realm, const Vec3 &place) : realm(realm), knight(realm.engine.assets.model("knight.glb")), trail(realm) {
  Character::Settings settings;
  settings.radius = 0.32f;
  settings.height = 1.6f;
  settings.group = "người";
  settings.strength = 900; // đủ sức đẩy khối thủy tinh
  body = std::make_unique<Character>(realm.physics, place, settings);
  knight.scale = 0.78f;
  for (const char *spare : {"1H_Sword_Offhand", "2H_Sword", "Badge_Shield", "Rectangle_Shield", "Spike_Shield"})
    knight.showPart(spare, false);
  knight.getPart("1H_Sword").gloss = 0.8f;
  knight.addTo(realm.scene);
  for (Model &part : knight.getParts())
    part.takesDecals = false;
  for (Blow &blow : blows)
    blow.strike = findStrike(realm.engine.assets.model("knight.glb"), blow.clip);

  realm.scene.addLight(&glow);

  std::vector<Texel> round;
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 32; x++) {
      const float dx = (x + 0.5f) / 16 - 1, dy = (y + 0.5f) / 16 - 1;
      round.push_back({{16, 16, 26}, static_cast<uint8_t>(std::clamp((0.95f - std::sqrt(dx * dx + dy * dy)) * 2, 0.0f, 1.0f) * 170)});
    }
  shadow.texture = onePicture(Texture(32, std::move(round)));
  realm.scene.addDecal(&shadow);
}

void Hero::spend(float amount) {
  stamina = (std::max)(0.0f, stamina - amount);
  tired = 0.55f; // nghỉ chừng này rồi mới hồi
}

void Hero::refill() {
  health = stamina = FULL;
  flasks = mostFlasks;
}

void Hero::rise(const Vec3 &place, float yaw) {
  body->teleport(place);
  act = Act::FREE;
  time = tired = freeze = flash = 0;
  walk = shove = Vec3();
  facing = yaw;
  guarding = queued = false;
  knight.stopOver(0);
  knight.play("Idle", 0);
  refill();
}

Hero::Outcome Hero::takeHit(float damage, const Vec3 &from, float push) {
  if (act == Act::DEAD || (act == Act::DODGE && time < 0.36f))
    return Outcome::MISSED;
  const Vec3 way = flat(getPosition() - from).normalize();
  const Vec3 middle = getChest() + way * -0.4f;
  if (guarding && Vec3::multi(forwardOf(facing), way) < -0.3f) {
    if (blockTime < 0.22f) {
      realm.sound(realm.parry, middle, 0.9f);
      realm.burst(realm.sparks, middle, 34, way * -1);
      realm.burst(realm.glitter, middle, 12);
      realm.rig.shake(0.25f);
      return Outcome::PARRIED;
    }
    realm.sound(realm.clang, middle, 0.7f, 0.9f);
    realm.burst(realm.sparks, middle, 14, way * -1);
    realm.rig.shake(0.2f);
    spend(damage * 1.1f);
    shove = way * (push * 0.5f);
    if (stamina > 0) {
      knight.playOver("Block_Hit", "chest", 1.8f);
      return Outcome::BLOCKED;
    }
    damage *= 0.5f; // hết sức, khiên văng ra
  }
  health -= damage;
  flash = 1;
  shove = way * push;
  freeze = 0.05f;
  guarding = queued = false;
  knight.stopOver(0.05f);
  realm.sound(realm.hurt, middle, 0.8f);
  realm.burst(realm.sparks, middle, 8, way);
  realm.rig.shake(0.35f + damage * 0.006f);
  time = 0;
  if (health <= 0) {
    health = 0;
    falls++;
    act = Act::DEAD;
    knight.play("Death_A", 0.1f, false);
    realm.sound(realm.death, middle, 0.8f);
  } else {
    act = Act::HURT;
    facing = yawOf(way * -1);
    knight.replay("Hit_A", 0.06f, 1.5f);
  }
  return Outcome::HIT;
}

void Hero::swing(int number, const std::vector<Foe *> &foes) {
  combo = number;
  act = Act::ATTACK;
  time = 0;
  queued = swung = false;
  struck.clear();
  spend(blows[combo].cost);
  knight.replay(blows[combo].clip, 0.09f, blows[combo].rate);
  // tự quay về con quái gần nhất trong tầm
  const Foe *best = nullptr;
  float nearest = 3.8f;
  for (const Foe *foe : foes) {
    if (!foe->isAlive())
      continue;
    const Vec3 d = flat(foe->getPosition() - getPosition());
    const float far = flatLength(d) - foe->getRadius();
    if (far < nearest && std::abs(turnBetween(facing, yawOf(d))) < 1.9f) {
      nearest = far;
      best = foe;
    }
  }
  if (best)
    facing = yawOf(flat(best->getPosition() - getPosition()));
}

void Hero::hitFoes(const Blow &blow, const std::vector<Foe *> &foes) {
  for (Foe *foe : foes) {
    if (!foe->isAlive() || std::find(struck.begin(), struck.end(), foe) != struck.end())
      continue;
    const Vec3 d = foe->getPosition() - getPosition();
    if (flatLength(d) - foe->getRadius() > blow.reach || std::abs(d.y) > 2 || std::abs(turnBetween(facing, yawOf(d))) > 1.15f)
      continue;
    struck.push_back(foe);
    foe->takeHit(blow.damage * (blazing ? 1.35f : 1.0f), getPosition(), combo == 2);
    freeze = combo == 2 ? 0.09f : 0.055f; // khựng một chút cho thấy lực
    realm.rig.shake(combo == 2 ? 0.3f : 0.16f);
    const Vec3 middle = foe->getChest() - flat(d).normalize() * foe->getRadius();
    realm.burst(realm.sparks, middle, combo == 2 ? 26 : 14, Vec3(0, 0.6f, 0) - flat(d).normalize() * 0.5f);
    if (blazing)
      realm.burst(realm.glitter, middle, 22);
  }
}

void Hero::update(float seconds, const Intent &intent, const std::vector<Foe *> &foes, const Foe *target) {
  flash = (std::max)(0.0f, flash - seconds * 5);
  if (freeze > 0) {
    freeze -= seconds;
    body->move(Vec3(), 0, seconds);
    animate(0, target);
    return;
  }
  tired -= seconds;
  if (tired <= 0)
    stamina = (std::min)(FULL, stamina + seconds * (guarding ? 14 : 34));
  shove = shove * (std::max)(0.0f, 1 - seconds * 7);
  const bool grounded = body->isOnGround();
  const bool wasGuarding = guarding;
  guarding = false;
  Vec3 wanted;
  float jump = 0;
  time += seconds;

  const auto startDodge = [&] {
    if (!intent.dodge || stamina < 6 || !grounded)
      return false;
    act = Act::DODGE;
    time = 0;
    spend(20);
    knight.stopOver(0.05f);
    dodgeWay = flatLength(intent.move) > 0.2f ? flat(intent.move).normalize() : forwardOf(facing) * -1;
    const float turn = turnBetween(facing, yawOf(dodgeWay));
    if (!target || std::abs(turn) < 0.8f) {
      if (flatLength(intent.move) > 0.2f) {
        facing = yawOf(dodgeWay);
        knight.replay("Dodge_Forward", 0.05f, 0.95f);
      } else {
        knight.replay("Dodge_Backward", 0.05f, 0.95f);
      }
    } else {
      knight.replay(std::abs(turn) > 2.35f ? "Dodge_Backward" : turn > 0 ? "Dodge_Left" : "Dodge_Right", 0.05f, 0.95f);
    }
    realm.sound(realm.roll, getPosition(), 0.45f);
    realm.burst(realm.dust, getPosition() + Vec3(0, 0.1f, 0), 10);
    return true;
  };

  switch (act) {
  case Act::FREE: {
    guarding = intent.block && stamina > 0 && grounded;
    blockTime = guarding ? (wasGuarding ? blockTime + seconds : 0) : 0;
    if (guarding && !wasGuarding)
      knight.playOver("Blocking", "chest", 1, true);
    else if (!guarding && wasGuarding)
      knight.stopOver(0.15f);
    wanted = flat(intent.move) * (RUN * (guarding ? 0.45f : 1.0f));
    sinceJump = intent.jump ? 0 : sinceJump + seconds;
    if (startDodge())
      break;
    if (intent.attack && stamina >= 5) {
      knight.stopOver(0.05f);
      guarding = false;
      swing(0, foes);
      break;
    }
    if (intent.drink && flasks > 0 && health < FULL && grounded) {
      act = Act::DRINK;
      time = 0;
      drank = false;
      knight.stopOver(0.05f);
      guarding = false;
      knight.replay("Use_Item", 0.12f, 1.2f);
      break;
    }
    if (sinceJump < 0.12f && airTime < 0.1f) {
      jump = JUMP;
      body->launch(JUMP);
      sinceJump = 9;
      airTime = 0.1f;
      realm.sound(realm.roll, getPosition(), 0.25f, 1.3f);
    }
    if (target) {
      const Vec3 d = target->getPosition() - getPosition();
      facing = turnTo(facing, yawOf(d), 14, seconds);
    } else if (flatLength(wanted) > 0.3f) {
      facing = turnTo(facing, yawOf(wanted), 13, seconds);
    }
    break;
  }
  case Act::ATTACK: {
    const Blow &blow = blows[combo];
    time += seconds * (blow.rate - 1); // time đã cộng seconds ở trên rồi
    const float from = blow.strike.from, to = blow.strike.to;
    if (time > from - 0.12f && !swung) {
      swung = true;
      realm.sound(combo == 2 ? realm.heavySwing : realm.swing, getPosition(), 0.4f, 0.95f + 0.1f * combo);
    }
    if (time > from - 0.22f && time < from + 0.06f)
      wanted = forwardOf(facing) * 3.4f; // dấn tới một bước
    if (target && time < from)
      facing = turnTo(facing, yawOf(target->getPosition() - getPosition()), 9, seconds);
    if (time >= from && time <= to + 0.02f)
      hitFoes(blow, foes);
    queued = queued || (intent.attack && time > from * 0.55f);
    if (time > to && startDodge())
      break;
    if (time > to + 0.1f && queued && stamina >= 5) {
      if (flatLength(intent.move) > 0.2f && !target)
        facing = yawOf(intent.move);
      swing((combo + 1) % 3, foes);
    } else if (time > (std::min)(blow.strike.length - 0.05f, to + 0.42f)) {
      act = Act::FREE;
    }
    break;
  }
  case Act::DODGE:
    wanted = dodgeWay * (9.6f * (1 - 0.7f * time / DODGE_TIME));
    if (time > DODGE_TIME) {
      act = Act::FREE;
      walk = dodgeWay * 2;
    }
    break;
  case Act::HURT:
    if (time > 0.38f)
      act = Act::FREE;
    break;
  case Act::DRINK:
    wanted = flat(intent.move) * 1.3f;
    if (time > 0.5f && !drank) {
      drank = true;
      flasks--;
      health = (std::min)(FULL, health + 45);
      realm.sound(realm.drink, getPosition(), 0.7f);
      realm.burst(realm.glitter, getChest(), 26);
    }
    if (time > 0.95f)
      act = Act::FREE;
    break;
  case Act::DEAD:
    break;
  }

  const float grip = act == Act::DODGE ? 40.0f : grounded ? 13.0f : 5.0f;
  walk = walk + (wanted - walk) * (std::min)(1.0f, seconds * grip);
  body->move(walk + shove, jump, seconds);
  if (body->isOnGround()) {
    if (airTime > 0.3f) {
      realm.sound(realm.land, getPosition(), 0.5f);
      realm.burst(realm.dust, getPosition() + Vec3(0, 0.1f, 0), 8);
    }
    airTime = 0;
  } else {
    airTime += seconds;
  }
  animate(seconds, target);
}

void Hero::animate(float seconds, const Foe *target) {
  const Vec3 speed = getVelocity();
  const float pace = flatLength(speed);
  if (act == Act::FREE) {
    if (airTime > 0.12f) {
      knight.play("Jump_Idle", 0.12f);
    } else if (target && pace > 0.6f) { // mắt nhìn quái, chân đi ngang đi lùi
      const Vec3 ahead = forwardOf(facing), right(-ahead.z, 0, ahead.x);
      const float along = Vec3::multi(speed, ahead), across = Vec3::multi(speed, right);
      if (std::abs(across) > std::abs(along) * 1.1f)
        knight.play(across > 0 ? "Running_Strafe_Right" : "Running_Strafe_Left", 0.15f, true, std::clamp(pace / 4.4f, 0.5f, 1.3f));
      else if (along < 0)
        knight.play("Walking_Backwards", 0.15f, true, std::clamp(pace / 2.0f, 0.6f, 2.2f));
      else
        knight.playMix({{"Idle", 0}, {"Walking_A", 1.4f}, {"Running_A", 3.6f}}, pace, 0.12f);
    } else {
      knight.playMix({{"Idle", 0}, {"Walking_A", 1.4f}, {"Running_A", 3.6f}}, pace, 0.12f);
    }
  }
  knight.position = getPosition();
  knight.orientation = Quat::around(Vec3(0, 1, 0), facing + PI);
  const float redden = flash * 0.8f;
  Model &sword = knight.getPart("1H_Sword");
  for (Model &part : knight.getParts())
    if (&part != &sword)
      part.glow = redden;
  const float flicker = 0.9f + 0.1f * std::sin(realm.clock * 13) * std::sin(realm.clock * 7.3f);
  sword.glow = blazing ? 0.9f * flicker : 0;
  sword.color = blazing ? Color{255, 190, 90} : Color{255, 255, 255};
  glow.setPosition(getChest() + forwardOf(facing) * 0.4f);
  glow.setIntensity(blazing ? 0.8f * flicker : 0);
  knight.setVisible(realm.rig.getShownDistance() > 0.9f);
  knight.update(seconds);
  if (seconds > 0 && knight.passedMark("chân") && pace > 1 && airTime == 0)
    realm.sound(realm.step, getPosition(), 0.22f, 0.9f + 0.2f * std::fmod(realm.clock * 7, 1.0f));
  if (seconds > 0) {
    const Strike &strike = blows[combo].strike;
    trail.update(act == Act::ATTACK && time > strike.from - 0.1f && time < strike.to + 0.05f, knight.getBone("handslot.r"), 0.35f, 1.35f,
                 blazing ? Color{255, 168, 70} : Color{214, 228, 255}, blazing ? 1.6f : 0.9f);
  }
  const auto below = realm.physics.castRay(getPosition() + Vec3(0, 0.3f, 0), Vec3(0, -1, 0), 8, body->getBody());
  shadow.alpha = below ? 0.75f : 0;
  if (below)
    shadow.put(below->point, below->normal, 1.0f, 0, 0.7f);
}

void Hero::idle(float seconds) {
  body->move(Vec3(), 0, seconds);
  knight.position = getPosition();
  knight.orientation = Quat::around(Vec3(0, 1, 0), facing + PI);
  knight.setVisible(true);
  knight.update(seconds);
  trail.update(false, knight.getBone("handslot.r"), 0, 0, {}, 0);
}
