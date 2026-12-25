#include "games/mat_troi_vo/Forest.h"
#include "engine/render/DayCycle.h"

// x, z, và nửa bề rộng của lối đi tại đó (nằm ở y)
static const Vec3 PATH[] = {{0, 6, 12},     {0, 5, -10},     {8, 8.5f, -30}, {2, 5, -43},   {-2, 4.5f, -52}, {-5, 5, -60},
                            {-6, 11.5f, -72}, {-6, 4.4f, -86}, {-5, 6, -98},   {4, 4.6f, -111}, {10, 14, -128}, {10, 8, -139}};

const std::vector<Vec3> &Forest::getPath() {
  static const std::vector<Vec3> path = [] {
    std::vector<Vec3> all;
    for (const Vec3 &p : PATH) {
      if (p.z == -52) // lên cầu cho ngay ngắn
        all.emplace_back(-2.0f, 0, -45.6f);
      all.emplace_back(p.x, 0, p.z);
      if (p.z == -52)
        all.emplace_back(-2.0f, 0, -57.8f);
    }
    return all;
  }();
  return path;
}

static float streamAt(float x) { return -52 + 2.4f * std::sin(x * 0.15f + 0.4f); }

static float wave(float x, float z) {
  return 0.5f * std::sin(x * 0.21f + 1.3f) * std::cos(z * 0.17f) + 0.28f * std::sin(x * 0.43f - z * 0.37f) + 0.12f * std::sin(z * 0.9f + x * 0.7f);
}

// cách mép lối đi bao xa, số âm là đang ở trong
float Forest::pathGap(float x, float z) const {
  float best = 1e9f;
  for (size_t i = 0; i + 1 < std::size(PATH); i++) {
    const Vec3 &a = PATH[i], &b = PATH[i + 1];
    const float dx = b.x - a.x, dz = b.z - a.z;
    const float t = std::clamp(((x - a.x) * dx + (z - a.z) * dz) / (dx * dx + dz * dz), 0.0f, 1.0f);
    const float ex = x - a.x - dx * t, ez = z - a.z - dz * t;
    best = (std::min)(best, std::sqrt(ex * ex + ez * ez) - (a.y + (b.y - a.y) * t));
  }
  return best;
}

float Forest::groundAt(float x, float z) const {
  const float gap = pathGap(x, z), out = (std::max)(0.0f, gap);
  const float fromStream = std::abs(z - streamAt(x));
  const float valley = smoothStep((fromStream - 5.2f) / 4); // dọc suối là thung lũng, không có đồi
  float y = wave(x, z) * (0.35f + 0.65f * smoothStep(out / 5));
  y += (9.5f * (1 - std::exp(-out / 4.4f)) + 1.3f * smoothStep(out / 6) * std::sin(x * 0.31f) * std::cos(z * 0.27f)) * valley;
  // sân tàn tích và sân trùm thì bằng phẳng
  const auto level = [&](float cx, float cz, float reach) {
    const float away = std::sqrt((x - cx) * (x - cx) + (z - cz) * (z - cz));
    y *= 1 - smoothStep((reach + 3 - away) / 3) * (gap < 0 ? 1.0f : 0.0f);
  };
  level(-6, -72, 10);
  level(10, -128, 12.5f);
  level(-6, -86, 4);
  y = y * (0.15f + 0.85f * smoothStep((fromStream - 1) / 4)) - 1.15f * smoothStep(1.25f - fromStream / 3.1f);
  return y;
}

Forest::Forest(Realm &realm) : realm(realm) {
  ballMesh = std::make_shared<Mesh>(Mesh::createSphere(1, 20));
  gemMesh = makeCrystal(0.5f, 2);
  arenaCenter = onGround(10, -128);
  shardPlace = onGround(10, -139.5f, 1.9f);
  platePlace = onGround(-6, -76);
  cubeHome = onGround(-0.5f, -69.5f, 0.6f);
  gatePlace = onGround(-6, -86);
  chestPlace = onGround(21, streamAt(21) + 4.1f, 0.05f);
  buildGround();
  buildTrees();
  buildGrass();
  buildStream();
  buildRuins();
  buildPuzzle();
  buildArena();
  addShrine(onGround(-3.2f, -8), 0.6f);
  addShrine(onGround(-8.6f, -97), 0.9f);

  using Who = Spawn::Who;
  spawns = {{Who::MINION, onGround(9.5f, -31), 0.4f, 0},
            {Who::MINION, onGround(-9, -68), 2.6f, 1},
            {Who::ROGUE, onGround(-6, -78), PI, 1},
            {Who::MINION, onGround(-1.5f, -75), -2.4f, 1},
            {Who::MINION, onGround(18, streamAt(18) + 4.2f), 1.2f, 2},
            {Who::ROGUE, onGround(3, -109), PI, 3},
            {Who::WARDEN, onGround(10, -131), PI, 4}};

  leaves.settings.rate = 7;
  leaves.settings.life = {4, 7};
  leaves.settings.speed = {0.2f, 0.7f};
  leaves.settings.spread = 0.8f;
  leaves.settings.area = 11;
  leaves.settings.gravity = Vec3(-0.12f, -0.28f, 0.1f);
  leaves.settings.drag = 0.5f;
  leaves.settings.sizeStart = leaves.settings.sizeEnd = 0.055f;
  leaves.settings.colorStart = {255, 150, 50};
  leaves.settings.colorEnd = {200, 80, 40};
  leaves.settings.fadeIn = 0.1f;
  leaves.direction = Vec3(-0.5f, -1, 0.2f);
  motes.settings.rate = 14; // bụi phấn trong nắng
  motes.settings.life = {2, 5};
  motes.settings.speed = {0.05f, 0.25f};
  motes.settings.spread = 3.15f;
  motes.settings.area = 8;
  motes.settings.sizeStart = motes.settings.sizeEnd = 0.018f;
  motes.settings.colorStart = motes.settings.colorEnd = {255, 214, 140};
  motes.settings.fadeIn = 0.3f;
  motes.settings.glow = 0.7f;
  motes.settings.additive = true;
  mistOverWater.settings.rate = 5;
  mistOverWater.settings.life = {4, 7};
  mistOverWater.settings.speed = {0.05f, 0.25f};
  mistOverWater.settings.spread = 3.15f;
  mistOverWater.settings.area = 8;
  mistOverWater.settings.sizeStart = 0.6f;
  mistOverWater.settings.sizeEnd = 1.5f;
  mistOverWater.settings.colorStart = mistOverWater.settings.colorEnd = {226, 214, 220};
  mistOverWater.settings.alphaStart = 0.1f;
  mistOverWater.settings.fadeIn = 0.4f;
  mistOverWater.position = Vec3(0, -0.2f, streamAt(0));
  for (Particles *cloud : {&leaves, &motes, &mistOverWater})
    realm.scene.addParticles(cloud);

  for (int i = 0; i < 9; i++) {
    static const float SPOTS[][2] = {{4, -22}, {12, -34}, {1, -46}, {-7, -55}, {-13, -70}, {0, -92}, {-9, -101}, {2, -106}, {19, -126}};
    Firefly &one = flies.emplace_back();
    one.center = onGround(SPOTS[i][0], SPOTS[i][1], 1.4f);
    one.phase = i * 2.1f;
    one.body.mesh = ballMesh;
    one.body.scale = Vec3(0.045f, 0.045f, 0.045f);
    one.body.color = {210, 255, 110};
    one.body.glow = 3;
    one.body.castsShadow = false;
    one.body.name = "đom đóm";
    realm.scene.addModel(&one.body);
    realm.scene.addLight(&one.light);
  }
  setLight();
}

Forest::~Forest() = default;

Model &Forest::put(std::shared_ptr<Mesh> mesh, const Vec3 &place, const Quat &turn, const char *name) {
  Model &one = fixed.emplace_back(place, std::move(mesh));
  one.orientation = turn;
  one.name = name;
  realm.scene.addModel(&one);
  return one;
}

void Forest::solid(const Shape &shape, const Vec3 &place, const Quat &turn) {
  BodySettings settings;
  settings.motion = Motion::FIXED;
  settings.friction = 0.7f;
  realm.physics.add(shape, place, turn, settings);
}

Model &Forest::piece(const std::string &name, const Vec3 &place, float yaw, float size, bool blocks) {
  auto &mesh = pieces[name + std::to_string(size)];
  if (!mesh) {
    const auto file = realm.engine.assets.model(name + ".glb");
    mesh = std::make_shared<Mesh>(file->parts.front().mesh);
    for (Vertex &vertex : mesh->vertices)
      vertex.positon = vertex.positon * size;
  }
  const Quat turn = Quat::around(Vec3(0, 1, 0), yaw);
  if (blocks)
    solid(Shape::triangles(*mesh), place, turn);
  Model &one = put(mesh, place, turn, name.c_str());
  one.matter = Matter::STONE;
  return one;
}

void Forest::buildGround() {
  Texture soil = paintTexture(128, [](int x, int y) {
    Dice speck(x * 7919 + y * 104729 + 9);
    speck.next();
    const float turf = 0.5f + 0.25f * std::sin(x * 2 * PI / 32 + 2 * std::sin(y * 2 * PI / 64)) * std::sin(y * 2 * PI / 32) + 0.25f * std::sin((x + y) * 2 * PI / 16);
    return shade({255, 255, 255}, 0.66f + 0.16f * turf + 0.18f * speck.next());
  });
  soil.setReliefFromImage(2.2f);
  const Pictures picture = onePicture(std::move(soil));

  const float cell = 1.5f;
  const int CHUNK = 12;
  const float left = -48, back = 27;
  const int columns = 72, rows = 128; // 108 x 192 mét
  const auto normalAt = [&](float x, float z) {
    const float e = 0.4f;
    return Vec3(groundAt(x - e, z) - groundAt(x + e, z), 2 * e, groundAt(x, z - e) - groundAt(x, z + e)).normalize();
  };
  Dice dice(12);
  for (int cz = 0; cz < rows; cz += CHUNK)
    for (int cx = 0; cx < columns; cx += CHUNK) {
      auto mesh = std::make_shared<Mesh>();
      mesh->smooth = true;
      mesh->textures = picture;
      const int wide = (std::min)(CHUNK, columns - cx), deep = (std::min)(CHUNK, rows - cz);
      for (int j = 0; j <= deep; j++)
        for (int i = 0; i <= wide; i++) {
          const float x = left + (cx + i) * cell, z = back - (cz + j) * cell;
          mesh->vertices.emplace_back(Vec3(x, groundAt(x, z), z), normalAt(x, z));
        }
      const auto at = [&](int i, int j) { return static_cast<uint32_t>(j * (wide + 1) + i); };
      float nearest = 1e9f;
      for (int j = 0; j < deep; j++)
        for (int i = 0; i < wide; i++) {
          const bool flip = (i + j) % 2; // chéo so le nên không thấy kẻ sọc
          const uint32_t a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1);
          const uint32_t two[2][3] = {{a, b, flip ? d : c}, {flip ? b : a, c, d}};
          for (const auto &corner : two) {
            Vec3 middle;
            for (const uint32_t k : corner) {
              const Vec3 &p = mesh->vertices[k].positon;
              mesh->indices.push_back(k);
              mesh->cornerUVs.emplace_back(p.x / 3, -p.z / 3);
              middle = middle + p * (1 / 3.0f);
            }
            const float gap = pathGap(middle.x, middle.z), stream = std::abs(middle.z - streamAt(middle.x));
            nearest = (std::min)(nearest, gap);
            // giữa đường là đất nâu, hai bên cỏ, trên đồi lá rụng, dưới suối là cát sỏi
            const float trodden = smoothStep((-gap - 1.2f) / 2.5f) * 0.8f;
            Color color = mixColor({104, 132, 58}, {150, 108, 52}, smoothStep((gap - 1) / 8));
            color = mixColor(color, {142, 108, 74}, trodden);
            color = mixColor(color, {150, 138, 116}, smoothStep((4.2f - stream) / 1.6f));
            mesh->triangleColors.push_back(shade(color, dice.between(0.88f, 1.08f)));
          }
        }
      const uint32_t base = static_cast<uint32_t>(ground.vertices.size());
      ground.vertices.insert(ground.vertices.end(), mesh->vertices.begin(), mesh->vertices.end());
      for (const uint32_t k : mesh->indices)
        ground.indices.push_back(base + k);
      if (nearest < 24) // xa lối đi quá thì cây che hết, khỏi vẽ
        put(mesh, Vec3(), {}, "đất").matter = Matter::PLANT;
    }
  solid(Shape::triangles(ground), Vec3());
}

void Forest::buildTrees() {
  const Pictures bark = onePicture(paintBark({150, 116, 92})), leafPicture = onePicture(paintLeaves());
  static const Color TONES[] = {{236, 150, 52}, {214, 96, 44}, {196, 178, 62}, {128, 160, 62}, {240, 184, 70}, {182, 66, 48}};
  std::vector<TreeShape> shapes;
  for (int i = 0; i < 6; i++)
    shapes.push_back(makeTree(40 + i * 7, 9.5f + i % 3 * 1.6f, TONES[i], bark, leafPicture));

  Dice dice(2026);
  std::vector<Vec3> taken;
  int planted = 0;
  for (int tries = 0; tries < 6000 && planted < 150; tries++) {
    const float x = dice.between(-42, 52), z = dice.between(-158, 20);
    const float gap = pathGap(x, z), stream = std::abs(z - streamAt(x));
    // một ít mọc sát lối đi cho nắng xiên qua, còn lại phủ sườn đồi
    if (gap < 0.9f || gap > 17 || stream < 5.5f)
      continue;
    const float room = gap < 5 ? 4.6f : 5.6f;
    if (std::any_of(taken.begin(), taken.end(), [&](const Vec3 &p) { return (p.x - x) * (p.x - x) + (p.z - z) * (p.z - z) < room * room; }))
      continue;
    taken.emplace_back(x, 0, z);
    planted++;
    const size_t which = static_cast<size_t>(dice.between(0, 5.99f));
    const float size = dice.between(0.8f, 1.25f);
    const Vec3 foot = onGround(x, z);
    const Quat turn = Quat::around(Vec3(0, 1, 0), dice.between(0, 2 * PI));
    for (const auto &mesh : {shapes[which].wood, shapes[which].leaves}) {
      Model &one = put(mesh, foot, turn, "cây");
      one.scale = Vec3(size, size, size);
      one.matter = mesh == shapes[which].wood ? Matter::WOOD : Matter::PLANT;
    }
    if (gap < 9)
      solid(Shape::cylinder(shapes[which].thick * 1.15f * size, 6), foot + Vec3(0, 2.6f, 0));
  }

  // đá tảng rải rác
  Texture rough = paintGround({190, 186, 184}, 8);
  rough.setReliefFromImage(4);
  for (int i = 0; i < 26; i++) {
    const float x = dice.between(-22, 28), z = dice.between(-145, 10), gap = pathGap(x, z);
    if (gap < -0.6f || gap > 5)
      continue;
    Builder rock;
    rock.color = {150, 144, 140};
    const float size = dice.between(0.8f, 2.2f);
    rock.rock(Vec3(), Vec3(size, size * 0.8f, size * 0.9f), 300 + i);
    const auto mesh = rock.build();
    const Vec3 place = onGround(x, z, size * 0.18f);
    put(mesh, place, {}, "đá").matter = Matter::STONE;
    solid(Shape::hull(*mesh), place);
  }
}

void Forest::buildGrass() {
  const Pictures picture = onePicture(paintGrass());
  Dice dice(77);
  const float side = 12;
  for (float z = 14; z > -150; z -= side)
    for (float x = -30; x < 36; x += side) {
      auto mesh = std::make_shared<Mesh>();
      mesh->smooth = true;
      mesh->textures = picture;
      Builder flowers;
      for (int i = 0; i < 46; i++) {
        const float px = x + dice.between(0, side), pz = z - dice.between(0, side), gap = pathGap(px, pz);
        const float stream = std::abs(pz - streamAt(px));
        const float chance = gap < -3.4f ? 0.12f : gap < 0 ? 0.65f : gap < 6 ? 0.9f : 0.25f;
        if (dice.next() > chance || stream < 3.4f || gap > 9)
          continue;
        const Vec3 foot = onGround(px, pz, -0.05f);
        const Color tone = mixColor({122, 156, 62}, {206, 160, 74}, dice.next() * 0.8f);
        addTuft(*mesh, foot, dice.between(0.6f, 1.0f), dice.between(0.35f, 0.72f), dice.between(0, PI), tone);
        if (dice.next() < 0.14f) { // hoa dại
          static const Color PETALS[] = {{255, 236, 170}, {214, 150, 255}, {255, 150, 150}};
          flowers.color = PETALS[static_cast<int>(dice.between(0, 2.99f))];
          flowers.tube(foot + Vec3(0.2f, dice.between(0.35f, 0.55f), 0.1f), 0.02f, 0.08f, 0.05f, 5);
        }
      }
      if (mesh->indices.empty())
        continue;
      Model &one = put(mesh, Vec3(), {}, "cỏ");
      one.castsShadow = false;
      one.matter = Matter::PLANT;
      patches.push_back({&one, Vec3(x + side / 2, 0, z - side / 2), 46});
      Model &bloom = put(flowers.build(), Vec3(), {}, "hoa");
      bloom.castsShadow = false;
      patches.push_back({&bloom, Vec3(x + side / 2, 0, z - side / 2), 30});
    }
}

void Forest::buildStream() {
  const auto sheet = makeWater(12, 22, 4, 0.05f);
  for (int i = -3; i <= 3; i++) {
    Model &water = put(sheet, Vec3(i * 12.0f, -0.52f, streamAt(i * 12.0f)), {}, "suối");
    water.position.z = -52;
    water.refraction = 1.33f;
    water.color = {120, 176, 168};
    water.gloss = 0.9f;
    water.matter = Matter::WATER;
    water.castsShadow = false;
    waters.emplace_back(&water, water.position.x);
  }
  // hai đầu suối bị đá chặn
  for (const float x : {-27.0f, 29.0f}) {
    Builder pile;
    Dice dice(static_cast<uint32_t>(x + 60));
    pile.color = {132, 126, 124};
    for (int i = 0; i < 7; i++)
      pile.rock(onGround(x + dice.between(-1.5f, 1.5f), streamAt(x) - 7 + i * 2.3f, 0.8f), Vec3(3.6f, dice.between(2.8f, 4.6f), 3.2f), 900 + i);
    put(pile.build(), Vec3(), {}, "đá chặn suối").matter = Matter::STONE;
    solid(Shape::box(Vec3(2.4f, 9, 24)), Vec3(x, 2, streamAt(x)));
  }
  // cầu ván
  Texture boards = paintPlanks({186, 134, 86}, 4);
  boards.setReliefFromImage(4);
  Builder bridge;
  bridge.tile = 1.6f;
  const float mid = streamAt(-2);
  for (int i = 0; i < 11; i++) {
    const float t = (i + 0.5f) / 11 * 2 - 1;
    bridge.box(Vec3(-2 + 0.05f * std::sin(i * 2.3f), 0.34f - 0.3f * t * t, mid + t * 4.7f), Vec3(2.9f, 0.13f, 0.76f), Quat::around(Vec3(1, 0, 0), t * 0.1f));
  }
  for (const float side : {-1.0f, 1.0f})
    for (const float t : {-0.85f, -0.28f, 0.28f, 0.85f}) {
      bridge.box(Vec3(-2 + side * 1.5f, 0.45f - 0.3f * t * t, mid + t * 4.7f), Vec3(0.16f, 1.5f, 0.16f));
      if (t < 0.8f)
        bridge.box(Vec3(-2 + side * 1.5f, 1.08f - 0.3f * (t + 0.28f) * (t + 0.28f), mid + (t + 0.283f) * 4.7f), Vec3(0.1f, 0.1f, 2.7f));
    }
  const auto mesh = bridge.build(onePicture(std::move(boards)));
  put(mesh, Vec3(), {}, "cầu").matter = Matter::WOOD;
  solid(Shape::triangles(*mesh), Vec3());

  // rương ở khúc suối vắng
  const Quat turn = Quat::around(Vec3(0, 1, 0), 0.5f);
  const auto file = realm.engine.assets.model("chest_gold.glb");
  for (const ModelFile::Part &part : file->parts) {
    const Pose &rest = file->bones[part.bone].rest;
    auto shape = std::make_shared<Mesh>(part.mesh);
    if (part.name.find("lid") != std::string::npos) {
      lid.mesh = shape;
      lid.position = chestPlace + turn.rotate(rest.move);
      lid.orientation = turn;
      lid.name = "nắp rương";
      lid.gloss = 0.4f;
      realm.scene.addModel(&lid);
    } else {
      put(shape, chestPlace, turn, "rương").gloss = 0.4f;
    }
  }
  solid(Shape::box(Vec3(1.7f, 1.2f, 1.2f)), chestPlace + Vec3(0, 0.5f, 0), turn);
  addTorch(onGround(23.2f, chestPlace.z - 0.2f), 0.8f);
}

void Forest::addTorch(const Vec3 &place, float strength) {
  Builder stand;
  stand.color = {96, 72, 56};
  stand.tube(Vec3(), 0.09f, 0.07f, 1.5f, 6);
  stand.color = {70, 66, 70};
  stand.tube(Vec3(0, 1.45f, 0), 0.1f, 0.2f, 0.2f, 8);
  put(stand.build(), place, {}, "đuốc").matter = Matter::WOOD;
  solid(Shape::cylinder(0.12f, 1.6f), place + Vec3(0, 0.8f, 0));
  torches.emplace_back(Particles::fire(), static_cast<uint32_t>(torches.size() + 1));
  torches.back().settings.rate = 36;
  torches.back().position = place + Vec3(0, 1.72f, 0);
  realm.scene.addParticles(&torches.back());
  lamps.emplace_back(place + Vec3(0, 2.0f, 0), 8.5f, Vec3(1, 0.58f, 0.24f), strength);
  lamps.back().name = "đuốc";
  realm.scene.addLight(&lamps.back());
}

void Forest::addShrine(const Vec3 &place, float yaw) {
  Shrine &one = shrines.emplace_back();
  one.place = place;
  one.yaw = yaw;
  Texture stone = paintBricks({196, 188, 178}, 5);
  stone.setReliefFromImage(4);
  Builder base;
  base.tile = 1.2f;
  base.tube(Vec3(0, -0.2f, 0), 1.05f, 0.95f, 0.4f, 8);
  base.tube(Vec3(0, 0.2f, 0), 0.5f, 0.4f, 0.55f, 8);
  base.tube(Vec3(0, 0.75f, 0), 0.4f, 0.62f, 0.2f, 8);
  const auto mesh = base.build(onePicture(std::move(stone)));
  put(mesh, place, {}, "bệ đá").matter = Matter::STONE;
  solid(Shape::cylinder(0.6f, 1.4f), place + Vec3(0, 0.5f, 0));
  one.flame.mesh = gemMesh;
  one.flame.position = place + Vec3(0, 1.75f, 0);
  one.flame.scale = Vec3(0.42f, 0.42f, 0.42f);
  one.flame.color = {150, 140, 130};
  one.flame.castsShadow = false;
  one.flame.name = "lửa bệ đá";
  one.fire.settings.rate = 22;
  one.fire.settings.area = 0.3f;
  one.fire.position = place + Vec3(0, 1.0f, 0);
  one.fire.emitting = false;
  one.light.setPosition(place + Vec3(0, 1.9f, 0));
  realm.scene.addModel(&one.flame);
  realm.scene.addLight(&one.light);
  realm.scene.addParticles(&one.fire);
}

void Forest::buildRuins() {
  // cửa vào rừng
  piece("pillar", onGround(-4.4f, -17.5f, -0.3f), 0.2f, 0.85f);
  piece("pillar", onGround(5.4f, -18.0f, -0.9f), -0.3f, 0.85f);
  piece("rubble_half", onGround(4.4f, -20, -0.3f), 0.4f, 0.55f, false);

  // Sân tàn tích: nền đá, tường đổ vòng quanh, hai bên cổng
  Texture slabs = paintSlabs({204, 194, 178}, {180, 170, 158}, 6);
  slabs.setReliefFromImage(5);
  const Pictures floor = onePicture(std::move(slabs));
  Builder paving;
  paving.tile = 4;
  Dice dice(31);
  for (int i = -5; i <= 5; i++)
    for (int k = -6; k <= 6; k++) {
      const float x = -6 + i * 2.0f, z = -72 + k * 2.0f;
      const float away = std::sqrt((x + 6) * (x + 6) + (z + 72) * (z + 72));
      if (away > 10.4f || dice.next() < (away - 5) * 0.12f)
        continue; // càng ra ngoài càng mất nhiều phiến
      paving.color = shade({255, 255, 255}, dice.between(0.8f, 0.96f));
      paving.box(onGround(x, z, -0.07f + dice.between(0, 0.035f)), Vec3(1.95f, 0.2f, 1.95f), Quat::around(Vec3(dice.between(-1, 1), 0, dice.between(-1, 1)), 0.012f));
    }
  const auto mesh = paving.build(floor);
  put(mesh, Vec3(), {}, "sân đá").matter = Matter::STONE;
  solid(Shape::triangles(*mesh), Vec3());

  struct Wall {
    const char *name;
    float x, z, yaw;
  };
  static const Wall WALLS[] = {{"wall_broken", -16.4f, -70, PI / 2},        {"wall_archedwindow_open", -16.6f, -74, PI / 2}, {"wall_half_endcap_sloped", -15.6f, -78, 2.0f},
                               {"wall_window_open", 4.6f, -74, -PI / 2},    {"wall_half_endcap_sloped", 4.4f, -70, -PI / 2},  {"wall_pillar", -10.4f, -86, 0},
                               {"wall_pillar", -1.6f, -86, 0},              {"wall_broken", -14.4f, -86.2f, 0.05f},          {"wall_broken", 2.4f, -86.2f, PI}};
  for (const Wall &wall : WALLS)
    piece(wall.name, onGround(wall.x, wall.z, 0) * 1 + Vec3(0, wall.z < -85 ? -groundAt(wall.x, wall.z) - 0.1f : -0.3f, 0), wall.yaw);
  piece("pillar", onGround(-13, -65.6f, -0.2f), 0.3f, 0.9f);
  piece("pillar", onGround(1.4f, -65.8f, -1.4f), 0.1f, 0.9f);
  piece("rubble_large", onGround(-14.6f, -81.5f, -0.4f), 0.9f, 0.6f);
  piece("rubble_half", onGround(1.6f, -80.5f, -0.3f), -0.5f, 0.6f);
  piece("barrel_large", onGround(3.0f, -76.8f), 0.4f, 0.75f);
  piece("crates_stacked", onGround(-14.4f, -66.8f), 0.7f, 0.75f);
  addTorch(onGround(-9.0f, -83.6f));
  addTorch(onGround(-3.0f, -83.6f));
  addTorch(onGround(-14.6f, -72.2f), 0.9f);

  // sau cổng
  piece("pillar", onGround(0.4f, -103, -0.6f), 0.4f, 0.8f);
  piece("wall_half_endcap_sloped", onGround(-11.6f, -101, -0.4f), 1.2f, 0.9f);
}

void Forest::buildPuzzle() {
  // khối hổ phách, đẩy được
  cube.mesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1.15f, 1.15f, 1.15f)));
  cube.color = {255, 214, 140};
  cube.refraction = 1.5f;
  cube.name = "khối hổ phách";
  realm.scene.addModel(&cube);
  core.mesh = gemMesh; // lõi sáng nhìn thấy qua lớp hổ phách
  core.scale = Vec3(0.5f, 0.42f, 0.5f);
  core.color = {255, 150, 50};
  core.castsShadow = false;
  core.name = "lõi hổ phách";
  core.attachTo(cube);
  realm.scene.addModel(&core);
  BodySettings settings;
  settings.mass = 55;
  settings.friction = 0.35f;
  cubeBody = realm.physics.add(Shape::box(Vec3(1.15f, 1.15f, 1.15f)), cubeHome, {}, settings);
  realm.physics.attach(cubeBody, cube);

  Builder disc;
  disc.color = {214, 176, 92};
  disc.tube(Vec3(), 1.0f, 0.95f, 0.05f, 24);
  disc.color = {120, 92, 60};
  disc.tube(Vec3(0, 0.05f, 0), 0.72f, 0.7f, 0.015f, 24);
  plate.mesh = disc.build();
  plate.position = platePlace + Vec3(0, 0.12f, 0);
  plate.gloss = 0.7f;
  plate.name = "đĩa nắng";
  realm.scene.addModel(&plate);

  // vệt nắng rọi xiên qua tán cây, đúng hướng mặt trời
  const Vec3 fromSun = Vec3(0.32f, 0.86f, -0.4f).normalize();
  sunbeam.setPosition(platePlace + fromSun * 15);
  sunbeam.setAim(fromSun * -1);
  sunbeam.name = "vệt nắng";
  realm.scene.addLight(&sunbeam);
  realm.scene.addLight(&cubeLight);
  realm.scene.addLight(&gemLight);

  // cổng: tấm đá có viên pha lê
  gateHome = Vec3(gatePlace.x, 0, gatePlace.z);
  Texture bricks = paintBricks({188, 176, 164}, 11);
  bricks.setReliefFromImage(5);
  const Pictures stone = onePicture(std::move(bricks));
  Builder door;
  door.tile = 1.6f;
  door.box(Vec3(0, 2, 0), Vec3(4.9f, 4.2f, 0.5f));
  gate.mesh = door.build(stone);
  gate.position = gateHome;
  gate.name = "cổng";
  gate.matter = Matter::STONE;
  realm.scene.addModel(&gate);
  BodySettings guided;
  guided.motion = Motion::GUIDED;
  gateBody = realm.physics.add(Shape::compound({{Shape::box(Vec3(4.9f, 4.2f, 0.5f)), Vec3(0, 2, 0), {}}}), gateHome, {}, guided);
  realm.physics.attach(gateBody, gate);
  Builder lintel;
  lintel.tile = 1.6f;
  lintel.box(Vec3(0, 4.55f, 0), Vec3(9.2f, 0.9f, 1.3f));
  lintel.box(Vec3(0, 5.15f, 0), Vec3(6.0f, 0.4f, 1.0f));
  const auto top = lintel.build(stone);
  put(top, gateHome, {}, "xà cổng").matter = Matter::STONE;
  solid(Shape::triangles(*top), gateHome);
  eyeGem.mesh = gemMesh;
  eyeGem.position = gateHome + Vec3(0, 4.55f, 0.8f);
  eyeGem.scale = Vec3(0.75f, 0.45f, 0.4f);
  eyeGem.color = {150, 120, 90};
  eyeGem.castsShadow = false;
  eyeGem.name = "pha lê cổng";
  realm.scene.addModel(&eyeGem);
  gemLight.setPosition(gateHome + Vec3(0, 4.4f, 1.8f));

  Builder ray; // tia sáng từ khối hổ phách tới pha lê
  ray.tube(Vec3(), 0.07f, 0.07f, 1, 8);
  beam.mesh = ray.build();
  beam.color = {255, 190, 96};
  beam.glow = 2.2f;
  beam.castsShadow = false;
  beam.visible = false;
  beam.name = "tia hổ phách";
  realm.scene.addModel(&beam);
}

void Forest::resetCube() {
  if (gateOpen)
    return;
  realm.physics.setPosition(cubeBody, cubeHome, {});
  realm.physics.setVelocity(cubeBody, Vec3());
}

void Forest::skipPuzzle() {
  gateOpen = true;
  charged = opened = 1;
  gate.position = gateHome - Vec3(0, 4.15f, 0);
  realm.physics.setPosition(cubeBody, platePlace + Vec3(0, 0.8f, 0), {});
}

void Forest::buildArena() {
  Dice dice(9);
  // vòng đá dựng
  for (int i = 0; i < 9; i++) {
    const float angle = 0.75f + i * (2 * PI - 1.5f) / 8; // chừa lối vào phía +z
    const Vec3 place = onGround(arenaCenter.x + std::sin(angle) * 12.6f, arenaCenter.z + std::cos(angle) * 12.6f, -0.3f);
    if (i == 4)
      continue; // chỗ này là lối lên bàn thờ
    Builder stone;
    stone.color = {150, 146, 150};
    stone.rock(Vec3(0, 1.7f, 0), Vec3(1.7f, dice.between(4.4f, 5.8f), 1.2f), 500 + i, 8);
    const auto mesh = stone.build();
    const Quat turn = Quat::around(Vec3(0, 1, 0), angle) * Quat::around(Vec3(1, 0, 0), dice.between(-0.1f, 0.1f));
    put(mesh, place, turn, "đá dựng").matter = Matter::STONE;
    solid(Shape::hull(*mesh), place, turn);
    if (i % 2 == 0)
      addTorch(onGround(arenaCenter.x + std::sin(angle + 0.2f) * 11.4f, arenaCenter.z + std::cos(angle + 0.2f) * 11.4f), 1.1f);
  }
  // Tinh thể mọc từ đất, tự sáng
  static const Color HUES[] = {{255, 170, 80}, {255, 120, 90}, {120, 200, 255}};
  for (int i = 0; i < 6; i++) {
    const float angle = 1.1f + i * 0.82f;
    const Vec3 foot = onGround(arenaCenter.x + std::sin(angle) * 13.6f, arenaCenter.z + std::cos(angle) * 13.6f);
    for (int k = 0; k < 3; k++) {
      Model &gem = put(gemMesh, foot + Vec3((k - 1) * 0.5f, 0.35f + 0.25f * (k == 1), 0.15f * k), Quat::around(Vec3(k - 1.0f, 0, 0.5f), 0.35f), "tinh thể");
      const float size = k == 1 ? 1.0f : 0.6f;
      gem.scale = Vec3(size * 0.7f, size, size * 0.7f);
      gem.color = HUES[i % 3];
      gem.glow = 0.75f;
      gem.castsShadow = false;
    }
    lamps.emplace_back(foot + Vec3(0, 1.6f, 0), 6.5f, lightOf(HUES[i % 3]), 0.8f);
    realm.scene.addLight(&lamps.back());
  }
  // bàn thờ
  Texture stone = paintBricks({206, 196, 182}, 21);
  stone.setReliefFromImage(4);
  Builder altar;
  altar.tile = 1.4f;
  const Vec3 foot = onGround(shardPlace.x, shardPlace.z);
  altar.tube(foot - Vec3(0, 0.6f, 0), 2.6f, 2.5f, 0.85f, 14);
  altar.tube(foot + Vec3(0, 0.25f, 0), 1.7f, 1.6f, 0.25f, 14);
  altar.tube(foot + Vec3(0, 0.5f, 0), 0.5f, 0.36f, 0.6f, 8);
  altar.tube(foot + Vec3(0, 1.1f, 0), 0.36f, 0.6f, 0.15f, 8);
  const auto mesh = altar.build(onePicture(std::move(stone)));
  put(mesh, Vec3(), {}, "bàn thờ").matter = Matter::STONE;
  solid(Shape::triangles(*mesh), Vec3());
  piece("wall_archedwindow_open", onGround(shardPlace.x, shardPlace.z - 3.6f, -0.4f), 0, 1.15f);

  shard.mesh = gemMesh;
  shard.scale = Vec3(0.62f, 0.55f, 0.62f);
  shard.color = {255, 186, 80};
  shard.refraction = 1.6f;
  shard.name = "mảnh mặt trời";
  realm.scene.addModel(&shard);
  for (int i = 0; i < 2; i++) {
    halo[i].mesh = makeRing(0.85f + i * 0.22f, 0.02f, 40, 5);
    halo[i].color = {255, 200, 110};
    halo[i].glow = 1.8f;
    halo[i].castsShadow = false;
    halo[i].name = "vòng quanh mảnh";
    realm.scene.addModel(&halo[i]);
  }
  realm.scene.addLight(&shardLight);
}

void Forest::light(size_t number, bool quiet) {
  Shrine &one = shrines[number];
  if (one.lit)
    return;
  one.lit = true;
  if (!quiet) {
    realm.sound(realm.shrine, one.place, 0.9f);
    realm.burst(realm.glitter, one.flame.position, 40);
  }
}

void Forest::openChest() {
  chestOpen = true;
  realm.sound(realm.chime, chestPlace, 0.9f);
  realm.burst(realm.glitter, chestPlace + Vec3(0, 1, 0), 40);
}

void Forest::updatePuzzle(float seconds) {
  const Vec3 d = flat(cube.position - platePlace);
  if (!gateOpen) {
    if (cube.position.y < -2 || flatLength(flat(cube.position) - Vec3(-6, 0, -72)) > 13.5f) {
      resetCube();
      realm.burst(realm.glitter, cubeHome, 30);
    }
    const bool placed = flatLength(d) < 0.85f;
    const float before = charged;
    charged = std::clamp(charged + seconds * (placed ? 0.7f : -1.5f), 0.0f, 1.0f);
    if (placed && before == 0)
      realm.sound(realm.chime, cube.position, 0.9f);
    if (charged >= 1) {
      gateOpen = true;
      realm.sound(realm.shatter, eyeGem.position, 1.0f, 0.7f);
      realm.sound(realm.gate, gateHome, 1.0f);
      realm.rig.shake(0.4f);
    }
  } else if (opened < 1) {
    opened = (std::min)(1.0f, opened + seconds / 2.4f);
    gate.position = gateHome - Vec3(0, 4.15f * smoothStep(opened), 0);
    if (std::fmod(opened * 24, 1.0f) < seconds * 10)
      realm.burst(realm.dust, gateHome + Vec3(std::sin(opened * 90) * 2.3f, 0.2f, 0.4f), 6);
    realm.rig.shake(seconds * 0.7f);
  }
  fired = opened >= 1 ? (std::max)(0.0f, fired - seconds * 0.8f) : 1.0f; // cổng mở hẳn rồi thì tia tắt dần
  const float bright = smoothStep(charged) * (0.25f + 0.75f * fired);
  cube.glow = 0.03f + 0.25f * bright;
  core.glow = 0.7f + 1.6f * bright;
  cubeLight.setPosition(cube.position + Vec3(0, 0.9f, 0));
  cubeLight.setIntensity(0.25f + 1.3f * bright);
  eyeGem.glow = 0.1f + 2.2f * bright;
  eyeGem.color = mixColor({150, 120, 90}, {255, 180, 80}, bright);
  gemLight.setIntensity(1.6f * bright);
  plate.glow = 0.12f + 0.5f * bright;
  sunbeam.setIntensity(gateOpen && opened >= 1 ? 1.6f : 2.6f);
  beam.visible = bright * fired > 0.02f;
  if (beam.visible) {
    const Vec3 way = eyeGem.position - cube.position;
    const float whole = lengthOf(way);
    const Vec3 up = way * (1 / whole), side = (up * Vec3(0, 0, 1)).normalize();
    beam.position = cube.position;
    beam.orientation = Quat::fromAxes(side, up, side * up);
    const float thick = 0.6f + 0.4f * std::sin(realm.clock * 21) * 0.3f + 0.4f * bright;
    beam.scale = Vec3(thick * fired, whole * (std::min)(1.0f, smoothStep(charged) * 1.6f), thick * fired);
  }
}

void Forest::update(float seconds, const Hero &hero) {
  const Vec3 eye = realm.camera.pos;
  for (const Patch &patch : patches)
    patch.model->visible = flatLength(patch.center - eye) < patch.reach + 9;
  for (size_t i = 0; i < waters.size(); i++) // lưới sóng lặp sau mỗi 4 mét
    waters[i].first->position.x = waters[i].second + std::fmod(realm.clock * 0.5f, 4.0f);

  for (size_t i = 0; i < torches.size(); i++) {
    const bool near = flatLength(torches[i].position - eye) < 45;
    torches[i].emitting = near;
    if (near)
      torches[i].update(seconds);
  }
  for (size_t i = 0; i < lamps.size(); i++) {
    if (lamps[i].name != "đuốc")
      continue;
    lamps[i].setIntensity(1.0f + 0.12f * std::sin(realm.clock * 17 + i * 2) + 0.08f * std::sin(realm.clock * 31 + i));
  }
  for (Shrine &one : shrines) {
    one.shown = std::clamp(one.shown + seconds * (one.lit ? 1.0f : -1.0f), 0.0f, 1.0f);
    one.flame.orientation = Quat::around(Vec3(0, 1, 0), realm.clock * 0.8f);
    one.flame.position = one.place + Vec3(0, 1.75f + 0.07f * std::sin(realm.clock * 1.6f), 0);
    one.flame.color = mixColor({150, 140, 130}, {255, 178, 84}, one.shown);
    one.flame.glow = 0.05f + 1.3f * one.shown;
    one.light.setIntensity(one.shown * (1.1f + 0.1f * std::sin(realm.clock * 13)));
    one.fire.emitting = one.lit;
    one.fire.update(seconds);
  }
  for (Firefly &one : flies) {
    const float t = realm.clock * 0.6f + one.phase;
    one.body.position = one.center + Vec3(2.4f * std::sin(t) + std::sin(t * 2.3f), 0.5f * std::sin(t * 1.7f), 2.0f * std::cos(t * 0.8f));
    const float blink = smoothStep(0.55f + 0.6f * std::sin(realm.clock * 1.9f + one.phase * 3));
    one.body.glow = 0.4f + 3.2f * blink;
    one.body.visible = lengthOf(one.body.position - eye) > 2.2f; // sát ống kính thì to đùng
    one.light.setPosition(one.body.position);
    one.light.setIntensity(flatLength(one.center - eye) < 40 ? 0.75f * blink : 0);
  }
  leaves.position = hero.getPosition() + Vec3(0, 5, 0) + forwardOf(realm.rig.yaw) * 12;
  motes.position = hero.getPosition() + Vec3(0, 1.8f, 0) + forwardOf(realm.rig.yaw) * 3;
  leaves.update(seconds);
  motes.update(seconds);
  mistOverWater.position.x = std::clamp(hero.getPosition().x, -18.0f, 20.0f);
  if (std::abs(eye.z + 52) < 40)
    mistOverWater.update(seconds);

  updatePuzzle(seconds);

  lidTurn = std::clamp(lidTurn + (chestOpen ? seconds * 2.2f : 0), 0.0f, 1.0f);
  lid.orientation = Quat::around(Vec3(0, 1, 0), 0.5f) * Quat::around(Vec3(1, 0, 0), -1.9f * smoothStep(lidTurn));

  shardShown = shardShown && !shardTaken;
  const float pulse = 0.9f + 0.1f * std::sin(realm.clock * 3);
  shard.visible = halo[0].visible = halo[1].visible = !shardTaken;
  shard.position = shardPlace + Vec3(0, 0.12f * std::sin(realm.clock * 1.3f), 0);
  shard.orientation = Quat::around(Vec3(0, 1, 0), realm.clock * 0.9f);
  shard.glow = 0.5f * pulse;
  for (int i = 0; i < 2; i++) {
    halo[i].position = shard.position;
    halo[i].orientation = Quat::around(Vec3(i == 0, 1, i), realm.clock * (0.9f + i * 0.5f));
  }
  shardLight.setPosition(shardPlace + Vec3(0, 0.6f, 0.8f));
  shardLight.setIntensity(shardTaken ? 0 : 1.7f * pulse);

  dawn = std::clamp(dawn + (shardTaken ? seconds * 0.4f : 0), 0.0f, 1.0f);
  setLight();
}

void Forest::setLight() {
  Render &render = realm.engine.render;
  setTimeOfDay(render, 17.6f);
  // Mặt trời thấp, ngay phía trước mặt người đi tới: nắng xiên qua tán lá mà rọi về phía mình
  const auto heading = [](float aside, float height) { return Vec3(std::sin(aside) * std::cos(height), std::sin(height), -std::cos(aside) * std::cos(height)); };
  const float wake = smoothStep(dawn);
  FragmentShader &shader = render.getShader();
  shader.getDistantLight().setDir(heading(0.38f, 0.5f));
  shader.getDistantLight().setColor(Vec3(1.12f, 0.66f, 0.34f) * (1 + 0.35f * wake));
  const Vec3 above = Vec3(0.40f, 0.36f, 0.50f) * (1 + 0.25f * wake);
  shader.setAmbientLight(AmbientLight(above, Vec3(0.26f, 0.19f, 0.19f)));
  Sky sky = render.getSky();
  sky.horizon = mixColor({246, 146, 92}, {255, 196, 120}, wake);
  sky.zenith = mixColor({92, 78, 142}, {116, 128, 196}, wake);
  sky.stars = 0.15f * (1 - wake);
  sky.toSun = heading(0.38f, 0.2f);
  sky.sunColor = {255, 214, 140};
  render.setSky(sky);
}
