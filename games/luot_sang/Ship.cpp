#include "games/luot_sang/Ship.h"

static const float HOVER = 0.9f, GRAVITY = 34, HALF = 1.5f; // lơ lửng cách mặt đường, sức hút, nửa bề ngang

const std::vector<ShipSpec> &getShips() {
  static const std::vector<ShipSpec> ships = {
      {"Én Bạc", "Xưởng Hải Âu", 92, 26, 1.30f, 4.4f, 100, 0, 0},
      {"Bọ Lửa", "Lò Số Bảy", 90, 34, 1.42f, 5.2f, 80, 900, 1},
      {"Voi Thép", "Mỏ Bắc", 97, 23, 1.16f, 4.0f, 150, 1600, 2},
      {"Tia Chớp", "Viện Ánh Sáng", 101, 31, 1.36f, 4.8f, 90, 3200, 3}};
  return ships;
}

ShipSpec upgraded(const ShipSpec &spec, const Upgrades &upgrades) {
  ShipSpec out = spec;
  out.top *= 1 + 0.016f * upgrades.levels[0];
  out.push *= 1 + 0.07f * upgrades.levels[1];
  out.turn *= 1 + 0.03f * upgrades.levels[2];
  out.grip *= 1 + 0.05f * upgrades.levels[2];
  out.shield *= 1 + 0.10f * upgrades.levels[3];
  return out;
}

void Ride::hurt(float damage) {
  if (broken > 0 || guard > 0)
    return;
  shield -= damage;
  if (shield <= 0) {
    shield = 0;
    broken = 2.4f;
  }
}

void Ride::respawn() {
  shield = spec.shield * 0.45f;
  x = std::clamp(x, -3.0f, 3.0f) * 0.4f;
  yaw = across = height = rise = stun = turbo = 0;
  along = getTop() * 0.35f;
  guard = 1.6f;
}

void Ride::step(const Track &track, const Control &control, float seconds, float help) {
  knock = 0;
  landed = false;
  guard = (std::max)(0.0f, guard - seconds);
  if (broken > 0) {
    broken -= seconds;
    along *= (std::max)(0.0f, 1 - seconds * 3);
    if (broken <= 0)
      respawn();
    boosting = false;
    return;
  }
  const Track::Lane lane = track.at(s);
  const bool flying = height > 0.25f;
  turbo = (std::max)(0.0f, turbo - seconds);
  stun = (std::max)(0.0f, stun - seconds);
  const float steer = stun > 0 ? std::sin(stun * 20) * 0.7f : std::clamp(control.steer, -1.0f, 1.0f);
  const float airbrake = stun > 0 ? 0.0f : static_cast<float>(control.airRight) - static_cast<float>(control.airLeft);
  const bool bothAir = control.airLeft && control.airRight;

  boosting = control.boost && shield > 6 && stun <= 0;
  if (boosting)
    shield -= 15 * seconds;
  if (track.isInPit(s, x) && !boosting)
    shield = (std::min)(spec.shield, shield + 34 * seconds);

  // lái: mũi tàu quay, càng nhanh càng khó bẻ
  const float speed = getSpeed(), top = getTop();
  const float agile = spec.turn * (1.12f - 0.3f * std::clamp(speed / (top * 1.3f), 0.0f, 1.0f)) * (flying ? 0.5f : 1.0f);
  yaw += (steer + airbrake * 0.62f) * agile * seconds;

  // đẩy theo mũi tàu
  float limit = top * help, force = spec.push * help;
  if (boosting) {
    limit *= 1.2f;
    force *= 1.9f;
  }
  if (turbo > 0) {
    limit *= 1.3f;
    force *= 3.2f;
  }
  if (stun > 0)
    force *= 0.2f;
  const Vec3 nose(std::sin(yaw), 0, std::cos(yaw)); // x: sang phải, z: dọc đường
  if (control.gas && !control.brake && speed < limit) {
    const float share = force * (1 - 0.72f * speed / limit) * seconds * 1.6f;
    across += nose.x * share;
    along += nose.z * share;
  }
  float drag = speed > limit ? 0.55f * (speed / limit - 1) + 0.35f : control.gas ? 0.0f : 0.22f;
  if (control.brake || bothAir)
    drag += 0.8f;
  else if (airbrake != 0)
    drag += 0.10f;
  across *= 1 - drag * seconds;
  along *= 1 - drag * seconds;

  // bám đường: phần vận tốc trượt ngang so với mũi tàu tắt dần, một phần đổi thành chạy tới
  const float ahead = across * nose.x + along * nose.z, slip = across * nose.z - along * nose.x;
  const float hold = spec.grip * (airbrake != 0 ? 0.62f : 1.0f) * (flying ? 0.25f : 1.0f);
  const float keep = std::exp(-hold * seconds), lost = slip * (1 - keep);
  const float pushed = ahead + std::abs(lost) * 0.42f * (ahead > 0);
  across = nose.x * pushed + nose.z * slip * keep;
  along = nose.z * pushed - nose.x * slip * keep;

  // đi tới. Đường cong thì hướng đường quay đi, tàu thấy như mình bị kéo ra mép ngoài.
  const float before = s;
  const float ds = along * seconds / (std::max)(0.35f, 1 - lane.bend * x);
  s += ds;
  x += across * seconds;
  const float turned = lane.bend * ds, c = std::cos(turned), n = std::sin(turned);
  const float oldAlong = along;
  along = along * c + across * n;
  across = across * c - oldAlong * n;
  yaw = std::clamp(std::remainder(yaw - turned, 2 * PI), -1.3f, 1.3f);
  if (std::abs(steer) < 0.05f && airbrake == 0) // buông tay thì mũi tự xuôi theo đường
    yaw *= std::exp(-1.1f * seconds);
  if (s >= track.getLength()) {
    s -= track.getLength();
    laps++;
  } else if (s < 0) {
    s += track.getLength();
    laps--;
  }
  (void)before;

  // lên xuống: qua đỉnh dốc nhanh quá thì bay khỏi mặt đường
  const float lift = along * along * lane.crest; // đường gục xuống nhanh hơn mức sức hút kéo được
  rise += (lift - GRAVITY) * seconds;
  height += rise * seconds;
  if (height <= 0) {
    if (rise < -7 && airTime > 0.25f)
      landed = true;
    height = 0;
    rise = (std::max)(0.0f, -rise * 0.12f);
    if (rise < 1)
      rise = 0;
    airTime = 0;
  } else {
    airTime += seconds;
  }
  height = (std::min)(height, 14.0f);

  // hai thành đường
  const float edge = track.at(s).width / 2 - HALF - 0.5f;
  scrape = (std::max)(0.0f, scrape - seconds * 5);
  if (std::abs(x) > edge) {
    const float side = x > 0 ? 1.0f : -1.0f, hit = across * side;
    x = edge * side;
    if (hit > 0) {
      if (hit > 5) {
        knock = hit;
        hurt((hit - 5) * 0.55f);
        along *= 1 - (std::min)(0.45f, hit * 0.011f);
      }
      across = -across * 0.32f;
      yaw -= side * (std::min)(0.25f, 0.05f + hit * 0.008f) * (yaw * side > 0 ? 1.0f : 0.0f);
    }
    scrape = 1;
    along *= 1 - 0.95f * seconds; // cọ thành thì chậm hẳn và mòn khiên, không ai thắng bằng cách trượt dọc tường
    hurt(9 * seconds);
  }
  const float wanted = std::clamp(steer + airbrake * 0.8f, -1.4f, 1.4f) * 0.5f;
  lean += (wanted - lean) * (std::min)(1.0f, seconds * 7);
}

// ---------------------------- hình dáng ----------------------------

namespace {
struct Slice { // một lát cắt thân tàu
  float z, half, top, bottom, shoulder; // shoulder: vai rộng ở độ cao nào, từ 0 tới 1
};
} // namespace

static void loft(Builder &builder, const std::vector<Slice> &slices, const Color &paint, const Color &second, const Color &belly) {
  const auto ring = [](const Slice &s) {
    const float middle = s.bottom + (s.top - s.bottom) * s.shoulder;
    return std::array<Vec3, 6>{Vec3(-s.half * 0.42f, s.top, s.z), Vec3(-s.half, middle, s.z), Vec3(-s.half * 0.6f, s.bottom, s.z),
                               Vec3(s.half * 0.6f, s.bottom, s.z), Vec3(s.half, middle, s.z), Vec3(s.half * 0.42f, s.top, s.z)};
  };
  // z âm là mũi. Đi từ mũi về đuôi.
  for (size_t i = 0; i + 1 < slices.size(); i++) {
    const auto a = ring(slices[i]), b = ring(slices[i + 1]);
    for (int k = 0; k < 6; k++) {
      const int n = (k + 1) % 6;
      builder.color = k == 2 ? belly : k == 5 ? (i % 3 == 1 ? second : paint) : k == 0 || k == 4 ? paint : shade(paint, 0.7f);
      builder.quad(b[k], b[n], a[n], a[k]);
    }
  }
  const auto close = [&](const std::array<Vec3, 6> &r, bool front) {
    builder.color = front ? paint : Color{40, 42, 50};
    for (int k = 1; k + 1 < 6; k++)
      front ? builder.triangle(r[0], r[k], r[k + 1]) : builder.triangle(r[0], r[k + 1], r[k]);
  };
  close(ring(slices.front()), true);
  close(ring(slices.back()), false);
}

// cánh phẳng dày thick, bốn góc theo mặt trên
static void wing(Builder &builder, Vec3 a, Vec3 b, Vec3 c, Vec3 d, float thick, bool mirror, const Color &color) {
  if (mirror) {
    for (Vec3 *p : {&a, &b, &c, &d})
      p->x = -p->x;
    std::swap(b, d);
  }
  const Vec3 down(0, -thick, 0);
  builder.color = color;
  builder.quad(a, b, c, d);
  builder.quad(d + down, c + down, b + down, a + down);
  builder.color = shade(color, 0.6f);
  builder.quad(a + down, b + down, b, a);
  builder.quad(b + down, c + down, c, b);
  builder.quad(c + down, d + down, d, c);
  builder.quad(d + down, a + down, a, d);
}

std::shared_ptr<Mesh> makeHull(int body, const Color &paint, const Color &second) {
  Builder b;
  const Color belly{52, 56, 68}, steel{126, 134, 150};
  if (body == 0) { // Én Bạc: mũi nhọn, cánh cụp về sau
    loft(b, {{-3.3f, 0.10f, 0.02f, -0.10f, 0.5f}, {-2.0f, 0.42f, 0.24f, -0.2f, 0.4f}, {-0.6f, 0.72f, 0.52f, -0.28f, 0.4f}, {0.8f, 0.78f, 0.56f, -0.28f, 0.45f}, {2.2f, 0.58f, 0.40f, -0.2f, 0.5f}}, paint, second, belly);
    for (const bool m : {false, true}) {
      wing(b, {0.6f, 0.05f, 1.9f}, {1.75f, -0.08f, 2.5f}, {1.75f, -0.08f, 1.5f}, {0.6f, 0.05f, -0.5f}, 0.09f, m, second);
      wing(b, {1.62f, 0.62f, 2.7f}, {1.8f, 0.62f, 2.7f}, {1.8f, -0.05f, 1.5f}, {1.66f, -0.05f, 1.5f}, 0.05f, m, paint);
    }
  } else if (body == 1) { // Bọ Lửa: ngắn, hai càng phía trước
    loft(b, {{-1.7f, 0.42f, 0.16f, -0.18f, 0.4f}, {-0.8f, 0.8f, 0.46f, -0.28f, 0.4f}, {0.5f, 0.95f, 0.66f, -0.3f, 0.4f}, {1.9f, 0.7f, 0.46f, -0.22f, 0.5f}}, paint, second, belly);
    for (const bool m : {false, true}) {
      wing(b, {0.6f, 0.02f, -0.4f}, {1.35f, 0.02f, -0.3f}, {1.2f, -0.1f, -2.9f}, {0.85f, -0.1f, -2.9f}, 0.22f, m, second);
      wing(b, {0.7f, 0.3f, 2.1f}, {1.7f, 0.55f, 2.2f}, {1.6f, 0.4f, 1.3f}, {0.8f, 0.3f, 0.6f}, 0.1f, m, paint);
    }
  } else if (body == 2) { // Voi Thép: to bản, vai vuông, hai ống đẩy lớn
    loft(b, {{-2.7f, 0.5f, 0.12f, -0.24f, 0.6f}, {-1.6f, 0.86f, 0.46f, -0.34f, 0.6f}, {0.2f, 1.0f, 0.74f, -0.36f, 0.6f}, {2.0f, 0.92f, 0.66f, -0.3f, 0.6f}}, paint, second, belly);
    for (const bool m : {false, true}) {
      const float side = m ? -1.0f : 1.0f;
      b.color = steel;
      b.tube(Vec3(side * 1.42f, 0.08f, 2.4f), 0.44f, 0.36f, 3.0f, 8, Quat::around(Vec3(1, 0, 0), -PI / 2));
      b.color = second;
      b.tube(Vec3(side * 1.42f, 0.08f, 0.5f), 0.47f, 0.47f, 0.6f, 8, Quat::around(Vec3(1, 0, 0), -PI / 2));
    }
    wing(b, {-1.5f, 1.05f, 2.4f}, {1.5f, 1.05f, 2.4f}, {1.5f, 1.05f, 1.7f}, {-1.5f, 1.05f, 1.7f}, 0.1f, false, second);
    for (const float x : {-0.8f, 0.8f}) {
      b.color = steel;
      b.box(Vec3(x, 0.84f, 2.05f), Vec3(0.1f, 0.4f, 0.5f));
    }
  } else { // Tia Chớp: hai thân mảnh nối bằng cánh ngang
    for (const float x : {-0.78f, 0.78f}) {
      Builder half;
      std::vector<Slice> slices = {{-3.5f, 0.07f, 0.0f, -0.08f, 0.5f}, {-1.6f, 0.26f, 0.2f, -0.18f, 0.5f}, {0.6f, 0.36f, 0.36f, -0.24f, 0.5f}, {2.4f, 0.26f, 0.26f, -0.16f, 0.5f}};
      loft(half, slices, paint, second, belly);
      const auto mesh = half.build();
      for (size_t k = 0; k + 2 < mesh->indices.size(); k += 3) {
        const auto at = [&](int i) { return mesh->vertices[mesh->indices[k + i]].positon + Vec3(x, 0, 0); };
        b.color = mesh->triangleColors.empty() ? Color{255, 255, 255} : mesh->triangleColors[k / 3];
        b.triangle(at(0), at(1), at(2));
      }
    }
    loft(b, {{-1.2f, 0.2f, 0.18f, -0.08f, 0.5f}, {-0.1f, 0.46f, 0.52f, -0.16f, 0.4f}, {1.2f, 0.5f, 0.5f, -0.16f, 0.5f}, {2.0f, 0.36f, 0.3f, -0.1f, 0.5f}}, second, paint, belly);
    for (const bool m : {false, true}) {
      wing(b, {0.2f, 0.02f, 1.6f}, {1.9f, 0.1f, 2.2f}, {1.8f, 0.1f, 1.2f}, {0.2f, 0.02f, 0.0f}, 0.08f, m, paint);
      wing(b, {0.74f, 1.0f, 2.8f}, {0.84f, 1.0f, 2.8f}, {0.84f, 0.3f, 1.2f}, {0.74f, 0.3f, 1.2f}, 0.05f, m, second);
    }
  }
  return b.build();
}

static std::array<Vec3, 2> nozzlesOf(int body) {
  switch (body) {
  case 0: return {Vec3(-0.3f, 0.1f, 2.25f), Vec3(0.3f, 0.1f, 2.25f)};
  case 1: return {Vec3(-0.36f, 0.12f, 1.95f), Vec3(0.36f, 0.12f, 1.95f)};
  case 2: return {Vec3(-1.42f, 0.08f, 2.4f), Vec3(1.42f, 0.08f, 2.4f)};
  default: return {Vec3(-0.78f, 0.05f, 2.45f), Vec3(0.78f, 0.05f, 2.45f)};
  }
}

static constexpr size_t TRAIL = 26;

ShipBody::ShipBody(Engine &engine, int body, const Color &paint, const Color &glow) : engine(engine), scene(engine.render.getScene()), paint(paint) {
  hull.mesh = makeHull(body, paint, mixColor(paint, {250, 250, 255}, 0.72f));
  hull.gloss = 0.55f;
  hull.matter = Matter::METAL;
  hull.name = "tàu";
  nozzles = nozzlesOf(body);

  Builder cockpit;
  const float back = body == 2 ? 0.3f : body == 3 ? 0.4f : 0.2f, high = body == 2 ? 0.72f : body == 1 ? 0.6f : 0.5f;
  cockpit.quad({-0.26f, high - 0.1f, back + 0.5f}, {0.26f, high - 0.1f, back + 0.5f}, {0.2f, high + 0.24f, back}, {-0.2f, high + 0.24f, back});
  cockpit.quad({-0.2f, high + 0.24f, back}, {0.2f, high + 0.24f, back}, {0.22f, high - 0.12f, back - 1.0f}, {-0.22f, high - 0.12f, back - 1.0f});
  for (const float side : {-1.0f, 1.0f}) {
    const Vec3 a(side * 0.26f, high - 0.1f, back + 0.5f), b(side * 0.2f, high + 0.24f, back), c(side * 0.22f, high - 0.12f, back - 1.0f);
    side > 0 ? cockpit.triangle(a, c, b) : cockpit.triangle(a, b, c);
  }
  glass.mesh = cockpit.build();
  glass.color = {30, 40, 70};
  glass.gloss = 0.95f;
  glass.name = "buồng lái";

  Builder trim; // viền sáng dọc thân và trong ống đẩy
  for (const Vec3 &n : nozzles)
    trim.tube(n - Vec3(0, 0, 0.12f), 0.2f, 0.2f, 0.16f, 8, Quat::around(Vec3(1, 0, 0), PI / 2));
  for (const float side : {-1.0f, 1.0f})
    trim.box(Vec3(side * (body == 2 ? 1.0f : 0.72f), 0.12f, 0.5f), Vec3(0.05f, 0.05f, 1.6f));
  trimLight.mesh = trim.build();
  trimLight.color = glow;
  trimLight.glow = 1.6f;
  trimLight.castsShadow = false;
  trimLight.name = "viền sáng tàu";

  Builder cone;
  cone.tube(Vec3(), 0.19f, 0, 1, 8, Quat::around(Vec3(1, 0, 0), PI / 2));
  const auto shape = cone.build();
  for (Model &flame : flames) {
    flame.mesh = shape;
    flame.color = glow;
    flame.glow = 2.4f;
    flame.castsShadow = false;
    flame.name = "lửa đẩy";
  }

  auto pictures = std::make_shared<std::vector<Texture>>();
  for (size_t i = 0; i < TRAIL; i++) {
    const float t = static_cast<float>(i + 1) / TRAIL;
    pictures->emplace_back(1, std::vector<Texel>{{{255, 255, 255}, static_cast<uint8_t>(16 + 140 * t * t)}});
  }
  ribbon.mesh = std::make_shared<Mesh>();
  ribbon.mesh->textures = pictures;
  ribbon.color = glow;
  ribbon.glow = 1.5f;
  ribbon.castsShadow = false;
  ribbon.visible = false;
  ribbon.name = "dải sáng";

  bubble.mesh = std::make_shared<Mesh>(Mesh::createSphere(1, 14));
  bubble.scale = Vec3(2.3f, 1.4f, 3.7f);
  bubble.color = {120, 210, 255};
  bubble.refraction = 1.1f;
  bubble.glow = 0.12f;
  bubble.castsShadow = false;
  bubble.visible = false;
  bubble.name = "khiên";

  light.setColor(lightOf(glow));
  smoke.settings.rate = 0;
  for (Model *one : {&hull, &glass, &trimLight, &flames[0], &flames[1], &ribbon, &bubble}) {
    one->takesDecals = false;
    scene.addModel(one);
  }
  scene.addLight(&light);
  scene.addParticles(&sparks);
  scene.addParticles(&smoke);
}

ShipBody::~ShipBody() {
  for (Model *one : {&hull, &glass, &trimLight, &flames[0], &flames[1], &ribbon, &bubble})
    scene.removeModel(one);
  scene.removeLight(&light);
  scene.removeParticles(&sparks);
  scene.removeParticles(&smoke);
}

void ShipBody::setVisible(bool visible) {
  for (Model *one : {&hull, &glass, &trimLight, &flames[0], &flames[1]})
    one->visible = one->castsShadow = visible;
  trimLight.castsShadow = flames[0].castsShadow = flames[1].castsShadow = false;
  if (!visible) {
    ribbon.visible = bubble.visible = false;
    light.setIntensity(0);
  }
}

void ShipBody::setGhost() {
  for (Model *one : {&hull, &glass}) {
    one->refraction = 1.12f;
    one->gloss = 0;
    one->color = {150, 220, 255};
    one->glow = 0.15f;
    one->castsShadow = false;
  }
}

void ShipBody::pose(const Vec3 &where, const Quat &how, float seconds, float power) {
  clock += seconds;
  place = where;
  turn = how;
  for (Model *one : {&hull, &glass, &trimLight, &bubble}) {
    one->position = place;
    one->orientation = turn;
  }
  bubble.position = place + turn.rotate(Vec3(0, 0.1f, -0.2f));
  for (int i = 0; i < 2; i++) {
    flames[i].position = place + turn.rotate(nozzles[i]);
    flames[i].orientation = turn;
    const float flicker = 0.85f + 0.15f * std::sin(clock * 47 + i * 2);
    flames[i].scale = Vec3(0.75f + 0.5f * power, 0.75f + 0.5f * power, (0.3f + 2.2f * power) * flicker);
  }
  light.setPosition(place + turn.rotate(Vec3(0, 0.7f, 3.0f)));
  light.setIntensity(0.35f + 0.7f * power);
}

void ShipBody::follow(const Track &track, const Ride &ride, float seconds, bool lit) {
  const Track::Lane lane = track.at(ride.s);
  shownLean += (ride.lean - shownLean) * (std::min)(1.0f, seconds * 9);
  const float pitch = std::clamp(ride.rise * 0.012f, -0.2f, 0.2f);
  shownPitch += (pitch - shownPitch) * (std::min)(1.0f, seconds * 6);
  const float bob = 0.07f * std::sin(clock * 3.1f + lane.width * 9);
  const Vec3 where = lane.place + lane.right * ride.x + lane.up * (HOVER + ride.height + bob);
  const Quat along = Quat::fromAxes(lane.right, lane.up, lane.forward * -1);
  const Quat how = along * Quat::around(Vec3(0, 1, 0), -ride.yaw) * Quat::around(Vec3(0, 0, 1), -shownLean) * Quat::around(Vec3(1, 0, 0), shownPitch);
  const float speed = ride.getSpeed() / (std::max)(1.0f, ride.getTop());
  const float power = ride.turbo > 0 ? 1.7f : ride.boosting ? 1.35f : std::clamp(speed, 0.1f, 1.0f) * 0.85f;
  pose(where, how, seconds, power);
  const bool alive = ride.broken <= 0;
  setVisible(alive);
  if (!lit || !alive)
    light.setIntensity(0);
  bubble.visible = alive && ride.guard > 0;

  // dải sáng kéo sau đuôi, dài theo tốc độ
  if (seconds > 0) {
    const Vec3 tail = place + turn.rotate(Vec3(0, 0.12f, 2.4f)), side = turn.rotate(Vec3(0.55f, 0, 0));
    if (alive && speed > 0.25f)
      path.emplace_back(tail - side, tail + side);
    else if (!path.empty())
      path.erase(path.begin());
    while (path.size() > TRAIL + 1)
      path.erase(path.begin());
  }
  Mesh &mesh = *ribbon.mesh;
  mesh.vertices.clear();
  mesh.indices.clear();
  mesh.cornerUVs.clear();
  mesh.triangleTextures.clear();
  ribbon.visible = path.size() > 2;
  if (ribbon.visible) {
    for (size_t i = 0; i < path.size(); i++) {
      const float narrow = 0.12f + 0.88f * i / path.size();
      const Vec3 middle = (path[i].first + path[i].second) * 0.5f, half = (path[i].second - path[i].first) * (0.5f * narrow);
      mesh.vertices.emplace_back(middle - half, lane.up);
      mesh.vertices.emplace_back(middle + half, lane.up);
    }
    for (uint32_t i = 0; i + 1 < path.size(); i++) {
      const uint32_t a = i * 2, b = a + 1, c = a + 2, d = a + 3;
      for (const uint32_t k : {a, b, d, a, d, c, a, d, b, a, c, d})
        mesh.indices.push_back(k);
      mesh.cornerUVs.insert(mesh.cornerUVs.end(), 12, Vec2(0, 0));
      mesh.triangleTextures.insert(mesh.triangleTextures.end(), 4, static_cast<uint16_t>(TRAIL - (path.size() - 1) + i));
    }
    ribbon.glow = ride.turbo > 0 || ride.boosting ? 2.4f : 1.3f;
  }

  sparks.position = place + turn.rotate(Vec3((ride.x > 0 ? 1 : -1) * 1.4f, -0.1f, 0.3f));
  sparks.direction = lane.up * 0.7f - lane.forward * 0.2f;
  if (ride.scrape > 0.9f && alive && seconds > 0)
    sparks.burst(4);
  if (ride.knock > 5)
    sparks.burst(static_cast<int>((std::min)(40.0f, ride.knock * 2)));
  sparks.update(seconds);
  smoke.position = place;
  if (alive && ride.shield < ride.spec.shield * 0.3f && std::fmod(clock, 0.05f) < seconds)
    smoke.burst(1);
  smoke.update(seconds);
}
