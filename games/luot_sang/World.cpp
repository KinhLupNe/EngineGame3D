#include "games/luot_sang/World.h"
#include "engine/platform/Parallel.h"
#include "modules/craft/Plants.h"

const WorldInfo &getWorld(int world) {
  static const WorldInfo worlds[] = {{"Vịnh Neon", "Đêm, thành phố trên mặt nước", {40, 224, 255}, {255, 60, 170}},
                                     {"Hẻm Pha Lê", "Hoàng hôn giữa khe núi đỏ", {255, 170, 60}, {190, 110, 255}},
                                     {"Trạm Quỹ Đạo", "Ngoài không gian, lộn vòng", {120, 230, 255}, {255, 214, 120}},
                                     {"Đỉnh Cực Quang", "Đêm tuyết dưới dải sáng xanh", {90, 255, 180}, {130, 170, 255}}};
  return worlds[world];
}

static const Color STEEL{150, 158, 176}, DARK{44, 48, 62};

World::World(Engine &engine, const Track &track, int world, bool twilight)
  : engine(engine), scene(engine.render.getScene()), track(track), world(world), twilight(twilight) {
  low = high = track.getSample(0).place;
  for (size_t i = 0; i < track.getSampleCount(); i += 5) {
    const Vec3 &p = track.getSample(i).place;
    low = Vec3((std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z));
    high = Vec3((std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z));
  }
  buildRoad();
  buildPads();
  buildArches();
  switch (world) {
  case 0:
    buildSea(twilight ? Color{42, 40, 78} : Color{16, 26, 52}, 0, 900);
    buildCity();
    break;
  case 1:
    buildLand(false);
    buildCanyonDress();
    break;
  case 2:
    buildSpace();
    break;
  default:
    buildLand(true);
    buildSnowDress();
  }
  const float sunAngle = world == 0 ? 0.5f + PI : world == 1 ? 0.6f + PI : world == 2 ? -0.7f + PI : 2.6f;
  clouds = std::make_shared<CloudMap>(20 + world * 2 + twilight, world == 0 ? 0.55f : world == 1 ? 0.70f : world == 2 ? 0.6f : 0.48f, sunAngle);
  if (world == 1 || world == 3)
    ridges = std::make_shared<RidgeMap>(30 + world + twilight * 5, world == 3 ? 0.42f : 0.22f, world == 3 ? 1.0f : 0.35f, sunAngle);
  air.settings.spread = 3.15f;
  air.settings.speed = {0.1f, 0.8f};
  air.settings.area = 34;
  air.settings.life = {1.5f, 3};
  air.settings.fadeIn = 0.2f;
  air.settings.rate = world == 3 ? 90.0f : 34.0f;
  air.settings.limit = 260;
  air.settings.sizeStart = air.settings.sizeEnd = world == 3 ? 0.09f : 0.05f;
  air.settings.glow = world == 3 ? 0.5f : 1.4f;
  air.settings.additive = world != 3;
  air.settings.gravity = Vec3(0.5f, world == 3 ? -1.2f : 0.1f, 0);
  air.settings.colorStart = air.settings.colorEnd = world == 3 ? Color{240, 246, 255} : world == 1 ? Color{255, 190, 110} : getWorld(world).accent;
  scene.addParticles(&air);
  if (world == 0) {
    rain.mesh = std::make_shared<Mesh>();
    rain.mesh->textures = onePicture(Texture(1, {Texel{{255, 255, 255}, 70}}));
    rain.color = {190, 215, 255};
    rain.glow = 0.55f;
    rain.castsShadow = false;
    rain.takesDecals = false;
    rain.name = "mưa";
    scene.addModel(&rain);
  }
  setSky();
}

Model &World::put(std::shared_ptr<Mesh> mesh, const Vec3 &place, const Quat &turn, const char *name) {
  // không tô tam giác nào thì bỏ hẳn, để màu của vật còn có tác dụng
  if (std::ranges::all_of(mesh->triangleColors, [](const Color &c) { return c == Color{255, 255, 255}; }))
    mesh->triangleColors.clear();
  Model &one = fixed.emplace_back(place, std::move(mesh));
  one.orientation = turn;
  one.name = name;
  one.takesDecals = false;
  scene.addModel(&one);
  return one;
}

void World::lamp(const Vec3 &place, const Color &color, float radius, float power) {
  lamps.push_back({PointLight(place, radius, lightOf(color), 0), power});
  scene.addLight(&lamps.back().light);
}

// một dải bốn góc nối hai lát cắt của đường, toạ độ ảnh chạy liền theo quãng đường
static void strip(Mesh &mesh, const Vec3 &a, const Vec3 &b, const Vec3 &c, const Vec3 &d, float u0, float u1, float v0, float v1, const Color &color) {
  const Vec3 normal = ((b - a) * (d - a)).normalize();
  const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
  for (const Vec3 &p : {a, b, c, d})
    mesh.vertices.emplace_back(p, normal);
  const Vec2 uv[] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
  for (const int k : {0, 1, 2, 0, 2, 3}) {
    mesh.indices.push_back(first + k);
    mesh.cornerUVs.push_back(uv[k]);
  }
  mesh.triangleColors.insert(mesh.triangleColors.end(), 2, color);
}

static Pictures roadPicture(int world) {
  Texture picture = paintTexture(128, [&](int x, int y) {
    Dice speck(x * 7919 + y * 104729 + world);
    speck.next();
    const float grain = 0.93f + 0.07f * speck.next();
    if (world == 1) { // đá mài, mạch so le
      const int row = y / 32, shifted = (x + (row % 2) * 32) % 128;
      const bool joint = y % 32 < 2 || shifted % 64 < 2;
      return shade({255, 250, 244}, joint ? 0.42f : (0.8f + 0.12f * (((row * 7 + shifted / 64) * 5) % 4) / 3.0f) * grain);
    }
    if (world == 3) { // tấm băng có vết nứt
      const float vein = std::abs(std::sin(x * 0.098f + 2.2f * std::sin(y * 0.049f))) * std::abs(std::sin(y * 0.147f + 1.3f * std::sin(x * 0.049f)));
      const bool joint = y % 64 < 2 || x % 64 < 2;
      return shade({236, 246, 255}, joint ? 0.55f : (0.74f + 0.26f * vein) * grain);
    }
    // tấm kim loại, có rãnh và đinh
    const int px = x % 64, py = y % 32;
    const bool joint = px < 2 || py < 2, bolt = (px == 6 || px == 59) && (py == 6 || py == 27);
    const bool groove = px > 26 && px < 38 && py > 13 && py < 18;
    return shade({250, 252, 255}, joint ? 0.36f : bolt ? 0.55f : groove ? 0.62f : (0.86f + 0.1f * ((x / 64 + y / 32) % 2)) * grain);
  });
  picture.setReliefFromImage(world == 1 ? 4.0f : 3.0f);
  return onePicture(std::move(picture));
}

void World::buildRoad() {
  struct Skin {
    Color road, rail, under;
    float gloss;
    Matter matter;
  };
  const Skin skins[] = {{twilight ? Color{120, 124, 150} : Color{92, 100, 124}, {64, 70, 92}, {30, 34, 48}, 0.66f, Matter::METAL},
                        {{188, 150, 126}, {128, 92, 82}, {86, 60, 60}, 0.25f, Matter::STONE},
                        {{176, 186, 204}, {120, 130, 152}, {66, 72, 90}, 0.62f, Matter::METAL},
                        {{150, 176, 206}, {104, 124, 160}, {60, 72, 100}, 0.68f, Matter::GLASS}};
  const Skin &skin = skins[world];
  const WorldInfo &info = getWorld(world);
  const Pictures picture = roadPicture(world);
  const float length = track.getLength();
  const int pieces = static_cast<int>(length / 4), perChunk = 12;
  const float piece = length / pieces;
  for (int start = 0; start < pieces; start += perChunk) {
    auto road = std::make_shared<Mesh>(), left = std::make_shared<Mesh>(), right = std::make_shared<Mesh>();
    road->textures = picture;
    for (int i = start; i < (std::min)(start + perChunk, pieces); i++) {
      const float s0 = i * piece, s1 = s0 + piece;
      const Track::Lane a = track.at(s0), b = track.at(s1);
      const auto pa = [&](float x, float y) { return a.place + a.right * x + a.up * y; };
      const auto pb = [&](float x, float y) { return b.place + b.right * x + b.up * y; };
      const float wa = a.width / 2, wb = b.width / 2, v0 = s0 / 8, v1 = s1 / 8;
      const Color tint = shade(skin.road, (i / 6) % 2 ? 1.0f : 0.93f);
      strip(*road, pa(-wa, 0), pa(wa, 0), pb(wb, 0), pb(-wb, 0), -wa / 8, wa / 8, v0, v1, tint);
      // gầm
      strip(*road, pb(-wb * 0.8f, -1.3f), pb(wb * 0.8f, -1.3f), pa(wa * 0.8f, -1.3f), pa(-wa * 0.8f, -1.3f), -wa / 8, wa / 8, v1, v0, skin.under);
      for (const float side : {-1.0f, 1.0f}) {
        // thành đường: mặt trong dựng xiên, mặt trên, mặt ngoài
        const Vec3 a0 = pa(side * wa, 0), a1 = pa(side * (wa + 0.35f), 1.0f), a2 = pa(side * (wa + 0.95f), 1.0f), a3 = pa(side * wa * 0.8f, -1.3f);
        const Vec3 b0 = pb(side * wb, 0), b1 = pb(side * (wb + 0.35f), 1.0f), b2 = pb(side * (wb + 0.95f), 1.0f), b3 = pb(side * wb * 0.8f, -1.3f);
        const auto both = [&](const Vec3 &p, const Vec3 &q, const Vec3 &r, const Vec3 &t, const Color &color) {
          side > 0 ? strip(*road, p, q, r, t, 0, 0.12f, v0, v1, color) : strip(*road, q, p, t, r, 0, 0.12f, v0, v1, color);
        };
        both(a0, a1, b1, b0, skin.rail);
        both(a1, a2, b2, b1, shade(skin.rail, 1.25f));
        both(a2, a3, b3, b2, skin.under);
        // vạch sáng: sát mép đường và trên thành
        Mesh &glow = side > 0 ? *right : *left;
        const Vec3 c0 = pa(side * (wa - 0.55f), 0.03f), c1 = pa(side * (wa - 0.2f), 0.03f), d0 = pb(side * (wb - 0.55f), 0.03f), d1 = pb(side * (wb - 0.2f), 0.03f);
        side > 0 ? strip(glow, c0, c1, d1, d0, 0, 1, 0, 1, {255, 255, 255}) : strip(glow, c1, c0, d0, d1, 0, 1, 0, 1, {255, 255, 255});
        const Vec3 e0 = pa(side * (wa + 0.05f), 0.42f), e1 = pa(side * (wa + 0.12f), 0.72f), f0 = pb(side * (wb + 0.05f), 0.42f), f1 = pb(side * (wb + 0.12f), 0.72f);
        const Vec3 inward = a.right * (-side * 0.1f);
        side > 0 ? strip(glow, e0 + inward, e1 + inward, f1 + inward, f0 + inward, 0, 1, 0, 1, {255, 255, 255})
                 : strip(glow, e1 + inward, e0 + inward, f0 + inward, f1 + inward, 0, 1, 0, 1, {255, 255, 255});
        if (side > 0 && i % 6 < 2) // vạch đứt giữa đường
          strip(glow, pa(-0.16f, 0.03f), pa(0.16f, 0.03f), pb(0.16f, 0.03f), pb(-0.16f, 0.03f), 0, 1, 0, 1, {255, 255, 255});
      }
    }
    Model &surface = put(road, Vec3(), {}, "mặt đường");
    surface.gloss = skin.gloss;
    surface.matter = skin.matter;
    const std::shared_ptr<Mesh> sides[] = {left, right};
    for (int side = 0; side < 2; side++) {
      Model &line = put(sides[side], Vec3(), {}, "vạch sáng");
      line.color = side == 0 ? info.accent : info.second;
      line.glow = 1.25f;
      line.castsShadow = false;
    }
  }

  // làn hồi khiên: sọc chéo xanh lá nằm bên phải
  Mesh stripes;
  for (float s = track.pitFrom; s < track.pitTo; s += 4) {
    const Track::Lane a = track.at(s), b = track.at(s + 1.8f);
    const float in = a.width * 0.14f, out = a.width / 2 - 0.9f;
    strip(stripes, a.place + a.right * in + a.up * 0.04f, a.place + a.right * out + a.up * 0.04f + a.forward * 1.6f, b.place + b.right * out + b.up * 0.04f + b.forward * 1.6f,
          b.place + b.right * in + b.up * 0.04f, 0, 1, 0, 1, {255, 255, 255});
  }
  Model &pit = put(std::make_shared<Mesh>(std::move(stripes)), Vec3(), {}, "làn hồi khiên");
  pit.color = {70, 255, 120};
  pit.glow = 1.1f;
  pit.castsShadow = false;

  // vạch xuất phát ca rô và cổng lớn
  Mesh check;
  const Track::Lane line = track.at(0);
  for (int row = 0; row < 3; row++)
    for (int k = 0; k < 20; k++) {
      const float w = line.width / 20, x0 = -line.width / 2 + k * w;
      const Vec3 base = line.place + line.forward * (row * 1.2f) + line.up * 0.05f;
      strip(check, base + line.right * x0, base + line.right * (x0 + w), base + line.right * (x0 + w) + line.forward * 1.2f, base + line.right * x0 + line.forward * 1.2f, 0, 1, 0, 1,
            (k + row) % 2 ? Color{245, 245, 250} : Color{24, 24, 30});
    }
  put(std::make_shared<Mesh>(std::move(check)), Vec3(), {}, "vạch xuất phát").castsShadow = false;
}

static std::shared_ptr<Mesh> arrowMesh() {
  Mesh mesh;
  for (int i = 0; i < 3; i++) {
    const float z = 2.4f - i * 2.2f;
    for (const float side : {-1.0f, 1.0f}) {
      const Vec3 tip(0, 0, z - 1.5f), tail(0, 0, z), wing(side * 1.7f, 0, z + 1.2f), wingTail(side * 1.7f, 0, z + 2.5f);
      side > 0 ? strip(mesh, tail, wingTail, wing, tip, 0, 1, 0, 1, {255, 255, 255}) : strip(mesh, wingTail, tail, tip, wing, 0, 1, 0, 1, {255, 255, 255});
    }
  }
  return std::make_shared<Mesh>(std::move(mesh));
}

void World::buildPads() {
  const auto arrows = arrowMesh();
  Builder cell;
  cell.color = {255, 255, 255};
  cell.tube(Vec3(0, 0, 0), 1.7f, 1.5f, 0.05f, 6);
  const auto tile = cell.build();
  const auto gem = makeCrystal(0.5f, 1.5f, 6);
  for (const Track::Pad &pad : track.pads) {
    const Track::Lane lane = track.at(pad.s);
    const Quat turn = Quat::fromAxes(lane.right, lane.up, lane.forward * -1);
    const Vec3 place = lane.place + lane.right * pad.x + lane.up * 0.06f;
    Model &one = put(pad.kind == Track::PadKind::BOOST ? arrows : tile, place, turn, pad.kind == Track::PadKind::BOOST ? "ô tăng tốc" : "ô vũ khí");
    one.castsShadow = false;
    one.glow = 1.5f;
    one.color = pad.kind == Track::PadKind::BOOST ? Color{90, 220, 255} : Color{255, 210, 70};
    if (pad.kind == Track::PadKind::ITEM) {
      Model &float_ = put(gem, place + lane.up * 1.5f, turn, "vũ khí");
      float_.color = {255, 214, 90};
      float_.glow = 1.1f;
      float_.castsShadow = false;
      padModels.push_back(&float_);
    } else {
      padModels.push_back(&one);
    }
  }
}

// Khung bắc qua đường: chạy vèo qua thì mới thấy mình nhanh. Cổng xuất phát, khung đèn, và vài đoạn vòm sáng dày.
void World::buildArches() {
  const WorldInfo &info = getWorld(world);
  Builder frame, lights;
  int sinceFlush = 0;
  const auto flush = [&] {
    Model &a = put(frame.build(), Vec3(), {}, "khung bắc qua đường");
    a.gloss = 0.4f;
    a.matter = world == 1 ? Matter::STONE : Matter::METAL;
    Model &b = put(lights.build(), Vec3(), {}, "đèn khung");
    b.glow = 1.5f;
    b.castsShadow = false;
    sinceFlush = 0;
  };
  const auto arch = [&](float s, float tall, float thick, const Color &metal, const Color &glow, bool many) {
    const Track::Lane lane = track.at(s);
    const Quat turn = Quat::fromAxes(lane.right, lane.up, lane.forward * -1);
    const float half = lane.width / 2 + 1.6f;
    const auto bar = [&](Builder &builder, float x0, float y0, float x1, float y1, float size, float deep, float push = 0) {
      const Vec3 a = lane.place + lane.right * x0 + lane.up * y0, b = lane.place + lane.right * x1 + lane.up * y1;
      const Vec3 way = (b - a).normalize(), side = way * lane.forward;
      builder.box((a + b) * 0.5f - lane.forward * push, Vec3(lengthOf(b - a) + size * 0.6f, size, deep), Quat::fromAxes(way, side * -1, way * (side * -1)));
    };
    (void)turn;
    frame.color = metal;
    lights.color = glow;
    const float corner = tall * 0.68f, inset = half * 0.28f;
    const float points[][2] = {{-half, -0.8f}, {-half, corner}, {-half + inset, tall}, {half - inset, tall}, {half, corner}, {half, -0.8f}};
    for (int i = 0; i < 5; i++) {
      bar(frame, points[i][0], points[i][1], points[i + 1][0], points[i + 1][1], thick, thick * 1.4f);
      if (many || i == 2)
        bar(lights, points[i][0] * 0.955f, points[i][1] * 0.965f, points[i + 1][0] * 0.955f, points[i + 1][1] * 0.965f, thick * 0.35f, thick * 1.5f, 0.0f);
    }
    if (++sinceFlush >= 8)
      flush();
  };
  const Color metal = world == 1 ? Color{150, 100, 82} : world == 2 ? Color{190, 198, 214} : world == 3 ? Color{120, 146, 184} : Color{70, 76, 100};
  arch(2, 9.5f, 1.3f, metal, {255, 255, 255}, true);
  const float length = track.getLength();
  int number = 0;
  for (float s = 90; s < length - 60; s += 74, number++) {
    if (track.isInLoop(s))
      continue;
    const Color glow = number % 2 ? info.accent : info.second;
    arch(s, 7.4f, 0.55f, metal, glow, false);
    if (number % 2 == 0) {
      const Track::Lane lane = track.at(s);
      lamp(lane.place + lane.up * 6.0f, mixColor(glow, {255, 255, 255}, 0.25f), 30, world == 1 ? 0.5f : 0.95f);
    }
  }
  // hai đoạn vòm sáng, khung nọ sát khung kia
  for (const float at : {0.33f, 0.68f}) {
    const float from = at * length;
    if (track.isInLoop(from) || track.isInLoop(from + 170))
      continue;
    for (int i = 0; i < 13; i++)
      arch(from + i * 13, 6.6f, 0.34f, metal, mixColor(info.accent, info.second, i / 12.0f), true);
  }
  for (const auto &[from, to] : track.loops)
    for (float s = from; s < to; s += 26)
      arch(s, 6.8f, 0.4f, metal, info.second, true);
  flush();

  // mũi tên chỉ hướng ở khúc cua gắt
  const Quat stand = Quat::around(Vec3(1, 0, 0), PI / 2);
  (void)stand;
  float last = -200;
  for (float s = 0; s < length; s += 8) {
    const Track::Lane lane = track.at(s);
    if (std::abs(lane.bend) < 0.0085f || track.isInLoop(s) || s - last < 15)
      continue;
    last = s;
    const float side = lane.bend > 0 ? -1.0f : 1.0f; // đứng ở mép ngoài
    Mesh sign;
    const Vec3 base = lane.place + lane.right * (side * (lane.width / 2 + 0.8f)) + lane.up * 1.7f;
    const Vec3 ahead = lane.forward, up = lane.up;
    for (const float half : {1.0f, -1.0f}) {
      const Vec3 tip = base + ahead * 1.3f, tail = base + ahead * 0.2f, wing = base + up * (half * 0.95f) - ahead * 0.1f, wingTail = base + up * (half * 0.95f) - ahead * 1.2f;
      strip(sign, tail, tip, wing, wingTail, 0, 1, 0, 1, {255, 255, 255});
      strip(sign, wingTail, wing, tip, tail, 0, 1, 0, 1, {255, 255, 255});
    }
    Model &one = put(std::make_shared<Mesh>(std::move(sign)), Vec3(), {}, "mũi tên");
    one.color = world == 1 ? Color{255, 220, 90} : Color{255, 80, 60};
    one.glow = 1.4f;
    one.castsShadow = false;
    chevrons.push_back(&one);
  }
}

void World::buildSea(const Color &color, float level, float size) {
  const float repeat = 30;
  water = &put(makeWater(size, 60, repeat, 0.35f), Vec3(0, level, 0), {}, "mặt nước");
  water->color = color;
  water->gloss = 0.94f;
  water->matter = Matter::WATER;
  water->castsShadow = false;
  waterCell = repeat;
}

// ---------------------------- Vịnh Neon ----------------------------

void World::buildCity() {
  auto pictures = std::make_shared<std::vector<Texture>>();
  const Color glass[] = {{255, 214, 140}, {120, 220, 255}, {255, 130, 210}, {190, 160, 255}};
  for (int kind = 0; kind < 4; kind++)
    pictures->push_back(paintTexture(64, [&](int x, int y) {
      Dice own((x / 8) * 911 + (y / 8) * 6997 + kind * 77 + 5);
      own.next();
      const bool frame = x % 8 < 2 || y % 8 < 3, lit = own.next() < 0.34f;
      if (frame || !lit)
        return Color{static_cast<uint8_t>(frame ? 14 : 20), static_cast<uint8_t>(frame ? 16 : 24), static_cast<uint8_t>(frame ? 28 : 40)};
      return shade(glass[own.next() < 0.75f ? kind : (kind + 1) % 4], own.between(0.55f, 1));
    }));
  Dice dice(2077 + twilight);
  const float cell = 52;
  const auto ball = std::make_shared<Mesh>(Mesh::createSphere(1, 10));
  std::vector<std::pair<Vec3, float>> tall;
  for (float bz = low.z - 330; bz < high.z + 330; bz += cell * 4)
    for (float bx = low.x - 330; bx < high.x + 330; bx += cell * 4) {
      Builder block, neon;
      block.tile = 14;
      for (int k = 0; k < 16; k++) {
        const Vec3 place(bx + (k % 4 + dice.between(0.25f, 0.75f)) * cell, 0, bz + (k / 4 + dice.between(0.25f, 0.75f)) * cell);
        const float away = track.distanceTo(place);
        if (away < 34 || dice.next() < 0.22f)
          continue;
        const float wide = dice.between(14, 26), deep = dice.between(14, 26);
        const float height = (away < 90 ? dice.between(16, 62) : dice.between(40, 150)) * (dice.next() < 0.12f ? 1.5f : 1.0f);
        block.picture = static_cast<int>(dice.between(0, 3.99f));
        block.box(Vec3(place.x, height / 2 - 3, place.z), Vec3(wide, height + 6, deep));
        if (dice.next() < 0.5f) // tầng trên thụt vào
          block.box(Vec3(place.x, height * 1.12f, place.z), Vec3(wide * 0.62f, height * 0.25f, deep * 0.62f));
        const float roll = dice.next();
        neon.color = dice.next() < 0.5f ? getWorld(0).accent : getWorld(0).second;
        if (roll < 0.3f) { // viền sáng trên nóc
          for (const float side : {-1.0f, 1.0f}) {
            neon.box(Vec3(place.x, height + 0.2f, place.z + side * deep / 2), Vec3(wide + 0.6f, 0.7f, 0.7f));
            neon.box(Vec3(place.x + side * wide / 2, height + 0.2f, place.z), Vec3(0.7f, 0.7f, deep + 0.6f));
          }
        } else if (roll < 0.55f) { // vạch sáng dọc thân
          neon.box(Vec3(place.x + wide / 2 + 0.2f, height * 0.55f, place.z), Vec3(0.5f, height * 0.8f, 1.2f));
          neon.box(Vec3(place.x - wide / 2 - 0.2f, height * 0.55f, place.z), Vec3(0.5f, height * 0.8f, 1.2f));
        } else if (roll < 0.72f && away < 130) { // bảng quảng cáo
          neon.color = shade(neon.color, 0.8f);
          neon.box(Vec3(place.x, height * 0.7f, place.z + deep / 2 + 0.4f), Vec3(wide * 0.7f, height * 0.3f, 0.4f));
          neon.color = {255, 244, 214};
          for (int bar = 0; bar < 3; bar++)
            neon.box(Vec3(place.x, height * (0.62f + 0.08f * bar), place.z + deep / 2 + 0.7f), Vec3(wide * dice.between(0.25f, 0.55f), height * 0.03f, 0.2f));
        }
        if (height > 120)
          tall.emplace_back(Vec3(place.x, height, place.z), wide);
      }
      Model &houses = put(block.build(pictures), Vec3(), {}, "dãy nhà");
      houses.glow = twilight ? 0.8f : 1.0f;
      houses.matter = Matter::LIGHT;
      houses.castsShadow = false;
      Model &signs = put(neon.build(), Vec3(), {}, "đèn neon");
      signs.glow = 1.7f;
      signs.castsShadow = false;
    }
  // đèn pha quét trên nóc nhà cao
  Builder cone;
  cone.tube(Vec3(), 0.6f, 9, 130, 10);
  const auto beam = cone.build();
  auto pale = std::make_shared<Mesh>(*beam);
  pale->textures = onePicture(Texture(1, {Texel{{255, 255, 255}, 26}}));
  pale->cornerUVs.assign(pale->indices.size(), Vec2(0, 0));
  for (size_t i = 0; i < tall.size() && i < 7; i++) {
    Model &one = put(pale, tall[i].first, {}, "luồng đèn pha");
    one.color = i % 2 ? Color{150, 220, 255} : Color{255, 170, 230};
    one.glow = 0.9f;
    one.castsShadow = false;
    shafts.push_back(&one);
  }
  // xe bay
  Builder car;
  car.box(Vec3(), Vec3(1.6f, 0.7f, 4));
  const auto shape = car.build();
  for (int i = 0; i < 34; i++) {
    Flyer &one = flyers.emplace_back();
    const float height = dice.between(34, 95);
    const bool cross = i % 2;
    one.from = cross ? Vec3(low.x - 300, height, dice.between(low.z, high.z)) : Vec3(dice.between(low.x, high.x), height, low.z - 300);
    one.to = cross ? Vec3(high.x + 300, height, one.from.z) : Vec3(one.from.x, height, high.z + 300);
    if (i % 3 == 0)
      std::swap(one.from, one.to);
    one.phase = dice.next();
    one.pace = dice.between(0.018f, 0.04f);
    one.body.mesh = shape;
    one.body.color = i % 3 ? Color{255, 236, 190} : Color{255, 90, 70};
    one.body.glow = 2;
    one.body.castsShadow = false;
    one.body.orientation = cross ? Quat::around(Vec3(0, 1, 0), PI / 2) : Quat{};
    one.body.name = "xe bay";
    scene.addModel(&one.body);
  }
  // trụ đỡ đường cắm xuống nước
  Builder piers;
  piers.color = {48, 54, 74};
  for (float s = 0; s < track.getLength(); s += 60) {
    const Track::Lane lane = track.at(s);
    if (lane.up.y < 0.7f || lane.place.y > 80)
      continue;
    piers.tube(Vec3(lane.place.x, -4, lane.place.z), 2.0f, 1.3f, lane.place.y + 2.6f, 8);
  }
  Model &legs = put(piers.build(), Vec3(), {}, "trụ đỡ");
  legs.gloss = 0.3f;
}

// ---------------------------- đất: khe núi và núi tuyết ----------------------------

// Mỗi điểm trên mặt đất cách đường bao xa, đường ở đó cao bao nhiêu. Tính sẵn trên lưới vì phải hỏi hàng triệu lần.
World::Field::Field(const Track &track, const Vec3 &low, const Vec3 &high, float margin) : left(low.x - margin), near(low.z - margin) {
  columns = static_cast<int>((high.x - low.x + 2 * margin) / CELL) + 2;
  rows = static_cast<int>((high.z - low.z + 2 * margin) / CELL) + 2;
  spots.resize(static_cast<size_t>(columns) * rows);
  parallelFor(rows, [&](int first, int last) {
    for (int j = first; j < last; j++)
      for (int i = 0; i < columns; i++) {
        const float x = left + i * CELL, z = near + j * CELL;
        // độ cao lấy trung bình các khúc đường quanh đây, gần thì nặng hơn, để đất đổi cao thấp từ từ
        float best = 1e18f, floor = 1e9f, sum = 0, weights = 0;
        for (size_t k = 0; k < track.getSampleCount(); k += 5) {
          const Track::Lane &lane = track.getSample(k);
          const float d = (lane.place.x - x) * (lane.place.x - x) + (lane.place.z - z) * (lane.place.z - z);
          best = (std::min)(best, d);
          if (track.isInLoop(k * track.getLength() / track.getSampleCount()) && lane.up.y < 0.9f)
            continue;
          const float w = 1 / ((d + 900) * (d + 900));
          sum += lane.place.y * w;
          weights += w;
          if (d < 40 * 40)
            floor = (std::min)(floor, lane.place.y);
        }
        spots[static_cast<size_t>(j) * columns + i] = {std::sqrt(best), sum / weights, floor};
      }
  });
}

World::Field::Spot World::Field::at(float x, float z) const {
  const float u = std::clamp((x - left) / CELL, 0.0f, columns - 1.001f), v = std::clamp((z - near) / CELL, 0.0f, rows - 1.001f);
  const int i = static_cast<int>(u), j = static_cast<int>(v);
  const float fx = u - i, fz = v - j;
  const Spot &a = spots[static_cast<size_t>(j) * columns + i], &b = spots[static_cast<size_t>(j) * columns + i + 1], &c = spots[static_cast<size_t>(j + 1) * columns + i],
             &d = spots[static_cast<size_t>(j + 1) * columns + i + 1];
  const auto mix = [&](float p, float q, float r, float t) { return (p * (1 - fx) + q * fx) * (1 - fz) + (r * (1 - fx) + t * fx) * fz; };
  return {mix(a.away, b.away, c.away, d.away), mix(a.road, b.road, c.road, d.road), (std::min)({a.floor, b.floor, c.floor, d.floor})};
}

float World::landAt(float x, float z) const {
  const Field::Spot spot = field->at(x, z);
  const float bendX = x + 38 * (Land::layered(x / 95, z / 95, 3, 301) - 0.5f), bendZ = z + 38 * (Land::layered(x / 95 + 9, z / 95, 3, 302) - 0.5f);
  float y;
  if (world == 3) { // núi tuyết: chân núi thoải, càng xa đường càng vươn cao và sắc cạnh
    const float rise = smoothStep((spot.away - 20) / 190), peak = Land::ridged(bendX / 260, bendZ / 260, 7, 311);
    y = spot.road - 13 + 7 * Land::layered(x / 40, z / 40, 4, 312) + smoothStep((spot.away - 16) / 40) * 13 * Land::eroded(x / 46, z / 46, 5, 313);
    y += rise * (22 + 250 * std::pow(peak, 1.55f) + 42 * Land::eroded(bendX / 90, bendZ / 90, 6, 314));
  } else { // khe núi: vách dựng từng bậc, trên là cao nguyên, xa xa có những khối đá đứng một mình
    const float edge = spot.away + 13 * (Land::layered(x / 34, z / 34, 3, 321) - 0.5f);
    const float wall = smoothStep((edge - 23) / 17), upper = smoothStep((edge - 62) / 34);
    y = spot.road - 21 + 6 * Land::layered(x / 30, z / 30, 4, 322);
    y += wall * (38 + 26 * Land::layered(bendX / 120, bendZ / 120, 3, 323)) + upper * (18 + 44 * Land::layered(bendX / 170, bendZ / 170, 4, 324));
    uint32_t number;
    const float far = Land::cells(bendX / 210, bendZ / 210, 325, number);
    if (Land::chance(number) < 0.6f)
      y += smoothStep((spot.away - 95) / 40) * smoothStep((0.33f - far) / 0.07f) * (46 + 70 * Land::chance(number + 1));
    const float gully = Land::ridged(x / 25, z / 25, 4, 326); // nước mưa khoét rãnh dọc vách
    y -= (wall * (1 - wall) * 4 + upper * (1 - upper) * 4) * 13 * gully;
    y += (Land::terraced(y, 8.5f, 0.9f) - y) * 0.85f * wall;
  }
  if (spot.floor < 1e8f)
    y = (std::min)(y, spot.floor - 7);
  return y;
}

Color World::paintLand(const LandPoint &p) const {
  const float patch = Land::layered(p.x / 22, p.z / 22, 4, 331), fine = Land::layered(p.x / 2.6f, p.z / 2.6f, 3, 332);
  Color color;
  if (world == 3) {
    const float strata = Land::layered(p.x * 0.05f + p.y * 0.03f, p.y * 0.22f + p.z * 0.04f, 4, 333);
    const Color rock = mixColor({58, 66, 92}, {142, 148, 172}, strata);
    const Color snow = mixColor({214, 228, 250}, {255, 255, 255}, std::clamp(patch * 0.8f + fine * 0.4f, 0.0f, 1.0f));
    const float hold = smoothStep((p.normal.y - 0.60f + 0.26f * (fine - 0.5f) + 0.14f * p.hollow) / 0.16f); // chỗ dốc quá thì tuyết trôi, trơ đá
    color = mixColor(rock, snow, hold);
  } else {
    static const Color LAYERS[] = {{150, 66, 48}, {204, 104, 62}, {232, 150, 94}, {176, 78, 56}, {246, 190, 134}, {196, 94, 64}, {128, 56, 50}, {222, 128, 78}};
    const float level = (p.y + 5 * (Land::layered(p.x / 46, p.z / 46, 3, 334) - 0.5f) + 1.6f * (fine - 0.5f)) / 4.3f;
    const int layer = static_cast<int>(std::floor(level));
    const float t = smoothStep((level - layer - 0.78f) / 0.22f);
    const Color strata = mixColor(LAYERS[((layer % 8) + 8) % 8], LAYERS[(((layer + 1) % 8) + 8) % 8], t);
    const Color dust = mixColor({214, 140, 88}, {246, 196, 140}, std::clamp(patch * 1.2f - 0.1f, 0.0f, 1.0f));
    color = mixColor(strata, dust, smoothStep((p.normal.y - 0.74f + 0.18f * (fine - 0.5f)) / 0.14f));
    uint32_t number;
    if (p.normal.y > 0.8f && Land::cells(p.x / 3.1f, p.z / 3.1f, 335, number) < 0.26f && Land::chance(number) < 0.5f * smoothStep((patch - 0.42f) * 6))
      color = shade({126, 128, 74}, 0.75f + 0.4f * Land::chance(number + 1)); // bụi cỏ sa mạc
  }
  return shade(color, (0.90f + 0.2f * fine) * (1 - 0.5f * (std::max)(0.0f, p.hollow)) * (1 + 0.14f * (std::max)(0.0f, -p.hollow)));
}

void World::buildLand(bool snow) {
  const float margin = 430, block = 176;
  field = std::make_unique<Field>(track, low, high, margin + 20);
  LandSpec land;
  land.height = [this](float x, float z) { return landAt(x, z); };
  land.detail = [snow](float x, float z) { return snow ? 0.8f * Land::layered(x / 7, z / 7, 4, 341) : 1.5f * Land::ridged(x / 6, z / 6, 4, 342); };
  land.paint = [this](const LandPoint &p) { return paintLand(p); };
  land.left = low.x - margin;
  land.near = low.z - margin;
  land.width = high.x - low.x + 2 * margin;
  land.deep = high.z - low.z + 2 * margin;
  land.pixels = 128;
  land.bump = 1.1f;
  land.skirt = 9;
  if (snow) {
    land.cliff = onePicture(paintCliff(61, {{74, 84, 112}, {110, 118, 146}, {62, 72, 100}, {128, 134, 160}, {88, 96, 126}}, {236, 243, 255}, 0.55f));
    land.cliffSlope = 0.48f;
    land.cliffWide = land.cliffTall = 38;
  } else {
    land.cliff = onePicture(paintCliff(62, {{150, 66, 48}, {204, 104, 62}, {232, 150, 94}, {176, 78, 56}, {246, 190, 134}, {196, 94, 64}, {128, 56, 50}, {222, 128, 78}}, {244, 186, 128}, 0.35f));
    land.cliffSlope = 0.72f;
    land.cliffWide = 36;
    land.cliffTall = 34.4f; // tám lớp, mỗi lớp 4,3 mét, khớp với paintLand
  }
  // Quanh đường thì lưới dày, ảnh nét. Xa thì mỗi ô to gấp đôi, lưới thưa.
  const auto isNear = [&](float x, float z) {
    const float cx = land.left + (std::floor((x - land.left) / block) + 0.5f) * block, cz = land.near + (std::floor((z - land.near) / block) + 0.5f) * block;
    return field->at(cx, cz).away < 95 + block * 0.71f;
  };
  const auto lay = [&](bool close) {
    land.chunk = close ? block / 2 : block;
    land.cell = close ? 5.5f : 14.7f;
    if (snow && !close)
      land.cliff = nullptr; // núi xa mà thấy từng lớp đá thì thành kẻ sọc
    land.keep = [&, close](const Vec3 &center, float) { return isNear(center.x, center.z) == close; };
    for (LandChunk &chunk : ::buildLand(land)) {
      Model &one = put(chunk.mesh, Vec3(), {}, snow ? "núi tuyết" : "vách đá");
      one.matter = snow ? Matter::CLOUD : Matter::STONE;
      one.castsShadow = close && field->at(chunk.center.x, chunk.center.z).away < 85;
    }
  };
  lay(true);
  lay(false);
}

void World::buildCanyonDress() {
  Dice dice(88 + twilight);
  const auto gem = makeCrystal(0.5f, 2, 6);
  const Color hues[] = {{190, 110, 255}, {255, 120, 170}, {110, 190, 255}, {255, 190, 90}};
  const float length = track.getLength();
  const Pictures stone = onePicture(paintRock(3));
  // chùm pha lê mọc từ vách và từ đáy khe
  for (float s = 40; s < length; s += 46) {
    const Track::Lane lane = track.at(s);
    if (track.isInLoop(s))
      continue;
    const float side = dice.next() < 0.5f ? -1.0f : 1.0f, out = lane.width / 2 + dice.between(8, 13);
    Vec3 foot = lane.place + Vec3(lane.right.x, 0, lane.right.z).normalize() * (side * out);
    foot.y = landAt(foot.x, foot.z);
    const Color hue = hues[static_cast<int>(dice.between(0, 3.99f))];
    const bool clear = dice.next() < 0.3f;
    for (int k = 0; k < 6; k++) {
      const float size = (k == 0 ? 1.25f : dice.between(0.35f, 0.8f)) * dice.between(8, 13);
      const Quat turn = Quat::around(Vec3(dice.between(-1, 1), 0, dice.between(-1, 1)).normalize(), k == 0 ? 0.15f : dice.between(0.3f, 0.75f));
      Model &one = put(gem, foot + Vec3((k - 2.5f) * 1.5f, size * 0.5f, dice.between(-2.5f, 2.5f)), turn, "pha lê");
      one.scale = Vec3(size * 0.38f, size, size * 0.38f);
      one.color = hue;
      one.castsShadow = false;
      if (clear) {
        one.refraction = 1.5f;
        one.glow = 0.25f;
      } else {
        one.glow = 0.7f;
        one.gloss = 0.5f;
      }
    }
    if (static_cast<int>(s / 46) % 2 == 0)
      lamp(foot + Vec3(0, 14, 0), hue, 32, 1.1f);
  }
  // vòm đá thiên nhiên bắc qua khe
  for (const float at : {0.12f, 0.27f, 0.5f, 0.77f, 0.9f}) {
    const float s = at * length;
    const Track::Lane lane = track.at(s);
    if (track.isInLoop(s))
      continue;
    const Vec3 across = Vec3(lane.right.x, 0, lane.right.z).normalize(), ahead = Vec3(lane.forward.x, 0, lane.forward.z).normalize();
    Mesh arch;
    arch.smooth = true;
    arch.textures = stone;
    std::vector<Vec3> points;
    std::vector<float> radii;
    const float reach = dice.between(27, 33), top = dice.between(21, 27), slant = dice.between(-9, 9);
    for (int k = 0; k <= 14; k++) {
      const float angle = PI * k / 14;
      points.push_back(lane.place + across * (-std::cos(angle) * reach) + Vec3(0, std::sin(angle) * top - 9, 0) + ahead * (slant * std::cos(angle)) +
                       Vec3(dice.between(-1, 1), dice.between(-1, 1), dice.between(-1, 1)));
      radii.push_back((3.4f + 5.5f * std::pow(std::abs(std::cos(angle)), 1.5f)) * dice.between(0.85f, 1.18f));
    }
    addLimb(arch, points, radii, 11, 7, {224, 136, 92});
    put(std::make_shared<Mesh>(std::move(arch)), Vec3(), {}, "vòm đá").matter = Matter::STONE;
  }
  // đá tảng lăn dưới đáy khe và nằm trên các bậc
  std::vector<std::shared_ptr<Mesh>> boulders;
  for (int i = 0; i < 6; i++)
    boulders.push_back(makeBoulder(810 + i, Vec3(1, 0.85f, 0.9f), stone, i % 2 ? Color{216, 126, 84} : Color{186, 98, 72}));
  for (int i = 0; i < 150; i++) {
    const Track::Lane lane = track.at(dice.between(0, length));
    const Vec3 place = lane.place + Vec3(lane.right.x, 0, lane.right.z).normalize() * ((i % 2 ? 1 : -1) * dice.between(14, 75));
    if (field->at(place.x, place.z).away < 15)
      continue;
    const float size = dice.between(1.6f, 6.5f);
    Model &one = put(boulders[i % 6], Vec3(place.x, landAt(place.x, place.z) + size * 0.2f, place.z), Quat::around(Vec3(dice.between(-1, 1), 1, dice.between(-1, 1)).normalize(), dice.between(0, 6)), "đá");
    one.scale = Vec3(size, size, size);
    one.matter = Matter::STONE;
  }
  // thác nước đổ từ vách
  std::vector<Texel> falling;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      // sợi nước kéo dài theo chiều rơi, hai mép tơi ra
      const float thread = 0.6f * Land::noise(x * 0.42f, 3 + std::sin(y * 2 * PI / 64) * 0.4f, 351) + 0.4f * Land::noise(x * 1.0f, 9 + std::sin(y * 4 * PI / 64) * 0.7f, 352);
      const float clump = 0.5f + 0.5f * std::sin(y * 6 * PI / 64 + 5 * Land::noise(x * 0.2f, 1, 353)), edge = smoothStep((std::min)(x, 63 - x) / 15.0f);
      const float body = std::clamp(thread * 1.1f + 0.35f * clump - 0.1f, 0.0f, 1.0f);
      falling.push_back({mixColor({150, 196, 226}, {255, 255, 255}, body), static_cast<uint8_t>(235 * edge * smoothStep((body - 0.12f) / 0.4f))});
    }
  const Pictures curtain = onePicture(Texture(64, std::move(falling)));
  int falls = 0;
  for (float s = 120; s < length && falls < 7; s += 36) {
    const Track::Lane lane = track.at(s);
    const Vec3 across = Vec3(lane.right.x, 0, lane.right.z).normalize() * (falls % 2 ? 1.0f : -1.0f), along = Vec3(0, 1, 0) * across;
    if (track.isInLoop(s) || dice.next() < 0.55f)
      continue;
    // Dò theo vách: ở mỗi độ cao, vách nằm cách đường bao xa. Nước bám theo đó mà rơi.
    std::vector<Vec3> path;
    float out = 14;
    for (float up = -20; up < 60; up += 2) {
      const float y = lane.place.y + up;
      while (out < 64 && landAt(lane.place.x + across.x * out, lane.place.z + across.z * out) < y)
        out += 0.8f;
      if (out >= 64)
        break; // hết vách, đây là mép trên
      path.push_back(Vec3(lane.place.x, y, lane.place.z) + across * (out - 1.4f));
    }
    if (path.size() < 16)
      continue;
    for (int round = 0; round < 2; round++) // nước không gấp khúc theo từng gờ đá
      for (size_t k = 1; k + 1 < path.size(); k++)
        path[k] = path[k] * 0.5f + (path[k - 1] + path[k + 1]) * 0.25f;
    Mesh sheet;
    sheet.textures = curtain;
    const float half = dice.between(2.2f, 4.2f);
    for (size_t k = 0; k + 1 < path.size(); k++) {
      const Vec3 a = path[k] - along * half, b = path[k] + along * half, c = path[k + 1] + along * half, d = path[k + 1] - along * half;
      strip(sheet, a, b, c, d, 0, 1, k * 0.2f, (k + 1) * 0.2f, {255, 255, 255});
      strip(sheet, b, a, d, c, 1, 0, k * 0.2f, (k + 1) * 0.2f, {255, 255, 255});
    }
    const Vec3 lip = path.front();
    const float bottom = lip.y;
    Model &water = put(std::make_shared<Mesh>(std::move(sheet)), Vec3(), {}, "thác nước");
    water.glow = 0.22f;
    water.castsShadow = false;
    water.matter = Matter::WATER;
    cascades.push_back({&water, water.mesh->cornerUVs, path[path.size() / 2]});
    Particles &mistCloud = sprays.emplace_back(Particles::smoke(), static_cast<uint32_t>(falls + 1));
    mistCloud.settings.rate = 16;
    mistCloud.settings.area = 4;
    mistCloud.settings.sizeStart = 1.2f;
    mistCloud.settings.sizeEnd = 4.5f;
    mistCloud.settings.colorStart = mistCloud.settings.colorEnd = {244, 236, 232};
    mistCloud.settings.alphaStart = 0.32f;
    mistCloud.position = Vec3(lip.x, bottom + 5, lip.z) - across * 2;
    scene.addParticles(&mistCloud);
    falls++;
  }
  // trụ đỡ
  Builder piers;
  piers.color = {146, 102, 88};
  for (float s = 0; s < length; s += 52) {
    const Track::Lane lane = track.at(s);
    if (lane.up.y > 0.7f && !track.isInLoop(s))
      piers.tube(lane.place - Vec3(0, 34, 0), 2.4f, 1.6f, 32.8f, 9);
  }
  put(piers.build(), Vec3(), {}, "trụ đỡ").matter = Matter::STONE;
  // đảo đá lơ lửng, trên có cây
  const Pictures bark = barkPicture({150, 110, 90}), leaves = leafPictures();
  TreeStyle style;
  style.height = 7;
  style.leaf = {150, 60, 40};
  style.tip = {255, 170, 80};
  style.spread = 0.5f;
  style.bare = 0.2f;
  style.detail = 1;
  const TreeShape tree = makeTree(9, style, bark, leaves);
  for (int i = 0; i < 18; i++) {
    const Track::Lane lane = track.at(dice.between(0, length));
    const float size = dice.between(6, 13);
    const Vec3 home = lane.place + lane.right * ((i % 2 ? 1 : -1) * dice.between(26, 58)) + Vec3(0, dice.between(26, 54), 0);
    Model &rock = put(boulders[i % 6], home, {}, "đảo lơ lửng");
    rock.scale = Vec3(size, size * 0.8f, size);
    rock.matter = Matter::STONE;
    drifts.push_back({&rock, home, Vec3(0, 1, 0), dice.between(0.02f, 0.06f), 1.6f, dice.between(0, 6)});
    if (i % 2)
      continue;
    for (const auto &mesh : {tree.wood, tree.leaves}) {
      Model &one = put(mesh, Vec3(0, 0.42f, 0), {}, "cây trên đảo");
      one.scale = Vec3(1 / size, 1 / (size * 0.8f), 1 / size) * (size / 8);
      one.translucency = mesh == tree.leaves ? 0.8f : 0.0f;
      one.attachTo(rock);
    }
  }
}

// ---------------------------- Trạm Quỹ Đạo ----------------------------

void World::buildSpace() {
  // hành tinh khổng lồ đứng yên trên trời: đi theo camera nên không bao giờ tới gần
  Texture bands = paintTexture(128, [&](int x, int y) {
    const float turn = y / 128.0f, swirl = 0.03f * std::sin(x * 2 * PI / 64 + turn * 30) + 0.015f * std::sin(x * 2 * PI / 32 - turn * 60);
    const float t = 0.5f + 0.5f * std::sin((turn + swirl) * 44);
    const Color a = twilight ? Color{96, 150, 220} : Color{232, 176, 120}, b = twilight ? Color{34, 70, 150} : Color{168, 92, 74}, c = {250, 232, 206};
    const Color base = mixColor(a, b, t);
    return std::sin((turn + swirl) * 97) > 0.82f ? mixColor(base, c, 0.6f) : base;
  });
  auto globe = std::make_shared<Mesh>(Mesh::createSphere(1, 40));
  globe->textures = onePicture(std::move(bands));
  globe->cornerUVs.clear();
  for (const uint32_t k : globe->indices) {
    const Vec3 n = globe->vertices[k].positon.normalize();
    globe->cornerUVs.emplace_back(std::atan2(n.x, n.z) / (2 * PI) * 2, std::acos(std::clamp(n.y, -1.0f, 1.0f)) / PI);
  }
  for (size_t i = 0; i + 2 < globe->cornerUVs.size(); i += 3) { // mối nối của tấm bản đồ quấn quanh quả cầu
    Vec2 *uv = &globe->cornerUVs[i];
    const float most = (std::max)({uv[0].x, uv[1].x, uv[2].x});
    for (int k = 0; k < 3; k++)
      if (most - uv[k].x > 1)
        uv[k] = Vec2(uv[k].x + 2, uv[k].y);
  }
  const auto follow = [&](Model &one, const Vec3 &offset) {
    followers.push_back(&one);
    followOffsets.push_back(offset);
    one.castsShadow = false;
  };
  const Vec3 where = twilight ? Vec3(-520, 120, -420) : Vec3(420, 60, -640);
  Model &planet = put(globe, Vec3(), Quat::around(Vec3(0.3f, 0, 1).normalize(), 0.4f), "hành tinh");
  planet.scale = Vec3(260, 260, 260);
  planet.glow = 0.12f;
  follow(planet, where);
  drifts.push_back({&planet, Vec3(), Vec3(0.38f, 1, 0).normalize(), 0.01f, -1, 0});
  Mesh rings;
  rings.textures = std::make_shared<std::vector<Texture>>(std::vector<Texture>{Texture(1, {Texel{{255, 255, 255}, 120}}), Texture(1, {Texel{{255, 255, 255}, 60}}), Texture(1, {Texel{{255, 255, 255}, 170}})});
  for (int band = 0; band < 5; band++) {
    const float in = 1.35f + band * 0.15f, out = in + (band == 2 ? 0.05f : 0.13f);
    for (int i = 0; i < 72; i++) {
      const float a = i * 2 * PI / 72, b = (i + 1) * 2 * PI / 72;
      const auto at = [](float r, float t) { return Vec3(std::cos(t) * r, 0, std::sin(t) * r); };
      strip(rings, at(in, a), at(in, b), at(out, b), at(out, a), 0, 1, 0, 1, band % 2 ? Color{220, 196, 170} : Color{190, 170, 200});
      strip(rings, at(out, a), at(out, b), at(in, b), at(in, a), 0, 1, 0, 1, band % 2 ? Color{220, 196, 170} : Color{190, 170, 200});
      rings.triangleTextures.insert(rings.triangleTextures.end(), 4, static_cast<uint16_t>(band % 3));
    }
  }
  Model &ring = put(std::make_shared<Mesh>(std::move(rings)), Vec3(), Quat::around(Vec3(1, 0, 0.4f).normalize(), 0.42f), "vành đai");
  ring.scale = Vec3(260, 260, 260);
  ring.glow = 0.5f;
  follow(ring, where);
  Model &moon = put(std::make_shared<Mesh>(Mesh::createSphere(1, 20)), Vec3(), {}, "mặt trăng");
  moon.scale = Vec3(34, 34, 34);
  moon.color = {190, 188, 196};
  follow(moon, Vec3(where.x * 0.2f, 330, -where.z * 0.8f));

  Dice dice(404 + twilight);
  const float length = track.getLength();
  Texture panel = paintTexture(64, [](int x, int y) {
    const bool line = x % 16 < 1 || y % 16 < 1;
    return line ? Color{170, 180, 200} : shade({40, 76, 170}, 0.8f + 0.2f * (((x / 16) * 3 + y / 16) % 3) / 2.0f);
  });
  const Pictures cells = onePicture(std::move(panel));
  // các khối của trạm: ống, tấm pin, khung
  for (int i = 0; i < 30; i++) {
    const float s = (i + dice.next()) * length / 30;
    const Track::Lane lane = track.at(s);
    const Vec3 home = lane.place + Vec3(lane.right.x, 0, lane.right.z).normalize() * ((i % 2 ? 1 : -1) * dice.between(34, 74)) + Vec3(0, dice.between(-34, 30), 0);
    if (track.distanceTo(home) < 27)
      continue;
    Builder hull, wings, lights;
    hull.color = i % 3 ? Color{206, 212, 224} : Color{226, 196, 150};
    const float size = dice.between(3, 6);
    hull.tube(Vec3(0, -size * 2, 0), size, size, size * 4, 12);
    hull.color = {110, 118, 138};
    hull.tube(Vec3(0, -size * 0.5f, 0), size * 1.12f, size * 1.12f, size, 12);
    hull.tube(Vec3(0, size * 2, 0), size * 0.8f, size * 0.3f, size * 0.8f, 12);
    hull.box(Vec3(0, 0, 0), Vec3(size * 9, 0.5f, 0.5f));
    wings.tile = 4;
    for (const float side : {-1.0f, 1.0f})
      wings.box(Vec3(side * size * 3.1f, 0, 0), Vec3(size * 3, 0.25f, size * 2.6f));
    lights.color = i % 2 ? getWorld(2).accent : getWorld(2).second;
    for (int k = 0; k < 6; k++)
      lights.box(Vec3(std::sin(k * PI / 3) * size * 1.02f, size * (k % 2 ? 1.2f : -1.2f), std::cos(k * PI / 3) * size * 1.02f), Vec3(0.7f, 0.7f, 0.7f));
    const Quat turn = Quat::around(Vec3(dice.between(-1, 1), dice.between(-1, 1), dice.between(-1, 1)).normalize(), dice.between(0, 3));
    Model &a = put(hull.build(), home, turn, "khối trạm");
    a.gloss = 0.4f;
    Model &b = put(wings.build(cells), home, turn, "tấm pin");
    b.gloss = 0.7f;
    Model &c = put(lights.build(), home, turn, "đèn trạm");
    c.glow = 1.6f;
    c.castsShadow = false;
    for (Model *one : {&a, &b, &c})
      drifts.push_back({one, home, Vec3(0, 1, 0), 0, 0, 0});
  }
  // thiên thạch
  for (int i = 0; i < 46; i++) {
    const Track::Lane lane = track.at(dice.between(0, length));
    const float angle = dice.between(0, 2 * PI), away = dice.between(36, 150);
    const Vec3 home = lane.place + lane.right * (std::cos(angle) * away) + lane.up * (std::sin(angle) * away);
    if (track.distanceTo(home) < 26 && std::abs(home.y - lane.place.y) < 24)
      continue;
    Builder rock;
    rock.color = i % 4 ? Color{128, 118, 116} : Color{160, 130, 110};
    const float size = dice.between(3, 15);
    rock.rock(Vec3(), Vec3(size, size * 0.75f, size * 0.9f), 900 + i);
    Model &one = put(rock.build(), home, {}, "thiên thạch");
    one.matter = Matter::STONE;
    one.castsShadow = false;
    drifts.push_back({&one, home, Vec3(dice.between(-1, 1), 1, dice.between(-1, 1)).normalize(), dice.between(0.05f, 0.35f), 1.5f, dice.between(0, 6)});
  }
}

// ---------------------------- Đỉnh Cực Quang ----------------------------

void World::buildSnowDress() {
  Dice dice(31 + twilight);
  const float length = track.getLength();
  // rừng thông phủ tuyết trên sườn núi
  const Pictures bark = barkPicture({128, 104, 96}), needles = needlePicture();
  std::vector<TreeShape> near, far;
  for (int i = 0; i < 6; i++) {
    near.push_back(makePine(60 + i, 11 + i * 1.6f, 0.62f, bark, needles, 2));
    far.push_back(makePine(80 + i, 12 + i * 1.6f, 0.62f, bark, needles, 1));
  }
  for (int i = 0; i < 620; i++) {
    const Track::Lane lane = track.at(dice.between(0, length));
    const Vec3 place = lane.place + Vec3(lane.right.x, 0, lane.right.z).normalize() * ((i % 2 ? 1 : -1) * dice.between(17, 130));
    const float away = field->at(place.x, place.z).away;
    if (away < 17 || Land::layered(place.x / 45, place.z / 45, 3, 361) < 0.44f) // mọc thành từng khoảnh rừng
      continue;
    const float y = landAt(place.x, place.z), e = 3;
    if (std::abs(landAt(place.x + e, place.z) - y) + std::abs(landAt(place.x, place.z + e) - y) > 5)
      continue;
    const TreeShape &shape = (away < 42 ? near : far)[i % 6];
    const float size = dice.between(0.7f, 1.3f);
    const Quat turn = Quat::around(Vec3(0, 1, 0), dice.between(0, 6));
    for (const auto &mesh : {shape.wood, shape.leaves}) {
      Model &one = put(mesh, Vec3(place.x, y - 0.3f, place.z), turn, "thông");
      one.scale = Vec3(size, size, size);
      one.matter = Matter::PLANT;
      one.castsShadow = away < 34;
    }
  }
  // hang băng: vòm kính xanh trùm lên đường
  const auto gem = makeCrystal(0.5f, 2, 6);
  for (const float at : {0.2f, 0.52f, 0.83f}) {
    const float from = at * length;
    if (track.isInLoop(from) || track.isInLoop(from + 150))
      continue;
    Builder shell;
    for (int i = 0; i < 12; i++) {
      const Track::Lane a = track.at(from + i * 12.0f), b = track.at(from + i * 12.0f + 12);
      for (int k = 0; k < 8; k++) {
        const auto point = [&](const Track::Lane &lane, int n) {
          const float angle = PI * n / 8, r = lane.width / 2 + 2.6f;
          return lane.place + lane.right * (-std::cos(angle) * r) + lane.up * (std::sin(angle) * r * 0.85f - 0.8f);
        };
        shell.color = (i + k) % 2 ? Color{150, 214, 255} : Color{186, 236, 255};
        shell.quad(point(a, k), point(a, k + 1), point(b, k + 1), point(b, k));
        shell.quad(point(b, k), point(b, k + 1), point(a, k + 1), point(a, k));
      }
    }
    Model &ice = put(shell.build(onePicture(Texture(1, {Texel{{255, 255, 255}, 70}}))), Vec3(), {}, "vòm băng");
    ice.gloss = 0.5f;
    ice.glow = 0.12f;
    ice.castsShadow = false;
    ice.matter = Matter::GLASS;
    lamp(track.pointAt(from + 40, 0, 6), {110, 220, 255}, 28, 1);
    lamp(track.pointAt(from + 110, 0, 6), {130, 255, 200}, 28, 1);
  }
  // tinh thể băng hai bên
  for (float s = 60; s < length; s += 70) {
    const Track::Lane lane = track.at(s);
    if (track.isInLoop(s))
      continue;
    const float side = dice.next() < 0.5f ? -1.0f : 1.0f;
    const Vec3 foot = lane.place + lane.right * (side * (lane.width / 2 + dice.between(5, 9))) - Vec3(0, 7, 0);
    for (int k = 0; k < 3; k++) {
      const float size = dice.between(4, 8) * (k ? 0.6f : 1);
      Model &one = put(gem, foot + Vec3((k - 1) * 1.8f, size * 0.6f, dice.between(-1, 1)), Quat::around(Vec3(dice.between(-1, 1), 0, 1).normalize(), dice.between(0.1f, 0.5f)), "tinh thể băng");
      one.scale = Vec3(size * 0.4f, size, size * 0.4f);
      one.color = k == 1 ? Color{120, 255, 210} : Color{150, 210, 255};
      one.glow = 0.5f;
      one.gloss = 0.6f;
      one.castsShadow = false;
    }
  }
  // cực quang: mấy tấm màn sáng uốn lượn trên trời, đi theo camera
  auto fade = std::vector<Texel>();
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 32; x++) {
      const float t = 1 - y / 31.0f, streak = 0.6f + 0.4f * std::sin(x * 2 * PI / 32 * 3) * std::sin(x * 2 * PI / 32 * 5 + 1);
      const float body = std::pow(1 - t, 1.4f) * smoothStep(t * 7);
      fade.push_back({mixColor({70, 255, 160}, {190, 100, 255}, t), static_cast<uint8_t>(std::clamp(body * streak * 1.5f, 0.0f, 1.0f) * 215)});
    }
  const Pictures curtain = onePicture(Texture(32, std::move(fade)));
  for (int n = 0; n < 4; n++) {
    Mesh sheet;
    const float radius = 330 + n * 34, start = n * 1.5f + twilight * 0.7f;
    for (int i = 0; i < 26; i++) {
      const auto at = [&](int k, float y) {
        const float t = k / 26.0f, angle = start + t * 1.9f, r = radius + 26 * std::sin(t * 13 + n * 2);
        return Vec3(std::sin(angle) * r, y + 16 * std::sin(t * 9 + n), std::cos(angle) * r);
      };
      const float base = 74 + n * 14, tall = 130;
      strip(sheet, at(i, base), at(i + 1, base), at(i + 1, base + tall), at(i, base + tall), i * 0.25f, (i + 1) * 0.25f, 0, 1, {255, 255, 255});
      strip(sheet, at(i + 1, base), at(i, base), at(i, base + tall), at(i + 1, base + tall), (i + 1) * 0.25f, i * 0.25f, 0, 1, {255, 255, 255});
    }
    sheet.textures = curtain;
    Model &one = put(std::make_shared<Mesh>(std::move(sheet)), Vec3(), {}, "cực quang");
    one.glow = 1.1f;
    one.castsShadow = false;
    one.color = n % 2 ? Color{190, 230, 255} : Color{255, 255, 255};
    followers.push_back(&one);
    followOffsets.push_back(Vec3());
    curtains.push_back(&one);
  }
}

// ---------------------------- trời và ánh sáng ----------------------------

void World::setSky() {
  Render &render = engine.render;
  FragmentShader &shader = render.getShader();
  Sky sky;
  sky.hasSun = true;
  const auto heading = [](float aside, float height) { return Vec3(std::sin(aside) * std::cos(height), std::sin(height), -std::cos(aside) * std::cos(height)); };
  Vec3 light, above, below, toLight;
  float fogStart = 0, fogEnd = 0, mist = 0;
  const bool letters = render.drawsLetters();
  switch (world) {
  case 0:
    sky.horizon = twilight ? Color{196, 86, 130} : Color{58, 34, 104};
    sky.zenith = twilight ? Color{42, 34, 98} : Color{8, 10, 34};
    sky.stars = twilight ? 0.2f : 0.7f;
    toLight = heading(0.7f, 0.7f);
    sky.toSun = twilight ? heading(0.5f, 0.05f) : heading(0.6f, 0.45f) * -1;
    sky.sunColor = {255, 170, 120};
    light = twilight ? Vec3(0.62f, 0.36f, 0.42f) : Vec3(0.24f, 0.28f, 0.46f);
    above = twilight ? Vec3(0.40f, 0.32f, 0.48f) : Vec3(0.24f, 0.25f, 0.42f);
    below = twilight ? Vec3(0.24f, 0.16f, 0.26f) : Vec3(0.14f, 0.12f, 0.24f);
    fogStart = 90, fogEnd = 520, mist = 0.05f;
    break;
  case 1:
    sky.horizon = twilight ? Color{255, 158, 92} : Color{255, 176, 110};
    sky.zenith = twilight ? Color{120, 70, 130} : Color{96, 128, 196};
    toLight = heading(0.8f, twilight ? 0.5f : 0.7f);
    sky.toSun = heading(0.6f, twilight ? 0.16f : 0.34f);
    sky.sunColor = {255, 226, 160};
    light = twilight ? Vec3(1.15f, 0.62f, 0.36f) : Vec3(1.12f, 0.84f, 0.58f);
    above = twilight ? Vec3(0.46f, 0.38f, 0.60f) : Vec3(0.48f, 0.52f, 0.72f);
    below = Vec3(0.32f, 0.21f, 0.18f);
    fogStart = 160, fogEnd = 1000, mist = 0.05f;
    break;
  case 2:
    sky.horizon = twilight ? Color{26, 14, 48} : Color{10, 14, 34};
    sky.zenith = {4, 5, 14};
    sky.stars = 1;
    toLight = heading(-0.9f, 0.8f);
    sky.toSun = heading(-0.7f, 0.4f);
    sky.sunColor = {255, 252, 240};
    light = Vec3(1.15f, 1.08f, 0.98f);
    above = Vec3(0.22f, 0.24f, 0.36f);
    below = twilight ? Vec3(0.16f, 0.22f, 0.38f) : Vec3(0.26f, 0.19f, 0.17f); // ánh hắt từ hành tinh
    fogStart = 260, fogEnd = 900;
    break;
  default:
    sky.horizon = twilight ? Color{60, 74, 140} : Color{34, 62, 96};
    sky.zenith = {8, 14, 44};
    sky.stars = 0.9f;
    toLight = heading(-0.5f, 0.75f);
    sky.toSun = heading(-0.5f, 0.4f) * -1;
    light = Vec3(0.62f, 0.74f, 0.98f);
    above = Vec3(0.28f, 0.40f, 0.54f);
    below = Vec3(0.20f, 0.27f, 0.42f);
    fogStart = 140, fogEnd = 950, mist = 0.02f;
  }
  sky.smooth = true;
  sky.clouds = clouds;
  sky.ridges = ridges;
  switch (world) {
  case 0:
    sky.cloudLit = twilight ? Color{255, 140, 150} : Color{124, 84, 170};
    sky.cloudDark = twilight ? Color{84, 44, 104} : Color{26, 22, 56};
    break;
  case 1:
    sky.cloudLit = twilight ? Color{255, 176, 128} : Color{255, 232, 206};
    sky.cloudDark = twilight ? Color{140, 78, 120} : Color{168, 136, 164};
    sky.ridgeLit = {232, 132, 96};
    sky.ridgeDark = {116, 60, 88};
    break;
  case 2: // tinh vân
    sky.cloudBelow = true;
    sky.cloudSize = 1.7f;
    sky.cloudLit = twilight ? Color{70, 130, 220} : Color{190, 80, 170};
    sky.cloudDark = twilight ? Color{40, 24, 96} : Color{34, 30, 90};
    break;
  default:
    sky.cloudLit = {120, 168, 196};
    sky.cloudDark = {26, 44, 84};
    sky.ridgeLit = {150, 184, 224};
    sky.ridgeDark = {34, 50, 92};
  }
  skyNow = sky;
  render.setSky(sky);
  // sương đọng: trên mặt biển, dưới đáy khe, dưới thung lũng tuyết
  const float densities[] = {0.0022f, 0.0035f, 0, 0.0042f}, thicks[] = {16, 13, 1, 17};
  render.setLowFog(world == 0 ? 2 : low.y - (world == 1 ? 16 : 14), thicks[world], letters ? 0 : densities[world]);
  render.setSunHaze(letters ? 0.1f : world == 1 ? 0.9f : world == 0 && twilight ? 0.6f : 0.15f);
  shader.getDistantLight().setDir(toLight);
  shader.getDistantLight().setColor(light);
  shader.getDistantLight().setIntensity(1);
  shader.setAmbientLight(AmbientLight(above, below));
  render.setFog(fogStart, fogEnd);
  render.setMist(letters ? 0 : mist);
}

void World::update(float seconds, const Vec3 &eye) {
  clock += seconds;
  engine.render.setMist(engine.render.drawsLetters() || world == 2 ? 0.0f : world == 1 ? 0.06f : 0.04f);
  skyNow.cloudX = clock * 0.0024f;
  skyNow.cloudZ = clock * 0.0011f;
  if (world != 2)
    engine.render.setSky(skyNow);
  if (!engine.render.isLive())
    for (Cascade &one : cascades) { // trượt toạ độ ảnh là thấy nước rơi
      const Vec3 d = one.place - eye;
      if (Vec3::multi(d, d) > 240 * 240)
        continue;
      const float slide = std::fmod(clock * 1.9f, 1.0f);
      for (size_t i = 0; i < one.home.size(); i++)
        one.model->mesh->cornerUVs[i].y = one.home[i].y + slide;
    }
  for (Particles &one : sprays) {
    const Vec3 d = one.position - eye;
    one.emitting = Vec3::multi(d, d) < 200 * 200;
    one.update(seconds);
  }
  if (water) {
    water->position.x = std::floor(eye.x / waterCell) * waterCell + std::fmod(clock * 1.2f, waterCell);
    water->position.z = std::floor(eye.z / waterCell) * waterCell;
  }
  for (size_t i = 0; i < followers.size(); i++)
    followers[i]->position = Vec3(eye.x, followOffsets[i].y == 0 ? eye.y * 0.6f : eye.y, eye.z) + followOffsets[i];
  for (size_t i = 0; i < curtains.size(); i++) {
    curtains[i]->orientation = Quat::around(Vec3(0, 1, 0), 0.25f * std::sin(clock * 0.05f + i * 2));
    curtains[i]->glow = 1.9f + 0.7f * std::sin(clock * 0.6f + i * 1.7f);
  }
  for (const Drift &one : drifts) {
    if (one.spin == 0)
      continue;
    if (one.sway < 0) { // hành tinh: chỉ xoay
      one.model->orientation = Quat::around(Vec3(0.3f, 0, 1).normalize(), 0.4f) * Quat::around(Vec3(0, 1, 0), clock * one.spin);
      continue;
    }
    const Vec3 d = one.home - eye;
    if (Vec3::multi(d, d) > 260 * 260)
      continue;
    one.model->orientation = Quat::around(one.axis, clock * one.spin + one.phase);
    one.model->position = one.home + Vec3(0, one.sway * std::sin(clock * 0.4f + one.phase), 0);
  }
  for (Flyer &one : flyers) {
    const float t = std::fmod(one.phase + clock * one.pace, 1.0f);
    one.body.position = blend(one.from, one.to, t);
  }
  for (size_t i = 0; i < shafts.size(); i++)
    shafts[i]->orientation = Quat::around(Vec3(0, 1, 0), clock * 0.3f + i * 1.3f) * Quat::around(Vec3(1, 0, 0), 0.35f + 0.2f * std::sin(clock * 0.5f + i));
  for (Lamp &one : lamps) { // xa thì tắt cho nhẹ
    const Vec3 d = one.light.getPosition() - eye;
    const float away = std::sqrt(Vec3::multi(d, d));
    one.light.setIntensity(one.power * std::clamp((190 - away) / 50, 0.0f, 1.0f));
  }
  for (size_t i = 0; i < chevrons.size(); i++)
    chevrons[i]->glow = std::fmod(clock * 3 - i * 0.34f, 1.0f) < 0.45f ? 1.9f : 0.7f;
  for (size_t i = 0; i < padModels.size(); i++) {
    const Track::Pad &pad = track.pads[i];
    if (pad.kind == Track::PadKind::ITEM) {
      padModels[i]->visible = pad.rest <= 0;
      const Track::Lane lane = track.at(pad.s);
      padModels[i]->orientation = Quat::fromAxes(lane.right, lane.up, lane.forward * -1) * Quat::around(Vec3(0, 1, 0), clock * 2 + i);
    } else {
      padModels[i]->glow = 1.3f + 0.7f * std::sin(clock * 9 + i);
    }
  }
  if (world == 0) { // mưa đêm: vệt mưa rơi quanh camera
    const Vec3 fall(0.8f, -9, 0.4f);
    Mesh &mesh = *rain.mesh;
    mesh.vertices.clear();
    mesh.indices.clear();
    for (uint32_t i = 0; i < 170; i++) {
      const float seedX = Land::chance(i * 7 + 1), seedZ = Land::chance(i * 7 + 2), seedY = Land::chance(i * 7 + 3), box = 34;
      const auto wrapped = [&](float v, float centre) { return centre - box / 2 + (v - std::floor(v / box) * box); };
      const Vec3 top(wrapped(seedX * box - eye.x + clock * 6, 0) + eye.x, wrapped(seedY * box - clock * 62 - eye.y, 0) + eye.y, wrapped(seedZ * box - eye.z, 0) + eye.z);
      const Vec3 toEye = (eye - top).normalize(), side = (fall * toEye).normalize() * 0.022f, tail = top - fall * 0.16f;
      const uint32_t k = static_cast<uint32_t>(mesh.vertices.size());
      for (const Vec3 &p : {top - side, top + side, tail + side, tail - side})
        mesh.vertices.emplace_back(p, toEye);
      for (const uint32_t n : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u})
        mesh.indices.push_back(k + n);
    }
    mesh.cornerUVs.assign(mesh.indices.size(), Vec2(0, 0));
  }
  air.position = eye + Vec3(0, 3, 0);
  air.update(seconds);
}
