#include "games/luot_sang/Race.h"
#include "engine/platform/Log.h"

const char *nameOf(Item item) {
  static const char *names[] = {"", "Tên lửa", "Mìn", "Chấn động", "Khiên", "Tăng tốc"};
  return names[static_cast<int>(item)];
}

const std::vector<Rival> &getRivals() {
  static const std::vector<Rival> rivals = {
      {"Hạ Vy", 3, {236, 60, 96}, {255, 90, 140}, 0.98f, 0.35f, 0.9f},     // nhà vô địch, chạy sạch
      {"Bá Đạo", 2, {92, 40, 40}, {255, 110, 40}, 0.86f, 0.95f, 0.5f},     // thích bắn
      {"Kim Long", 0, {240, 190, 60}, {255, 214, 90}, 0.92f, 0.5f, 0.6f},
      {"Sáu Gió", 1, {70, 190, 120}, {110, 255, 150}, 0.80f, 0.4f, 1.0f},   // liều, hay đốt khiên
      {"Bà Tư Mây", 0, {180, 150, 230}, {200, 160, 255}, 0.74f, 0.25f, 0.3f},
      {"Tí Điện", 1, {60, 120, 230}, {90, 170, 255}, 0.68f, 0.7f, 0.7f},
      {"Cụ Ba Sắt", 2, {150, 156, 164}, {255, 240, 200}, 0.60f, 0.55f, 0.2f}};
  return rivals;
}

Sounds::Sounds() {
  // tiếng động cơ: vài sóng răng cưa lệch nhau một chút, dài đúng số nguyên chu kỳ nên lặp không nghe thấy mối nối
  auto loop = std::make_shared<Sound>();
  loop->rate = 48000;
  loop->samples.resize(48000);
  for (int i = 0; i < 48000; i++) {
    const float t = i / 48000.0f;
    const auto saw = [&](float hertz) { return 2 * (t * hertz - std::floor(t * hertz)) - 1; };
    loop->samples[i] = 0.16f * (saw(70) * 0.6f + saw(105) * 0.4f + saw(141) * 0.35f) + 0.13f * std::sin(2 * PI * 210 * t) + 0.05f * std::sin(2 * PI * 424 * t);
  }
  engine = loop;
  const auto tune = [](std::initializer_list<std::pair<float, float>> notes, float seconds, Synth::Voice voice = Synth::BELL) {
    Synth synth(seconds);
    for (const auto &[at, note] : notes)
      synth.add(voice, at, seconds - at, note, 0.6f);
    return synth.finish(0.7f, true);
  };
  hit = soundOf(Synth::BOOM, 0.4f, 44);
  scrape = soundOf(Synth::WIND, 0.25f, 96);
  boost = soundOf(Synth::RISE, 0.7f, 62);
  item = tune({{0, 79}, {0.07f, 86}}, 0.6f);
  rocket = soundOf(Synth::WIND, 0.8f, 74);
  boom = soundOf(Synth::BOOM, 1.2f, 36, 0.2f);
  quake = soundOf(Synth::BOOM, 1.6f, 28, 0.3f);
  guard = tune({{0, 67}, {0.1f, 74}, {0.2f, 79}}, 1.0f, Synth::CHOIR);
  beep = tune({{0, 69}}, 0.4f);
  go = tune({{0, 81}, {0, 88}}, 1.0f);
  lap = tune({{0, 76}, {0.1f, 81}, {0.2f, 88}}, 1.2f);
  win = tune({{0, 69}, {0.14f, 73}, {0.28f, 76}, {0.42f, 81}, {0.7f, 76}, {0.84f, 81}, {1.0f, 85}, {1.0f, 88}}, 3.4f);
  lose = tune({{0, 69}, {0.25f, 67}, {0.5f, 64}, {0.8f, 57}}, 2.4f);
  click = tune({{0, 84}}, 0.18f, Synth::PLUCK);
  auto air = std::make_shared<Sound>();
  air->rate = 32000;
  air->samples.resize(64000);
  Dice noise(9);
  float low = 0, lower = 0;
  for (float &v : air->samples) {
    low += (noise.next() * 2 - 1 - low) * 0.12f;
    lower += (low - lower) * 0.03f;
    v = (low - lower) * 0.9f;
  }
  for (int i = 0; i < 4000; i++) { // hòa đuôi vào đầu cho khỏi có tiếng tách
    const float t = i / 4000.0f;
    air->samples[60000 + i] = air->samples[60000 + i] * (1 - t) + air->samples[i] * t;
  }
  air->samples.erase(air->samples.begin(), air->samples.begin() + 4000);
  wind = air;
}

void aimAt(Camera &camera, const Vec3 &place, const Vec3 &forward, const Vec3 &up) {
  camera.pos = place;
  camera.yaw = std::atan2(-forward.x, -forward.z);
  camera.pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
  const Vec3 right(std::cos(camera.yaw), 0, -std::sin(camera.yaw)), straight = right * forward;
  camera.roll = std::atan2(Vec3::multi(up, right), Vec3::multi(up, straight));
}

Race::Race(Engine &engine, const RaceSetup &setup, const Sounds &sounds)
  : engine(engine), scene(engine.render.getScene()), setup(setup), sounds(sounds), dice(setup.seed * 2654435761u | 1), track(getPlans()[setup.plan]),
    world(engine, track, getPlans()[setup.plan].world, setup.plan % 2 == 1) {
  Builder dart;
  dart.color = {240, 240, 246};
  dart.tube(Vec3(0, 0, 0.9f), 0.22f, 0.22f, 1.3f, 6, Quat::around(Vec3(1, 0, 0), -PI / 2));
  dart.color = {255, 90, 50};
  dart.tube(Vec3(0, 0, -0.4f), 0.22f, 0, 0.6f, 6, Quat::around(Vec3(1, 0, 0), -PI / 2));
  rocketMesh = dart.build();
  mineMesh = makeCrystal(0.55f, 1.3f, 5);
  ringMesh = makeRing(1, 0.045f, 30, 5);

  const float length = track.getLength();
  racers.resize(1 + setup.rivals);
  for (size_t i = 0; i < racers.size(); i++) {
    Racer &one = racers[i];
    // Người chơi xuất phát gần cuối, đối thủ giỏi đứng trên
    const int row = i == 0 ? setup.rivals : static_cast<int>(i) - 1;
    one.ride.s = length - 14 - row * 8.5f;
    one.ride.x = setup.rivals == 0 ? 0 : row % 2 ? 3.6f : -3.6f;
    one.ride.pace = setup.pace;
    if (i == 0) {
      one.player = true;
      one.name = "Bạn";
      one.ride.spec = setup.ship;
      one.glow = setup.glow;
      one.skill = 0.93f;
      one.anger = 0.8f;
      one.nerve = 0.75f;
      one.body = std::make_unique<ShipBody>(engine, setup.ship.body, setup.paint, setup.glow);
    } else {
      const Rival &rival = getRivals()[i - 1];
      one.name = rival.name;
      one.ride.spec = getShips()[rival.ship];
      // máy thì tàu nào cũng nhanh ngang nhau, hơn kém là ở tay lái
      one.ride.spec.top = 89 + 13 * setup.hardness; // giải càng cao, đối thủ cũng có tàu xịn hơn
      one.glow = rival.glow;
      one.skill = std::clamp(rival.skill - (1 - setup.hardness) * 0.24f + random(-0.03f, 0.03f), 0.2f, 1.0f);
      one.anger = rival.anger;
      one.nerve = rival.nerve;
      one.slot = 75.0f - (static_cast<float>(i) - 1) * 27; // muốn đứng trước hay sau người chơi bao xa
      one.body = std::make_unique<ShipBody>(engine, getShips()[rival.ship].body, rival.paint, rival.glow);
    }
    one.ride.shield = one.ride.spec.shield;
    one.untilFire = random(2, 6);
  }
  if (setup.ghost && !setup.ghost->steps.empty()) {
    best = *setup.ghost;
    ghostBody = std::make_unique<ShipBody>(engine, setup.ship.body, Color{150, 220, 255}, Color{150, 220, 255});
    ghostBody->setGhost();
    ghostBody->setVisible(false);
  }
  for (int i = 0; i < 4; i++) {
    Blast &one = blasts.emplace_back();
    one.fire.settings.rate = 0;
    one.fire.settings.speed = {2, 9};
    one.fire.settings.spread = 3.15f;
    one.fire.settings.sizeStart = 0.9f;
    one.fire.settings.sizeEnd = 0.1f;
    one.sparks.settings.speed = {8, 26};
    one.sparks.settings.spread = 3.15f;
    one.sparks.settings.sizeStart = 0.12f;
    scene.addParticles(&one.fire);
    scene.addParticles(&one.sparks);
    scene.addLight(&one.light);
  }
  auto thin = std::make_shared<Mesh>();
  thin->textures = onePicture(Texture(1, {Texel{{255, 255, 255}, 95}}));
  gusts.mesh = thin;
  gusts.glow = 0.9f;
  gusts.castsShadow = false;
  gusts.takesDecals = false;
  gusts.visible = false;
  gusts.name = "tia gió";
  scene.addModel(&gusts);
  const auto wave = makeRing(1, 0.05f, 40, 5);
  for (int i = 0; i < 5; i++) {
    Shock &one = shocks.emplace_back();
    one.ring.mesh = wave;
    one.ring.castsShadow = false;
    one.ring.visible = false;
    one.ring.name = "vòng xung kích";
    scene.addModel(&one.ring);
  }
  for (Racer &one : racers)
    one.body->follow(track, one.ride, 0, true);
  rank();
  cameraX = racers[0].ride.x;
  cameraUp = track.at(racers[0].ride.s).up;
}

Race::~Race() {
  engine.render.setRush(0);
  silence();
}

void Race::shock(const Vec3 &place, const Vec3 &way, const Color &color, float size) {
  Shock &one = *std::min_element(shocks.begin(), shocks.end(), [](const Shock &a, const Shock &b) { return a.left < b.left; });
  one.left = 1;
  one.center = place;
  one.size = size;
  one.ring.color = color;
  const Vec3 side = (std::abs(way.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0)) * way;
  one.ring.orientation = Quat::fromAxes(side.normalize(), (way * side).normalize(), way);
}

// Cảm giác lao nhanh: mép hình nhòe, tia gió vút qua hai bên, vòng xung kích lúc bật tăng tốc
void Race::updateRush(float seconds) {
  const Racer &me = racers[0];
  const Ride &ride = me.ride;
  const float share = ride.getSpeed() / (racers[0].ride.spec.top * 1.0f);
  const bool hot = ride.turbo > 0 || ride.boosting;
  const float wanted = ride.broken > 0 || clock < 0 ? 0.0f : std::clamp((share - 0.7f) * 0.75f, 0.0f, 0.42f) + (ride.turbo > 0 ? 0.45f : ride.boosting ? 0.25f : 0.0f);
  rush += (wanted - rush) * (std::min)(1.0f, seconds * 6);
  engine.render.setRush(cameraMode == 2 ? rush * 0.7f : rush);
  if (ride.turbo > lastTurbo + 0.2f && ride.broken <= 0)
    shock(me.body->place, track.at(ride.s).forward, me.glow, 9);
  lastTurbo = ride.turbo;
  for (Shock &one : shocks) {
    one.left = (std::max)(0.0f, one.left - seconds * 2.1f);
    one.ring.visible = one.left > 0;
    const float t = 1 - one.left, size = one.size * (0.15f + 0.85f * std::sqrt(t));
    one.ring.scale = Vec3(size, size, size);
    one.ring.position = one.center;
    one.ring.glow = 3.2f * one.left * one.left;
  }

  Mesh &mesh = *gusts.mesh;
  mesh.vertices.clear();
  mesh.indices.clear();
  gusts.visible = rush > 0.06f;
  if (gusts.visible) {
    gusts.color = hot ? mixColor(me.glow, {255, 255, 255}, 0.4f) : Color{225, 238, 255};
    const int count = static_cast<int>(16 + 46 * std::min(1.0f, rush));
    const float back = ride.s - 12;
    for (int i = 0; i < count; i++) {
      // mỗi tia đứng yên trong thế giới, tàu lao qua nên thấy nó vút về sau
      const float span = 95, home = Land::chance(static_cast<uint32_t>(i) * 5 + 1) * span;
      const float ahead = home - back + std::ceil((back - home) / span) * span, s = back + ahead;
      const Track::Lane lane = track.at(s);
      const float angle = Land::chance(static_cast<uint32_t>(i) * 5 + 2 + static_cast<uint32_t>(s / span) * 131) * PI, reach = lane.width * (0.42f + 0.35f * Land::chance(static_cast<uint32_t>(i) * 5 + 3));
      const Vec3 middle = lane.place + lane.right * (std::cos(angle) * reach) + lane.up * (std::sin(angle) * reach * 0.75f + 1.2f);
      const Vec3 half = lane.forward * (2.2f + 5.5f * rush), out = (lane.right * -std::sin(angle) + lane.up * std::cos(angle)) * 0.045f;
      const uint32_t k = static_cast<uint32_t>(mesh.vertices.size());
      for (const Vec3 &p : {middle - half - out, middle + half - out * 0.2f, middle + half + out * 0.2f, middle - half + out})
        mesh.vertices.emplace_back(p, lane.up);
      for (const uint32_t n : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u})
        mesh.indices.push_back(k + n);
    }
    mesh.cornerUVs.assign(mesh.indices.size(), Vec2(0, 0));
  }
}

void Race::silence() {
  for (VoiceId *voice : {&hum, &windVoice, &scrapeVoice}) {
    engine.audio.stop(*voice, 0.3f);
    *voice = NO_VOICE;
  }
}

float Race::random(float low, float high) {
  dice ^= dice << 13;
  dice ^= dice >> 17;
  dice ^= dice << 5;
  return low + (high - low) * static_cast<float>(dice >> 8) / 16777216.0f;
}

void Race::blast(const Vec3 &place, const Color &color, float size) {
  Blast &one = *std::min_element(blasts.begin(), blasts.end(), [](const Blast &a, const Blast &b) { return a.left < b.left; });
  one.left = 1;
  one.light.setPosition(place);
  one.light.setColor(lightOf(color));
  one.fire.position = one.sparks.position = place;
  one.fire.settings.colorStart = mixColor(color, {255, 255, 255}, 0.4f);
  one.fire.settings.colorEnd = color;
  shock(place, Vec3(0, 1, 0), mixColor(color, {255, 255, 255}, 0.3f), 8 * size);
  one.fire.burst(static_cast<int>(26 * size));
  one.sparks.burst(static_cast<int>(34 * size));
}

// ---------------------------- tay lái máy ----------------------------

Control Race::drive(size_t number, float seconds) {
  Racer &own = racers[number];
  Ride &ride = own.ride;
  Control control;
  const float speed = ride.getSpeed(), ahead = 14 + speed * 0.30f;

  // lệch khỏi đường đẹp một chút cho cả đoàn khỏi nối đuôi nhau thành hàng
  own.untilAside -= seconds;
  if (own.untilAside < 0) {
    own.untilAside = random(1.5f, 4);
    own.aside = random(-1, 1) * (1.15f - own.skill) * 6 + (number % 2 ? 0.8f : -0.8f);
  }
  float target = track.idealAt(ride.s + ahead) + own.aside;

  // thèm ô vũ khí khi tay không, thèm ô tăng tốc lúc nào cũng vậy, thèm làn hồi khiên khi sắp nổ
  for (const Track::Pad &pad : track.pads) {
    const float far = track.gap(ride.s, pad.s);
    if (far < 8 || far > speed * 0.95f || (pad.kind == Track::PadKind::ITEM && (own.item != Item::NONE || pad.rest > 0)))
      continue;
    if (std::abs(pad.x - ride.x) < far * 0.16f + 1.5f && (pad.kind == Track::PadKind::BOOST || std::abs(pad.x - target) < 5)) {
      target = pad.x;
      break;
    }
  }
  const float need = ride.spec.shield * (0.35f + 0.3f * (1 - own.nerve));
  const float pitAhead = track.gap(ride.s, track.pitFrom);
  if (ride.shield < need && ((pitAhead > 0 && pitAhead < 120) || track.isInPit(ride.s, 99)))
    target = track.at(ride.s + 20).width * 0.30f;

  // né tàu ngay trước mũi, né mìn
  for (size_t i = 0; i < racers.size(); i++) {
    if (i == number || racers[i].ride.broken > 0)
      continue;
    const float far = track.gap(ride.s, racers[i].ride.s), beside = racers[i].ride.x - ride.x;
    if (far > 0 && far < 26 && std::abs(beside) < 3.4f && racers[i].ride.along < ride.along + 2)
      target += beside > 0 ? -3.6f : 3.6f;
  }
  for (const Mine &mine : mines) {
    const float far = track.gap(ride.s, mine.s);
    if (far > 0 && far < 70 && std::abs(mine.x - ride.x) < 3.2f && own.skill > 0.62f)
      target += mine.x > ride.x ? -4.5f : 4.5f;
  }
  const float limit = track.at(ride.s + ahead).width / 2 - 2.8f;
  target = std::clamp(target, -limit, limit);

  // Hướng cần chỉ mũi, cộng phần phải quay sẵn để theo khúc cua
  const Track::Lane lane = track.at(ride.s + speed * 0.10f);
  const float wantYaw = std::atan2(target - ride.x, ahead) * 1.35f;
  const float agile = ride.spec.turn * (1.12f - 0.3f * std::clamp(speed / (ride.getTop() * 1.3f), 0.0f, 1.0f));
  float steer = (lane.bend * speed + (wantYaw - ride.yaw) * 4.2f - ride.across * 0.012f) / agile;
  if (steer > 1.02f)
    control.airRight = true;
  if (steer < -1.02f)
    control.airLeft = true;
  steer = std::clamp(steer, -1.0f, 1.0f);
  // khúc cua phía trước gắt quá so với tốc độ thì nhả ga
  float worst = 0;
  for (float look = 20; look < speed * 1.1f; look += 14)
    worst = (std::max)(worst, std::abs(track.idealBendAt(ride.s + look)) * speed / agile * (1 - look / (speed * 2.6f)));
  const float dare = 1.22f + 0.34f * own.skill;
  if (worst > dare)
    control.gas = false;
  if (worst > dare * 1.35f)
    control.brake = true;
  control.steer = steer;

  // đốt khiên trên đoạn thẳng
  const bool straight = worst < 0.62f && std::abs(ride.x - target) < 4 && !track.isInLoop(ride.s);
  if (own.boostLeft > 0) {
    own.boostLeft -= seconds;
    control.boost = ride.shield > ride.spec.shield * (0.62f - 0.34f * own.nerve) && worst < 0.9f;
  } else if (straight && ride.shield > ride.spec.shield * (0.85f - 0.3f * own.nerve) && random(0, 1) < seconds * (0.2f + own.nerve * 0.5f)) {
    own.boostLeft = random(0.8f, 2.2f);
  }

  // vũ khí
  own.untilFire -= seconds;
  if (own.item != Item::NONE && own.untilFire < 0 && clock > 6) {
    bool good = false;
    float front = 1e9f, behind = 1e9f;
    for (size_t i = 0; i < racers.size(); i++) {
      if (i == number)
        continue;
      const float far = track.gap(ride.s, racers[i].ride.s);
      if (far > 0)
        front = (std::min)(front, far);
      else
        behind = (std::min)(behind, -far);
    }
    switch (own.item) {
    case Item::ROCKET: good = front > 15 && front < 130; break;
    case Item::MINES: good = behind < 60; break;
    case Item::QUAKE: good = front < 180; break;
    case Item::GUARD: good = ride.shield < ride.spec.shield * 0.5f; break;
    default: good = straight;
    }
    if (good && random(0, 1) < seconds * (0.4f + 2.2f * own.anger))
      control.fire = true;
    else if (ride.shield < ride.spec.shield * 0.3f && random(0, 1) < seconds)
      control.absorb = true;
  }
  return control;
}

// ---------------------------- vũ khí ----------------------------

void Race::use(size_t number) {
  Racer &own = racers[number];
  const Item item = std::exchange(own.item, Item::NONE);
  own.untilFire = random(1.5f, 5);
  const Vec3 place = own.body->place;
  const auto play = [&](const std::shared_ptr<const Sound> &sound, float volume) {
    own.player ? engine.audio.play(sound, {.volume = volume}) : engine.audio.playAt(sound, place, {.volume = volume, .fullWithin = 20, .silentBeyond = 180});
  };
  switch (item) {
  case Item::ROCKET: {
    Rocket &one = rockets.emplace_back();
    one.s = own.ride.s + 4;
    one.x = own.ride.x;
    one.speed = own.ride.along + 55;
    one.life = 5;
    one.owner = one.target = number;
    float nearest = 260;
    for (size_t i = 0; i < racers.size(); i++)
      if (const float far = track.gap(own.ride.s, racers[i].ride.s); i != number && far > 3 && far < nearest && racers[i].ride.broken <= 0) {
        nearest = far;
        one.target = i;
      }
    one.model.mesh = rocketMesh;
    one.model.glow = 0.4f;
    one.model.castsShadow = false;
    one.model.name = "tên lửa";
    one.smoke.settings.rate = 60;
    one.smoke.settings.life = {0.2f, 0.5f};
    one.smoke.settings.colorStart = {255, 190, 120};
    one.smoke.settings.glow = 0.8f;
    scene.addModel(&one.model);
    scene.addLight(&one.light);
    scene.addParticles(&one.smoke);
    if (one.target == 0 && number != 0)
      say("Tên lửa phía sau!", 1.4f);
    play(sounds.rocket, 0.8f);
    break;
  }
  case Item::MINES:
    for (int i = 0; i < 3; i++) {
      Mine &one = mines.emplace_back();
      one.s = track.wrap(own.ride.s - 7 - i * 7);
      const float limit = track.at(one.s).width / 2 - 2.5f;
      one.x = std::clamp(own.ride.x + (i - 1) * 3.4f, -limit, limit);
      one.arm = 0.4f;
      one.life = 45;
      one.owner = number;
      one.model.mesh = mineMesh;
      one.model.color = {255, 70, 90};
      one.model.glow = 1.6f;
      one.model.castsShadow = false;
      one.model.name = "mìn";
      scene.addModel(&one.model);
    }
    play(sounds.item, 0.6f);
    break;
  case Item::QUAKE: {
    Quake &one = quakes.emplace_back();
    one.s = one.from = own.ride.s;
    one.speed = own.ride.along + 130;
    one.owner = number;
    one.ring.mesh = ringMesh;
    one.ring.color = {200, 130, 255};
    one.ring.glow = 2.2f;
    one.ring.castsShadow = false;
    one.ring.name = "sóng chấn động";
    scene.addModel(&one.ring);
    play(sounds.quake, 0.9f);
    break;
  }
  case Item::GUARD:
    own.ride.guard = 6;
    play(sounds.guard, 0.7f);
    break;
  case Item::TURBO:
    own.ride.turbo = 1.7f;
    play(sounds.boost, 0.8f);
    break;
  default:
    break;
  }
}

void Race::strike(size_t victim, size_t owner, float damage, float slow, float stun) {
  Racer &one = racers[victim];
  if (one.ride.broken > 0)
    return;
  const Vec3 place = one.body->place;
  if (one.ride.guard > 0) {
    if (one.player)
      say("Khiên đỡ được!", 1.2f);
    engine.audio.playAt(sounds.guard, place, {.volume = 0.6f, .fullWithin = 20, .silentBeyond = 160});
    return;
  }
  one.ride.hurt(damage);
  one.ride.along *= slow;
  one.ride.stun = (std::max)(one.ride.stun, stun);
  one.ride.rise = (std::max)(one.ride.rise, 5.0f);
  blast(place, {255, 140, 60}, one.ride.broken > 0 ? 2.0f : 1.0f);
  engine.audio.playAt(sounds.boom, place, {.volume = one.player ? 1.0f : 0.8f, .fullWithin = 25, .silentBeyond = 200});
  if (one.player)
    shake = 1;
  if (owner == 0 && victim != 0) {
    if (one.ride.broken > 0) {
      racers[0].downs++;
      say("Hạ gục " + one.name + "!");
    } else {
      say("Trúng " + one.name, 1.4f);
    }
  }
}

void Race::updateWeapons(float seconds) {
  for (Rocket &one : rockets) {
    one.life -= seconds;
    one.speed = (std::min)(one.speed + 60 * seconds, 210.0f);
    one.s = track.wrap(one.s + one.speed * seconds);
    if (one.target != one.owner) {
      const Ride &prey = racers[one.target].ride;
      one.x += std::clamp((prey.x - one.x) * 3.0f, -16.0f, 16.0f) * seconds;
    }
    const Track::Lane lane = track.at(one.s);
    const float edge = lane.width / 2 - 0.6f;
    if (std::abs(one.x) > edge)
      one.x = std::clamp(one.x, -edge, edge);
    const Vec3 place = lane.place + lane.right * one.x + lane.up * 1.1f;
    one.model.position = place;
    one.model.orientation = Quat::fromAxes(lane.right, lane.up, lane.forward * -1);
    one.light.setPosition(place);
    one.smoke.position = place - lane.forward * 0.9f;
    one.smoke.direction = lane.forward * -1;
    one.smoke.update(seconds);
    for (size_t i = 0; i < racers.size(); i++) {
      if (i == one.owner || racers[i].ride.broken > 0)
        continue;
      const float far = track.gap(one.s, racers[i].ride.s);
      if (std::abs(far) < 2.6f + one.speed * seconds * 0.5f && std::abs(racers[i].ride.x - one.x) < 2.4f && racers[i].ride.height < 3) {
        strike(i, one.owner, 32, 0.52f, 0.9f);
        one.life = 0;
        break;
      }
    }
  }
  for (auto one = rockets.begin(); one != rockets.end();) {
    if (one->life > 0) {
      ++one;
      continue;
    }
    scene.removeModel(&one->model);
    scene.removeLight(&one->light);
    scene.removeParticles(&one->smoke);
    one = rockets.erase(one);
  }

  for (Mine &one : mines) {
    one.life -= seconds;
    one.arm -= seconds;
    const Track::Lane lane = track.at(one.s);
    one.model.position = lane.place + lane.right * one.x + lane.up * (0.9f + 0.12f * std::sin(clock * 4 + one.x));
    one.model.orientation = Quat::fromAxes(lane.right, lane.up, lane.forward * -1) * Quat::around(Vec3(0, 1, 0), clock * 3);
    one.model.glow = 1.2f + 0.8f * std::sin(clock * 12);
    one.model.visible = one.life > 0;
    if (one.arm > 0 || one.life <= 0)
      continue;
    for (size_t i = 0; i < racers.size(); i++) {
      const Ride &ride = racers[i].ride;
      if (ride.broken > 0 || ride.height > 2.2f)
        continue;
      if (std::abs(track.gap(one.s, ride.s)) < 2.2f + ride.along * seconds * 0.5f && std::abs(ride.x - one.x) < 2.1f) {
        strike(i, one.owner, 22, 0.6f, 0.6f);
        one.life = 0;
        break;
      }
    }
  }
  for (auto one = mines.begin(); one != mines.end();)
    if (one->life > 0) {
      ++one;
    } else {
      scene.removeModel(&one->model);
      one = mines.erase(one);
    }

  for (Quake &one : quakes) {
    const float before = one.s;
    one.s += one.speed * seconds;
    const Track::Lane lane = track.at(one.s);
    one.ring.position = lane.place + lane.up * 1.5f;
    one.ring.orientation = Quat::fromAxes(lane.right, lane.up, lane.forward * -1);
    const float size = lane.width / 2;
    one.ring.scale = Vec3(size, size * 0.62f, size);
    for (size_t i = 0; i < racers.size(); i++) {
      if (i == one.owner || std::find(one.hit.begin(), one.hit.end(), i) != one.hit.end())
        continue;
      const float far = track.gap(before, racers[i].ride.s);
      if (far > 0 && far <= one.speed * seconds + 2) {
        one.hit.push_back(i);
        strike(i, one.owner, 15, 0.72f, 0.45f);
      }
    }
  }
  while (!quakes.empty() && quakes.front().s - quakes.front().from > 520) {
    scene.removeModel(&quakes.front().ring);
    quakes.pop_front();
  }
  for (Blast &one : blasts) {
    one.left = (std::max)(0.0f, one.left - seconds * 1.6f);
    one.light.setIntensity(one.left * one.left * 3);
    one.fire.update(seconds);
    one.sparks.update(seconds);
  }
}

// ---------------------------- luật đua ----------------------------

void Race::touchPads(Racer &racer, float before) {
  const float moved = track.gap(before, racer.ride.s);
  if (moved <= 0 || racer.ride.height > 2)
    return;
  for (Track::Pad &pad : track.pads) {
    const float far = track.gap(before, pad.s);
    if (far < 0 || far > moved || std::abs(pad.x - racer.ride.x) > 2.5f)
      continue;
    if (pad.kind == Track::PadKind::BOOST) {
      racer.ride.turbo = (std::max)(racer.ride.turbo, 0.85f);
      if (racer.player)
        engine.audio.play(sounds.boost, {.volume = 0.6f, .pitch = 1.2f});
    } else if (pad.rest <= 0 && setup.rivals > 0) {
      pad.rest = 1.3f;
      if (racer.item == Item::NONE) {
        // đang tụt lại thì dễ được đồ đánh người phía trước
        const float behind = racers.size() > 1 ? static_cast<float>(racer.place - 1) / (racers.size() - 1) : 0;
        const float roll = random(0, 1);
        racer.item = roll < 0.12f + 0.2f * behind ? Item::ROCKET : roll < 0.36f + 0.1f * behind ? Item::TURBO : roll < 0.58f - 0.05f * behind ? Item::GUARD
                   : roll < 0.72f + 0.12f * behind ? Item::QUAKE : Item::MINES;
        if (racer.player)
          engine.audio.play(sounds.item, {.volume = 0.6f});
      }
    }
  }
}

void Race::collide() {
  for (size_t i = 0; i < racers.size(); i++)
    for (size_t k = i + 1; k < racers.size(); k++) {
      Ride &a = racers[i].ride, &b = racers[k].ride;
      if (a.broken > 0 || b.broken > 0 || std::abs(a.height - b.height) > 1.6f)
        continue;
      const float far = track.gap(a.s, b.s), beside = b.x - a.x;
      if (std::abs(far) > 5.2f || std::abs(beside) > 2.7f)
        continue;
      if (std::abs(far) > 3.6f) { // húc đuôi: truyền đà cho nhau
        Ride &back = far > 0 ? a : b, &front = far > 0 ? b : a;
        if (back.along > front.along) {
          const float shared = (back.along + front.along) / 2;
          back.along = shared * 0.985f;
          front.along = shared * 1.01f;
        }
      }
      const float side = beside >= 0 ? 1.0f : -1.0f, push = 2.7f - std::abs(beside);
      const float closing = (a.across - b.across) * side;
      a.x -= side * push * 0.25f;
      b.x += side * push * 0.25f;
      if (closing > 0) {
        a.across -= side * closing * 0.7f;
        b.across += side * closing * 0.7f;
        if (closing > 4) {
          a.hurt(closing * 0.3f);
          b.hurt(closing * 0.3f);
          if (i == 0) {
            shake = (std::max)(shake, 0.35f);
            engine.audio.play(sounds.hit, {.volume = 0.5f});
          }
        }
      }
      a.across -= side * 1.2f;
      b.across += side * 1.2f;
    }
}

void Race::rank() {
  const std::vector<size_t> order = getOrder();
  for (size_t i = 0; i < order.size(); i++)
    racers[order[i]].place = static_cast<int>(i) + 1;
}

std::vector<size_t> Race::getOrder() const {
  std::vector<size_t> order(racers.size());
  for (size_t i = 0; i < order.size(); i++)
    order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    const Racer &p = racers[a], &q = racers[b];
    if (p.finished != q.finished)
      return p.finished;
    if (p.finished)
      return p.finishTime < q.finishTime;
    return progressOf(p) > progressOf(q);
  });
  return order;
}

void Race::update(float seconds, const Control &player) {
  const float before = clock;
  clock += seconds;
  noticeLeft -= seconds;
  if (before < 0) {
    for (const float at : {-3.0f, -2.0f, -1.0f})
      if (before < at && clock >= at)
        engine.audio.play(sounds.beep, {.volume = 0.7f});
    if (clock >= 0) {
      engine.audio.play(sounds.go, {.volume = 0.8f});
      say("XUẤT PHÁT!", 1.2f);
      for (Racer &one : racers) // giữ ga đúng lúc thì bật lên trước
        if (one.player ? player.gas : one.skill > 0.8f)
          one.ride.turbo = 0.5f;
    }
  }
  for (Track::Pad &pad : track.pads)
    pad.rest = (std::max)(0.0f, pad.rest - seconds);

  const float length = track.getLength();
  const float mine = progressOf(racers[0]);
  for (size_t i = 0; i < racers.size(); i++) {
    Racer &one = racers[i];
    Ride &ride = one.ride;
    if (clock < 0) {
      one.body->follow(track, ride, seconds, true);
      continue;
    }
    Control control = i > 0 || autopilot || one.finished ? drive(i, seconds) : player;
    if (one.finished) { // về đích rồi thì chạy thong thả
      control.boost = control.fire = false;
      if (ride.getSpeed() > ride.getTop() * 0.6f)
        control.gas = false;
    }
    float help = 1;
    if (i > 0) {
      // Mỗi người có một chỗ "nên đứng" so với người chơi, càng về cuối càng sát lại. Xa chỗ đó thì chạy
      // khéo hơn hay vụng đi một chút, nhiều nhất vài phần trăm, nên không ai vọt lên vô lý.
      const float done = std::clamp(mine / (length * (setup.laps + 1)), 0.0f, 1.0f);
      const float slot = one.slot * (1.0f - 0.55f * done) + (setup.hardness - 0.5f) * 60;
      const float off = (mine + slot - progressOf(one)) / 260;
      help = 0.90f + 0.105f * one.skill + std::clamp(off, -1.0f, 1.0f) * 0.055f;
    } else if (autopilot) {
      help = 1.0f;
    }
    if (control.fire && one.item != Item::NONE)
      use(i);
    if (control.absorb && one.item != Item::NONE) {
      one.item = Item::NONE;
      ride.shield = (std::min)(ride.spec.shield, ride.shield + 20);
      if (one.player)
        engine.audio.play(sounds.guard, {.volume = 0.5f, .pitch = 1.4f});
    }
    const float from = ride.s;
    const bool wasBroken = ride.broken > 0;
    ride.step(track, control, seconds, help);
    if (!wasBroken && ride.broken > 0) { // tự đâm mà nổ
      blast(one.body->place, {255, 120, 50}, 2);
      engine.audio.playAt(sounds.boom, one.body->place, {.volume = 1, .fullWithin = 25, .silentBeyond = 200});
      if (one.player)
        say("Tàu nổ! Đang dựng lại...", 2.4f);
    }
    if (wasBroken && ride.broken <= 0)
      one.body->clearTrail();
    if (ride.broken <= 0)
      touchPads(one, from);
    if (one.player) {
      if (ride.knock > 5) {
        shake = (std::max)(shake, (std::min)(1.0f, ride.knock * 0.05f));
        engine.audio.play(sounds.hit, {.volume = std::clamp(ride.knock * 0.05f, 0.2f, 0.9f)});
      }
      if (ride.landed) {
        shake = (std::max)(shake, 0.4f);
        engine.audio.play(sounds.hit, {.volume = 0.4f, .pitch = 0.7f});
      }
    }

    if (ride.laps > one.lastLaps) {
      one.lastLaps = ride.laps;
      if (ride.laps > 1) {
        const float lap = clock - one.lapStart;
        if (one.bestLap <= 0 || lap < one.bestLap)
          one.bestLap = lap;
        if (one.player && setup.rivals == 0) {
          recording.time = lap;
          if (best.time <= 0 || lap < best.time) {
            best = recording;
            newLap = true;
            say("Vòng nhanh nhất!");
            if (!ghostBody) {
              ghostBody = std::make_unique<ShipBody>(engine, setup.ship.body, Color{150, 220, 255}, Color{150, 220, 255});
              ghostBody->setGhost();
            }
            ghostBody->clearTrail();
          }
        }
      }
      if (one.player) {
        recording = {};
        sinceRecord = 1;
        if (ride.laps > 1 && ride.laps <= setup.laps && !one.finished) {
          engine.audio.play(sounds.lap, {.volume = 0.7f});
          if (setup.rivals > 0)
            say(ride.laps == setup.laps ? "VÒNG CUỐI!" : "Vòng " + std::to_string(ride.laps));
        }
      }
      one.lapStart = clock;
      if (ride.laps > setup.laps && !one.finished) {
        one.finished = true;
        one.finishTime = clock;
        if (one.player) {
          over = true;
          overTime = 0;
          rank();
        }
      }
    }
    one.body->follow(track, ride, seconds, i == 0 || std::abs(track.gap(racers[0].ride.s, ride.s)) < 130);
  }
  if (clock >= 0) {
    collide();
    rank();
  }
  updateWeapons(seconds);
  world.update(seconds, racers[0].body->place);
  updateRush(seconds);
  if (over)
    overTime += seconds;

  // bóng ma của vòng nhanh nhất
  Racer &me = racers[0];
  if (setup.rivals == 0 && clock > 0) {
    sinceRecord += seconds;
    if (sinceRecord >= 0.05f && me.ride.laps > 0) {
      sinceRecord = sinceRecord >= 1 ? 0 : sinceRecord - 0.05f;
      recording.steps.push_back({me.ride.s, me.ride.x, me.ride.yaw, me.ride.height});
    }
    if (ghostBody && best.steps.size() > 2 && me.ride.laps > 0) {
      const float at = (clock - me.lapStart) / 0.05f;
      const size_t k = static_cast<size_t>(at);
      const bool shown = k + 1 < best.steps.size();
      if (shown) {
        const auto &a = best.steps[k], &b = best.steps[k + 1];
        const float t = at - k;
        ghostRide.spec = setup.ship;
        ghostRide.along = 60;
        ghostRide.s = a[0] + track.gap(a[0], b[0]) * t;
        ghostRide.x = a[1] + (b[1] - a[1]) * t;
        ghostRide.yaw = a[2] + (b[2] - a[2]) * t;
        ghostRide.height = a[3] + (b[3] - a[3]) * t;
        ghostBody->follow(track, ghostRide, seconds, false);
        // sát quá thì ẩn đi, kẻo che mất đường
        if (std::abs(track.gap(ghostRide.s, me.ride.s)) < 7)
          ghostBody->setVisible(false);
      } else {
        ghostBody->setVisible(false);
      }
    }
  }

  // tiếng động cơ, tiếng gió theo tốc độ của mình
  Audio &audio = engine.audio;
  if (hum == NO_VOICE) {
    hum = audio.play(sounds.engine, {.volume = 0.2f, .loop = true, .priority = 1});
    windVoice = audio.play(sounds.wind, {.volume = 0, .loop = true, .priority = 1});
  }
  const float share = me.ride.getSpeed() / me.ride.getTop();
  audio.setPitch(hum, clock < 0 ? 0.6f + 0.25f * player.gas : 0.6f + 0.95f * share + (me.ride.turbo > 0 ? 0.25f : 0.0f) + (me.ride.boosting ? 0.12f : 0.0f));
  audio.setVolume(hum, me.ride.broken > 0 ? 0.0f : 0.13f + 0.07f * share);
  audio.setPitch(windVoice, 0.6f + 0.7f * share);
  audio.setVolume(windVoice, 0.35f * share * share);
  untilScrape -= seconds;
  if (me.ride.scrape > 0.8f && untilScrape < 0 && me.ride.broken <= 0) {
    untilScrape = 0.16f;
    audio.play(sounds.scrape, {.volume = 0.3f, .pitch = 0.9f + 0.2f * random(0, 1)});
  }
}

void Race::aimCamera(Camera &camera, float seconds) {
  const Racer &me = racers[0];
  const Ride &ride = me.ride;
  const float share = ride.getSpeed() / ride.getTop();
  const auto ease = [&](float rate) { return seconds > 0 ? 1 - std::exp(-rate * seconds) : 1.0f; };
  cameraX += (ride.x - cameraX) * ease(7);
  cameraLift += (ride.height - cameraLift) * ease(6);
  shake = (std::max)(0.0f, shake - seconds * 2.2f);
  shakeClock += seconds;
  const float push = ride.turbo > 0 ? 0.24f : ride.boosting ? 0.13f : 0.0f;
  lens += (1.02f + 0.30f * std::clamp(share, 0.0f, 1.2f) + push - lens) * ease(4);
  camera.fovY = lens;

  Vec3 place, look, up;
  if (over && overTime > 1.2f) { // về đích: camera lượn quanh tàu
    const float angle = overTime * 0.45f;
    const Track::Lane lane = track.at(ride.s);
    const Vec3 ship = me.body->place;
    place = ship + lane.forward * (std::cos(angle) * 9.5f) + lane.right * (std::sin(angle) * 8) + lane.up * 4.2f;
    look = ship + lane.up * 0.6f;
    up = lane.up;
  } else if (cameraMode == 2) {
    const Track::Lane lane = track.at(ride.s);
    place = lane.place + lane.right * ride.x + lane.up * (1.75f + ride.height) + lane.forward * 1.0f;
    const Vec3 way = lane.forward * std::cos(ride.yaw * 0.7f) + lane.right * std::sin(ride.yaw * 0.7f);
    look = place + way * 20 - lane.up * 0.8f;
    up = (lane.up + lane.right * (ride.lean * 0.25f)).normalize();
  } else {
    const float back = (cameraMode == 1 ? 12.5f : 8.4f) - 1.2f * (std::min)(1.0f, share) + (ride.turbo > 0 ? 1.6f : 0.0f), high = cameraMode == 1 ? 4.6f : 3.2f;
    const Track::Lane behind = track.at(ride.s - back), ahead = track.at(ride.s + 17);
    place = behind.place + behind.right * (cameraX * 0.9f) + behind.up * (high + cameraLift * 0.75f);
    look = ahead.place + ahead.right * (cameraX * 0.72f + ride.yaw * 5) + ahead.up * (1.5f + cameraLift * 0.7f);
    const Track::Lane here = track.at(ride.s);
    up = (here.up + here.right * (ride.lean * 0.12f)).normalize();
  }
  cameraUp = (cameraUp + (up - cameraUp) * ease(9)).normalize();
  if (shake > 0) {
    const float s = shake * shake * 0.35f;
    place = place + cameraUp * (s * std::sin(shakeClock * 61)) + track.at(ride.s).right * (s * std::sin(shakeClock * 47 + 1));
  }
  aimAt(camera, place, (look - place).normalize(), cameraUp);
}

void Race::flyBy(Camera &camera, float time) {
  const float s = 60 + time * 34;
  const Track::Lane here = track.at(s), ahead = track.at(s + 46);
  const Vec3 place = here.place + here.up * (9 + 3 * std::sin(time * 0.5f)) + here.right * (8 * std::sin(time * 0.33f));
  aimAt(camera, place, (ahead.place + ahead.up * 2 - place).normalize(), here.up);
  camera.fovY = 1.15f;
}
