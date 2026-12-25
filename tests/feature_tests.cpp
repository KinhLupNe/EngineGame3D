// Bài thử cho những phần thêm sau: nhóm va chạm, vùng cảm ứng, mốc và trộn động tác, đổi phím, nạp
// lại file, vết dán, luồng sáng, vật mẫu. Để riêng một file chạy cho hai bộ thử chạy cùng lúc được.
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Actions.h"
#include "engine/app/Assets.h"
#include "engine/physics/StageBodies.h"
#include "engine/platform/Log.h"
#include "engine/render/DayCycle.h"
#include "engine/render/Render.h"
#include <cstdio>
#include <fstream>

static int failures = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "[ok]  " : "[HỎNG]", name);
  if (!ok)
    failures++;
}

struct TempFolder {
  std::filesystem::path path = std::filesystem::temp_directory_path() / "enginegame3d_features";

  TempFolder() {
    clean();
    std::filesystem::create_directories(path);
  }

  ~TempFolder() { clean(); }

  void clean() const {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

static bool near(float a, float b, float allowed) { return std::abs(a - b) <= allowed; }

static bool near(const Vec3 &a, const Vec3 &b, float allowed) {
  return near(a.x, b.x, allowed) && near(a.y, b.y, allowed) && near(a.z, b.z, allowed);
}

static const float STEP = 1 / 60.0f;

static BodySettings inGroup(const char *group, Motion motion = Motion::FREE) {
  BodySettings settings;
  settings.group = group;
  settings.motion = motion;
  return settings;
}

static void testGroups() {
  PhysicsWorld world;
  world.add(Shape::box(Vec3(20, 1, 20)), Vec3(0, -0.5f, 0), {}, inGroup("sàn", Motion::FIXED));
  world.setCollision("ma", "sàn", false);
  const BodyId ghost = world.add(Shape::sphere(0.5f), Vec3(-3, 2, 0), {}, inGroup("ma"));
  const BodyId ball = world.add(Shape::sphere(0.5f), Vec3(3, 2, 0), {}, inGroup("bóng"));
  for (int i = 0; i < 240; i++)
    world.step(STEP);
  check("nhóm: bị cấm thì rơi xuyên sàn, nhóm khác vẫn đứng trên sàn",
        world.getPosition(ghost).y < -5 && near(world.getPosition(ball).y, 0.5f, 0.05f));
  check("nhóm: hỏi lại đúng, thứ tự nào cũng được",
        !world.getCollision("sàn", "ma") && world.getCollision("bóng", "sàn") && world.getCollision("chưa có", "ma"));
  const auto plain = world.castRay(Vec3(3, 5, 0), Vec3(0, -1, 0), 20);
  const auto through = world.castRay(Vec3(-3, 5, 0), Vec3(0, -1, 0), 3, NO_BODY, "ma");
  const auto floor = world.castRay(Vec3(-3, 5, 0), Vec3(0, -1, 0), 5.5f, NO_BODY, "ma");
  check("nhóm: tia mang tên nhóm thì cũng xuyên theo", plain && plain->body == ball && !through && !floor &&
                                                           world.castRay(Vec3(-3, 5, 0), Vec3(0, -1, 0), 5.5f));
  world.setCollision("bóng", "sàn", false); // quả bóng đang ngủ trên sàn
  for (int i = 0; i < 120; i++)
    world.step(STEP);
  check("nhóm: cấm giữa chừng thì vật đang nằm ngủ cũng rơi", world.getPosition(ball).y < -3);
  world.setGroup(ghost, "bóng");
  check("nhóm: đổi nhóm cho vật", world.getGroup(ghost) == "bóng");
  check("nhóm: chỉ quét tường và sàn",
        world.castSphere(Vec3(0, 5, 0), Vec3(0, -1, 0), 0.2f, 10, NO_BODY, true).has_value());

  bool thrown = false;
  try {
    for (int i = 0; i < 40; i++)
      world.setCollision("nhóm " + std::to_string(i), "sàn", false);
  } catch (const std::invalid_argument &) {
    thrown = true;
  }
  check("nhóm: quá 32 nhóm thì báo lỗi", thrown);
}

static void testZones() {
  PhysicsWorld world;
  world.add(Shape::box(Vec3(20, 1, 20)), Vec3(0, -0.5f, 0), {}, inGroup("", Motion::FIXED));
  const BodyId zone = world.addZone(Shape::box(Vec3(2, 2, 2)), Vec3(0, 1, 0));
  const BodyId ball = world.add(Shape::sphere(0.3f), Vec3(0, 6, 0));
  int entered = 0, left = 0;
  const auto run = [&](int steps) {
    for (int i = 0; i < steps; i++) {
      world.step(STEP);
      for (const PhysicsWorld::ZoneEvent &event : world.getZoneEvents())
        if (event.zone == zone)
          (event.entered ? entered : left)++;
    }
  };
  run(240);
  check("vùng: rơi vào thì báo đúng một lần, không bị chắn",
        entered == 1 && left == 0 && world.getInside(zone) == std::vector<BodyId>{ball} && world.getPosition(ball).y < 0.4f);
  run(400);
  check("vùng: vật nằm ngủ bên trong vẫn tính là ở trong", world.getAwakeCount() == 0 && left == 0 &&
                                                              world.getInside(zone).size() == 1);
  world.push(ball, Vec3(world.getVelocity(ball).x + 400, 0, 0));
  run(60);
  check("vùng: văng ra thì báo một lần", left == 1 && world.getInside(zone).empty());
  check("vùng: không tính là cú va chạm, tia bắn xuyên qua",
        !world.castRay(Vec3(0, 5, 0), Vec3(0, -1, 0), 4.5f).has_value());

  entered = left = 0;
  {
    Character walker(world, Vec3(-4, 0.05f, 0));
    for (int i = 0; i < 180; i++) {
      walker.move(Vec3(3, 0, 0), 0, STEP);
      run(1);
    }
    check("vùng: nhân vật đi xuyên qua, báo vào rồi báo ra",
          entered == 1 && left == 1 && walker.getPosition().x > 3);
  }

  const BodyId guest = world.add(Shape::sphere(0.3f), Vec3(0, 0.3f, 0));
  run(5);
  const bool inside = world.getInside(zone).size() == 1;
  world.remove(guest);
  left = 0;
  run(2);
  check("vùng: vật bị gỡ khi đang ở trong thì tính là đi ra", inside && left == 1 && world.getInside(zone).empty());

  const BodyId picky = world.addZone(Shape::sphere(1), Vec3(5, 1, 5), {}, "chỉ người");
  world.setCollision("chỉ người", "thùng", false);
  world.add(Shape::box(Vec3(0.5f, 0.5f, 0.5f)), Vec3(5, 0.5f, 5), {}, inGroup("thùng"));
  const BodyId wanted = world.add(Shape::sphere(0.2f), Vec3(5, 1.2f, 5));
  run(3);
  check("vùng: chỉ để ý tới nhóm nó đụng được", world.getInside(picky) == std::vector<BodyId>{wanted});
  world.remove(picky);
  run(2);
  check("vùng: gỡ vùng đi không sao", world.getInside(picky).empty());
}

// một xương dời theo x: "a" luôn ở 0, "b" luôn ở 10, "go" đi từ 0 tới 1 trong một giây
static std::shared_ptr<ModelFile> slider() {
  auto file = std::make_shared<ModelFile>();
  file->bones = {{"root", -1, {}}};
  using Kind = ModelFile::Track::Kind;
  const auto still = [](float x) { return ModelFile::Track{0, Kind::MOVE, false, {0}, {Quat{x, 0, 0, 0}}}; };
  file->clips.push_back({"a", 1, {still(0)}, {}});
  file->clips.push_back({"b", 2, {still(10)}, {}});
  file->clips.push_back({"go", 1, {{0, Kind::MOVE, false, {0, 1}, {Quat{0, 0, 0, 0}, Quat{1, 0, 0, 0}}}}, {{0.5f, "giữa"}}});
  return file;
}

static void testMarksAndMix() {
  AnimatedModel model(slider());
  model.addMark("go", 0, "đầu");
  model.addMark("go", 1, "cuối");
  std::map<std::string, int> heard;
  const auto run = [&](int steps, float seconds) {
    for (int i = 0; i < steps; i++) {
      model.update(seconds);
      for (const std::string &mark : model.getMarks())
        heard[mark]++;
    }
  };
  model.play("go", 0);
  run(300, 0.01f);
  check("mốc: động tác lặp ba vòng thì mỗi mốc nghe ba lần", heard["giữa"] == 3 && near(static_cast<float>(heard["đầu"]), 3.5f, 0.5f));
  heard.clear();
  model.play("a", 0);
  model.play("go", 0, false);
  run(300, 0.013f);
  check("mốc: không lặp thì mỗi mốc đúng một lần, cả mốc ở cuối",
        heard["đầu"] == 1 && heard["giữa"] == 1 && heard["cuối"] == 1 && model.isFinished());
  heard.clear();
  model.play("a", 0);
  model.playOver("go", "root", 2);
  run(100, 0.017f);
  check("mốc: động tác đè cũng báo", heard["giữa"] == 1 && !model.passedMark("giữa"));

  const std::vector<AnimatedModel::MixPoint> points = {{"a", 1}, {"b", 3}};
  const auto place = [&](float value) {
    model.playMix(points, value, 0);
    model.update(0.01f);
    return model.getBonePosition("root").x;
  };
  check("trộn: giữa hai mức thì nằm giữa hai động tác",
        near(place(1), 0, 1e-4f) && near(place(2), 5, 1e-3f) && near(place(2.5f), 7.5f, 1e-3f) && near(place(3), 10, 1e-4f));
  check("trộn: ngoài hai đầu thì giữ ở đầu", near(place(0), 0, 1e-4f) && near(place(9), 10, 1e-4f));

  AnimatedModel walker(slider());
  const std::vector<AnimatedModel::MixPoint> steps = {{"a", 0}, {"go", 1}};
  int middle = 0;
  for (int i = 0; i < 200; i++) {
    walker.playMix(steps, 1, 0);
    walker.update(0.01f);
    middle += walker.passedMark("giữa");
  }
  check("trộn: vẫn báo mốc của động tác đang rõ", middle == 2);
  walker.play("b", 0);
  walker.update(0.01f);
  check("trộn: gọi play thì thôi trộn", near(walker.getBonePosition("root").x, 10, 1e-4f));
  bool thrown = false;
  try {
    walker.playMix({{"a", 2}, {"b", 1}}, 1);
  } catch (const std::invalid_argument &) {
    thrown = true;
  }
  check("trộn: mức không tăng dần thì báo lỗi", thrown);
}

static void testActions() {
  Input input;
  Actions actions(input);
  actions.add("nhảy", {Key::Space});
  actions.add("bắn", {Key::MouseLeft, Key::Q});
  input.setKey(Key::Q, true);
  check("hành động: bấm phím nào trong số đó cũng được", actions.wasPressed("bắn") && actions.isDown("bắn") && !actions.isDown("nhảy"));
  actions.rebind("nhảy", {Key::Q});
  check("hành động: đổi phím có tác dụng ngay, biết là đang trùng",
        actions.isDown("nhảy") && actions.sharing("nhảy", Key::Q) == std::vector<std::string>{"bắn"} && actions.axis("nhảy", "bắn") == 0);

  const Data saved = Data::fromText(actions.toData().toText());
  Actions later(input);
  later.fromData(saved);
  later.add("bắn", {Key::MouseLeft, Key::Q});
  later.add("nhảy", {Key::Space});
  check("hành động: lần chơi sau vẫn nhớ, chỉ ghi cái đã đổi",
        saved.size() == 1 && later.getAll()[1].keys == std::vector<Key>{Key::Q} && later.getAll()[0].keys.size() == 2);
  later.reset("nhảy");
  check("hành động: trả về phím gốc thì không còn gì để ghi",
        later.getAll()[1].keys == std::vector<Key>{Key::Space} && later.toData().size() == 0);
  Actions blank(input);
  blank.add("nhảy", {});
  bool names = true;
  for (int code = 1; code < 256; code++)
    if (const Key key = static_cast<Key>(code); canBind(key)) {
      blank.rebind("nhảy", {key});
      Actions copy(input);
      copy.add("nhảy", {});
      copy.fromData(blank.toData());
      names = names && copy.getAll()[0].keys == std::vector<Key>{key};
    }
  check("hành động: tên phím nào ghi ra cũng đọc lại được", names && !canBind(Key::Escape) && !canBind(Key::F3));
  bool thrown = false;
  try {
    actions.isDown("bay");
  } catch (const std::invalid_argument &) {
    thrown = true;
  }
  check("hành động: hỏi tên chưa khai thì báo lỗi", thrown);
}

static void writeBmp(const std::filesystem::path &path, int size, const Color &color) {
  std::ofstream out(path, std::ios::binary);
  const uint32_t bytes = 54 + size * size * 4;
  const auto put = [&](uint32_t value, int count) {
    for (int i = 0; i < count; i++)
      out.put(static_cast<char>(value >> (i * 8)));
  };
  out << "BM";
  put(bytes, 4), put(0, 4), put(54, 4), put(40, 4), put(size, 4), put(size, 4), put(1, 2), put(32, 2);
  for (int i = 0; i < 6; i++)
    put(0, 4);
  for (int i = 0; i < size * size; i++)
    out.put(static_cast<char>(color.b)).put(static_cast<char>(color.g)).put(static_cast<char>(color.r)).put(static_cast<char>(255));
}

// đẩy giờ sửa file lên, khỏi phải chờ đồng hồ của ổ đĩa nhích
static void touchFile(const std::filesystem::path &path) {
  static int ahead = 0;
  std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(++ahead));
}

static void testReload() {
  const TempFolder folder;
  Assets assets(folder.path);
  const auto red = [&] { return assets.texture("a.bmp")->front().getAverage().r; };
  writeBmp(folder.path / "a.bmp", 8, {200, 10, 10});
  const auto texture = assets.texture("a.bmp");
  const uint64_t id = texture->front().getId();
  writeBmp(folder.path / "a.bmp", 16, {40, 10, 10});
  touchFile(folder.path / "a.bmp");
  assets.refresh();
  const bool waited = red() == 200; // lần đầu thấy đổi thì chờ xem file đã ghi xong chưa
  assets.refresh();
  check("nạp lại: ảnh đổi thì nơi đang dùng thấy ngay",
        waited && texture->front().getAverage().r == 40 && texture->front().getSize() == 16 && texture->front().getId() != id &&
            assets.getReloadCount() == 1);
  std::ofstream(folder.path / "a.bmp", std::ios::binary) << "hỏng";
  touchFile(folder.path / "a.bmp");
  assets.refresh();
  assets.refresh();
  assets.refresh();
  check("nạp lại: file hỏng thì giữ bản cũ", texture->front().getAverage().r == 40 && assets.getReloadCount() == 1 &&
                                                Log::count(LogLevel::FAIL) > 0);

  MaterialLibrary materials(assets);
  const auto path = folder.path / "materials.json";
  const auto stone = materials.create("đá", {{100, 100, 100}});
  materials.save(path);
  assets.watch(path, "vật liệu", [&] { materials.load(path); });
  stone->color = {7, 7, 7}; // vừa sửa trong cửa sổ biên tập, chưa lưu
  touchFile(path);
  assets.noteSaved(path);
  assets.refresh();
  assets.refresh();
  const bool kept = stone->color.r == 7;
  Data data = materials.toData();
  std::ofstream(path) << "[{\"name\": \"đá\", \"color\": \"#010203\"}]";
  touchFile(path);
  assets.refresh();
  assets.refresh();
  check("nạp lại: vật liệu sửa bằng phần mềm khác thì đổi tại chỗ, file mình vừa ghi thì không đọc lại",
        kept && stone->color == Color{1, 2, 3});

  std::filesystem::copy_file(KNIGHT_FILE, folder.path / "k.glb");
  Render render(16, 16);
  AnimatedModel knight(assets.model("k.glb"));
  knight.addTo(render.getScene());
  knight.getPart("1H_Sword").gloss = 0.7f;
  knight.showPart("2H_Sword", false);
  const Model &hand = knight.getBone("handslot.r");
  knight.play("Walking_A");
  knight.update(0.3f);
  const Vec3 before = hand.position;
  const size_t models = render.getScene().get_models().size();
  std::ofstream(marksPath(folder.path / "k.glb")) << "{\"Walking_A\": [{\"time\": 0.4, \"name\": \"chân\"}]}";
  touchFile(marksPath(folder.path / "k.glb"));
  assets.refresh();
  assets.refresh();
  knight.update(0);
  const bool same = near(hand.position, before, 1e-4f) && knight.getPart("1H_Sword").gloss == 0.7f &&
                    !knight.getPart("2H_Sword").mesh && render.getScene().get_models().size() == models;
  bool heard = false;
  for (int i = 0; i < 30; i++) {
    knight.update(STEP);
    heard = heard || knight.passedMark("chân");
  }
  check("nạp lại: mô hình đổi file mà vẫn giữ động tác, mảnh đang giấu, đồ gắn ở tay; mốc mới có tác dụng", same && heard);

  // mô hình khác hẳn: thêm mảnh, thêm xương, đổi thứ tự động tác
  auto file = slider();
  file->parts.push_back({"thân", Mesh::createBox(Vec3(1, 1, 1)), 0, {}, {}, {}});
  AnimatedModel thing(file);
  thing.addTo(render.getScene());
  thing.getPart("thân").color = {9, 8, 7};
  thing.play("b", 0);
  thing.update(0.1f);
  Model &anchor = thing.getBone("root");
  file->bones.insert(file->bones.begin(), {"mới", -1, {}});
  file->bones[1].parent = 0;
  for (ModelFile::Clip &clip : file->clips)
    clip.tracks[0].bone = 1;
  std::swap(file->clips[0], file->clips[1]);
  file->parts.insert(file->parts.begin(), {"đầu", Mesh::createBox(Vec3(1, 1, 1)), 0, {}, {}, {}});
  file->version++;
  thing.update(0.1f);
  check("nạp lại: thêm mảnh, thêm xương, đổi thứ tự động tác vẫn chạy tiếp đúng",
        thing.getParts().size() == 2 && thing.getPart("thân").color == Color{9, 8, 7} && near(anchor.position.x, 10, 1e-3f) &&
            &thing.getBone("root") == &anchor && render.getScene().get_models().size() == models + 2);
}

static std::shared_ptr<const std::vector<Texture>> plainTexture(const Color &color, uint8_t alpha = 255) {
  return std::make_shared<std::vector<Texture>>(1, Texture(8, std::vector<Texel>(64, Texel{color, alpha})));
}

static void testDecals() {
  static const int SIZE = 80;
  Render render(SIZE, SIZE);
  Scene &scene = render.getScene();
  render.setBackground({120, 150, 200});
  Camera camera(Vec3(0, 5, 0.01f), 0, -1.55f, 0.1f, 100, 1, 1.0f); // nhìn thẳng xuống
  scene.set_camera(&camera);
  Model floor(Vec3(0, -0.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(8, 1, 8))));
  floor.color = {200, 200, 200};
  scene.addModel(&floor);
  render.drawFrame();
  const auto clean = render.getFrameBuffer().getPixels();
  Decal stain(plainTexture({255, 0, 0}));
  stain.put(Vec3(0, 0, 0), Vec3(0, 1, 0), 2);
  scene.addDecal(&stain);
  render.drawFrame();
  const auto at = [&](int x, int y) { return render.getFrameBuffer().at(x, y); };
  check("vết dán: tô đúng chỗ, ngoài vết không đổi",
        at(40, 40).r > 100 && at(40, 40).g < 5 && at(5, 40) == clean[40 * SIZE + 5] && at(40, 5) == clean[5 * SIZE + 40]);

  // một nửa mờ, chỗ ngoài khung nhìn, chồng lên nhau
  Decal over(plainTexture({0, 0, 255}));
  over.alpha = 0.5f;
  over.put(Vec3(0, 0, 0), Vec3(0, 1, 0), 0.8f);
  scene.addDecal(&over);
  render.drawFrame();
  check("vết dán: vết sau đè lên vết trước, mờ thì trộn", at(40, 40).b > 40 && at(40, 40).r > 40);

  stain.box.position = Vec3();
  Model cart(Vec3(2, 0, 0));
  stain.box.attachTo(cart);
  render.drawFrame();
  check("vết dán: gắn vào vật khác thì đi theo", at(40, 40).r < at(40, 40).b && at(66, 40).g < 5);
  stain.box.detach();

  floor.takesDecals = false;
  render.drawFrame();
  check("vết dán: vật từ chối thì không dính", render.getFrameBuffer().getPixels() == clean);
  floor.takesDecals = true;

  // dán vào tường thì mặt bên kia và mặt nằm ngang không dính
  Color paint;
  Decal wall(plainTexture({255, 255, 255}));
  wall.put(Vec3(0, 1, 0), Vec3(0, 0, 1), 1, 0, 1);
  const std::vector<DecalBox> boxes = collectDecals({&wall}, Vec3());
  check("vết dán: chỉ dính mặt quay về phía nó", boxes.size() == 1 && boxes[0].cover(Vec3(0.2f, 1.2f, 0), Vec3(0, 0, 1), 0, paint) == 1 &&
                                                     boxes[0].cover(Vec3(0.2f, 1.2f, -0.2f), Vec3(0, 0, -1), 0, paint) == 0 &&
                                                     boxes[0].cover(Vec3(0.2f, 1.2f, 0), Vec3(0, 1, 0), 0, paint) == 0);
  // đầu trên của ảnh phải nằm trên
  std::vector<Texel> halves(64, Texel{{0, 0, 0}});
  for (int i = 0; i < 32; i++)
    halves[i].color = {255, 255, 255};
  wall.texture = std::make_shared<std::vector<Texture>>(1, Texture(8, halves));
  const std::vector<DecalBox> upright = collectDecals({&wall}, Vec3());
  Color high, low;
  upright[0].cover(Vec3(0, 1.3f, 0), Vec3(0, 0, 1), 0, high);
  upright[0].cover(Vec3(0, 0.7f, 0), Vec3(0, 0, 1), 0, low);
  check("vết dán: dán lên tường thì ảnh không lộn ngược", high.r == 255 && low.r == 0);

  std::vector<Decal> many(300, Decal(plainTexture({1, 1, 1})));
  std::vector<Decal *> list;
  for (size_t i = 0; i < many.size(); i++) {
    many[i].put(Vec3(static_cast<float>(i), 0, 0), Vec3(0, 1, 0), 1);
    list.push_back(&many[i]);
  }
  const auto closest = collectDecals(list, Vec3(), 64);
  check("vết dán: nhiều quá thì giữ những vết gần nhất", closest.size() == 64 && closest.back().center.x == 63);

  // ba cách vẽ phải thấy cùng một vết
  scene.removeDecal(&over);
  stain.box.position = Vec3(0.7f, 0, 0);
  const auto trace = [&](bool gpu) {
    PathTracer tracer(gpu);
    tracer.settings.smooth = false;
    tracer.setScene(scene, render.getShader(), render.getSky(), 0, 0);
    tracer.traceExactly(camera, SIZE, SIZE, 64);
    std::vector<Color> out;
    for (int y = 0; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++)
        out.push_back(tracer.colorAt(x, y));
    return out;
  };
  const auto slow = trace(false);
  render.drawFrame();
  int different = 0;
  for (int y = 0; y < SIZE; y++)
    for (int x = 0; x < SIZE; x++) {
      const Color &a = slow[y * SIZE + x];
      const Pixel b = at(x, y);
      different += (a.r > a.g + 60) != (b.r > b.g + 60);
    }
  check("vết dán: path tracing thấy vết ở đúng chỗ như cách vẽ thường", different < 60 && slow[40 * SIZE + 50].r > slow[40 * SIZE + 50].g + 60);
  if (!PathTracer(true).isOnGpu()) {
    std::printf("[bỏ qua] máy này không có card màn hình phù hợp\n");
    return;
  }
  const auto fast = trace(true);
  double apart = 0;
  for (size_t i = 0; i < slow.size(); i++)
    apart += std::abs(slow[i].r - fast[i].r) + std::abs(slow[i].g - fast[i].g) + std::abs(slow[i].b - fast[i].b);
  apart /= slow.size() * 3.0;
  std::printf("        vết dán, card so với CPU: lệch %.2f trên 255\n", apart);
  check("vết dán: card và CPU ra cùng một hình", apart < 1);
}

static void testMist() {
  static const int WIDTH = 96, HEIGHT = 54;
  Render render(WIDTH, HEIGHT);
  Scene &scene = render.getScene();
  render.setBackground({0, 0, 0});
  render.getShader().setAmbientLight(AmbientLight(Vec3(), Vec3()));
  render.getShader().getDistantLight().setColor(Vec3());
  Camera camera(Vec3(0, 1, 8), 0, 0, 0.1f, 100, 16 / 9.0f, 1.0f);
  scene.set_camera(&camera);
  // đèn nón chiếu từ trái sang phải, một tấm ván chắn nửa bên phải
  SpotLight lamp(Vec3(-5, 1, 0), Vec3(1, 0, 0), 0.25f, 14, Vec3(1, 1, 1), 2);
  lamp.setShadows(true);
  scene.addLight(&lamp);
  Model board(Vec3(0, 1, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(0.1f, 3, 3))));
  scene.addModel(&board);
  const auto brightness = [&](int x, int y) {
    const Pixel &p = render.getFrameBuffer().at(x, y);
    return p.r + p.g + p.b;
  };
  render.drawFrame();
  const bool dark = brightness(24, 27) == 0;
  render.setMist(1);
  render.drawFrame();
  const int beam = brightness(26, 27), above = brightness(26, 50), behind = brightness(70, 27);
  std::printf("        luồng đèn %d, ngoài luồng %d, sau tấm chắn %d\n", beam, above, behind);
  check("luồng sáng: thấy luồng đèn trong không khí, ngoài luồng thì tối", dark && beam > 30 && above < beam / 6);
  check("luồng sáng: vật chắn thì luồng bị cắt", behind < beam / 6);
  const auto first = render.getFrameBuffer().getPixels();
  render.drawFrame();
  check("luồng sáng: đứng yên thì hình đứng yên, không nhấp nháy", first == render.getFrameBuffer().getPixels());
  render.setMist(0);
  render.drawFrame();
  check("luồng sáng: tắt là hết", brightness(26, 27) == 0);
}

static void testPrefabs() {
  const TempFolder folder;
  Render render(32, 32);
  Assets assets(folder.path);
  MaterialLibrary materials(assets);
  Stage stage(render, assets, materials);
  stage.start();
  StageObject &pole = stage.add(StageKind::CYLINDER, "cột");
  pole.model.position = Vec3(1, 2, 3);
  pole.model.orientation = Quat::around(Vec3(0, 1, 0), 0.7f);
  pole.body = StageBody::FIXED;
  StageObject &bulb = stage.add(StageKind::LAMP, "bóng");
  bulb.model.attachTo(pole.model);
  bulb.model.position = Vec3(0, 1, 0);
  stage.makePrefab(pole.id, "đèn đường");
  check("mẫu: vừa tạo thì vật gốc là bản sao đầu, chưa khác gì mẫu",
        stage.getPrefabs().size() == 1 && pole.prefab == "đèn đường" && !stage.isChanged(pole) && stage.rootOf(bulb) == &pole);

  const int first = pole.id;
  const int second = stage.addPrefab("đèn đường", Vec3(5, 0, 0)).id;
  const auto lampOf = [&](int id) { return stage.findIn(*stage.find(id), "bóng"); };
  check("mẫu: đặt thêm bản sao, có đủ con, đứng đúng chỗ",
        near(lampOf(second)->light->getPosition(), Vec3(5, 1, 0), 1e-4f) && stage.find(second)->body == StageBody::FIXED &&
            stage.getObjects().size() == 4 && render.getScene().get_lights().size() == 2);

  // sửa riêng bản hai, rồi sửa mẫu qua bản một
  lampOf(second)->light->setColor(Vec3(0, 0, 1));
  check("mẫu: sửa riêng một bản thì chỉ bản đó khác",
        stage.isChanged(*stage.find(second)) && !stage.isChanged(*stage.find(first)));
  lampOf(first)->light->setIntensity(3);
  lampOf(first)->light->setColor(Vec3(1, 0, 0));
  StageObject &sign = stage.add(StageKind::BOX, "biển");
  sign.model.attachTo(stage.find(first)->model);
  const int signId = sign.id;
  StageObject &guest = stage.add(StageKind::BALL, "chim"); // vật riêng đậu trên bản hai
  const int guestId = guest.id;
  guest.model.attachTo(stage.find(second)->model);
  const int bulbId = lampOf(second)->id;
  stage.applyToPrefab(first);
  check("mẫu: sửa mẫu thì mọi bản đổi theo, chỗ đã sửa riêng thì giữ",
        lampOf(second)->light->getIntensity() == 3 && near(lampOf(second)->light->getColor(), Vec3(0, 0, 1), 1e-5f) &&
            stage.findIn(*stage.find(second), "biển") && !stage.isChanged(*stage.find(first)));
  check("mẫu: dựng lại vẫn giữ số của vật, vật khác đang gắn vào không bị rơi ra",
        lampOf(second)->id == bulbId && stage.find(signId) &&
            stage.find(guestId)->model.getParent() == &stage.find(second)->model);

  // lưu, mở lại
  stage.remove(stage.findIn(*stage.find(second), "biển")->id);
  stage.save("m.json");
  const std::string text = stage.toData().toText();
  Render other(32, 32);
  Stage copy(other, assets, materials);
  copy.loadPrefabs();
  copy.load("m.json");
  check("mẫu: lưu rồi mở lại y nguyên", copy.toData().toText() == text && copy.getObjects().size() == stage.getObjects().size() &&
                                            !copy.findIn(*copy.find(second), "biển") && copy.findIn(*copy.find(first), "biển"));

  const StageObject &third = stage.duplicate(second);
  const int thirdId = third.id;
  check("mẫu: nhân đôi bản sao thì vẫn là bản sao, chép cả phần sửa riêng và vật đậu trên nó",
        third.prefab == "đèn đường" && thirdId != second && near(lampOf(thirdId)->light->getColor(), Vec3(0, 0, 1), 1e-5f) &&
            lampOf(thirdId)->id != bulbId && !stage.findIn(third, "biển") && stage.find("chim 2") &&
            stage.find("chim 2")->model.getParent() == &third.model);
  stage.resetInstance(second);
  check("mẫu: bỏ phần sửa riêng thì về y như mẫu", !stage.isChanged(*stage.find(second)) && stage.findIn(*stage.find(second), "biển") &&
                                                       near(lampOf(second)->light->getColor(), Vec3(1, 0, 0), 1e-5f));
  stage.unlink(second);
  check("mẫu: tách ra thì thành vật thường", stage.find(second)->prefab.empty() && stage.find(second)->instance == 0);

  // hoàn tác: chép cả kho mẫu lẫn màn
  const Data kept = Data::fromText(stage.prefabsData().toText()), room = Data::fromText(stage.toData().toText());
  lampOf(first)->light->setIntensity(9);
  stage.applyToPrefab(first);
  stage.setPrefabs(kept);
  stage.fromData(room);
  check("mẫu: hoàn tác được cả việc sửa mẫu", stage.toData().toText() == room.toText() && lampOf(first)->light->getIntensity() == 3);

  // file mẫu bị sửa bên ngoài
  copy.savePrefabs();
  Data content = copy.getPrefabs().at("đèn đường");
  std::string edited = content.toText();
  const size_t at = edited.find("\"intensity\": 3");
  edited.replace(at, 14, "\"intensity\": 7");
  const auto path = folder.path / "prefabs" / std::filesystem::path(u8"đèn đường.json");
  std::ofstream(path, std::ios::binary) << edited;
  touchFile(path);
  assets.refresh();
  assets.refresh();
  check("mẫu: sửa thẳng file mẫu thì mọi bản sao đổi theo ngay",
        at != std::string::npos && copy.findIn(*copy.find(first), "bóng")->light->getIntensity() == 7 &&
            copy.findIn(*copy.find(second), "bóng")->light->getIntensity() == 7);

  Assets nowhere(folder.path / "trống");
  Stage lost(other, nowhere, materials);
  lost.fromData(Data::fromText(text));
  check("mẫu: mất file mẫu thì báo lỗi, lưu lại không làm mất dữ liệu",
        lost.find(first) && lost.toData()["objects"][size_t{0}].toText() == Data::fromText(text)["objects"][size_t{0}].toText());
  bool thrown = false;
  try {
    stage.addPrefab("không có");
  } catch (const std::invalid_argument &) {
    thrown = true;
  }
  check("mẫu: đặt mẫu không tồn tại thì báo lỗi", thrown);
}

static void testStageParts() {
  const TempFolder folder;
  Render render(32, 32);
  Assets assets(folder.path);
  MaterialLibrary materials(assets);
  Stage stage(render, assets, materials);
  writeBmp(folder.path / "vet.bmp", 8, {10, 20, 30});
  StageObject &zone = stage.add(StageKind::ZONE, "cửa vào");
  zone.model.position = Vec3(0, 1, 0);
  zone.model.scale = Vec3(2, 2, 2);
  zone.group = "cảm ứng";
  StageObject &spot = stage.add(StageKind::DECAL, "vết");
  stage.setFile(spot, "vet.bmp");
  spot.decal->alpha = 0.4f;
  spot.decal->color = {1, 2, 3};
  StageObject &ball = stage.add(StageKind::BALL, "bóng");
  ball.model.position = Vec3(0, 1, 0);
  ball.body = StageBody::FREE;
  ball.group = "đồ";
  stage.setApart({{"đồ", "đồ"}});
  Stage::Environment sky;
  sky.mist = 0.3f;
  stage.start();
  stage.setEnvironment(sky);
  const std::string text = stage.toData().toText();
  stage.fromData(Data::fromText(text));
  const StageObject *read = stage.find("vết");
  check("màn: vùng, vết dán, nhóm, sương lưu rồi mở lại y nguyên",
        stage.toData().toText() == text && read->decal->texture && read->decal->alpha == 0.4f && render.getMist() == 0.3f &&
            stage.getApart().size() == 1 && render.getScene().get_decals().size() == 1);
  PhysicsWorld world;
  StageBodies bodies;
  bodies.update(world, stage);
  world.step(STEP);
  const auto events = world.getZoneEvents();
  check("màn: vùng cảm ứng của màn chạy được, hỏi ra đúng tên",
        events.size() == 1 && bodies.find(stage, events[0].zone)->model.name == "cửa vào" &&
            bodies.find(stage, events[0].body)->model.name == "bóng" && !world.getCollision("đồ", "đồ"));
  stage.setApart({});
  bodies.update(world, stage);
  check("màn: bỏ cặp cấm thì nhóm đụng nhau trở lại", world.getCollision("đồ", "đồ"));
  stage.clear();
  check("màn: dọn màn thì vết dán và sương cũng hết", render.getScene().get_decals().empty() && render.getMist() == 0);
}

static std::string readAll(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

// Không việc lưu nào được làm mất thứ người ta đã dựng
static void testKeepWork() {
  const TempFolder folder;
  Render render(32, 32);
  Assets assets(folder.path);
  MaterialLibrary materials(assets);
  Stage stage(render, assets, materials);
  std::ofstream(folder.path / "m.json") << "{\"objects\": [ hỏng";
  const std::string broken = readAll(folder.path / "m.json");
  const bool opened = stage.load("m.json");
  stage.add(StageKind::BOX, "hộp");
  stage.save("m.json");
  check("giữ màn: file hỏng thì được cất sang bên trước khi ghi đè",
        !opened && readAll(folder.path / "m.json.cu") == broken && loadData(folder.path / "m.json"));
  stage.save("m.json");
  check("giữ màn: lưu lại chính màn đang mở thì không đẻ thêm bản cũ", !std::filesystem::exists(folder.path / "m.json.cu2"));

  const std::string before = readAll(folder.path / "m.json");
  stage.clear();
  stage.start();
  stage.save("m.json");
  check("giữ màn: màn mới lưu trùng tên màn khác thì màn kia còn bản cũ", readAll(folder.path / "m.json.cu2") == before);

  std::ofstream(folder.path / "moi.json") << "{\"version\": 99, \"objects\": []}";
  check("giữ màn: màn của engine mới hơn thì không đọc bừa", !stage.load("moi.json"));
  stage.save("moi.json");
  check("giữ màn: và cũng không ghi mất nó", readAll(folder.path / "moi.json.cu").find("99") != std::string::npos);

  // game làm xê dịch rồi thì bản dựng vẫn còn nguyên
  stage.clear();
  stage.start();
  StageObject &crate = stage.add(StageKind::BOX, "thùng");
  crate.notes["sang màn"] = "man2.json";
  crate.notes["máu"] = 5;
  stage.save("m.json");
  stage.load("m.json");
  stage.find("thùng")->model.position = Vec3(9, 9, 9);
  const Data &design = stage.getDesign();
  check("giữ màn: chơi rồi mà bản lúc dựng vẫn còn", design["objects"][size_t{0}]["position"].vec3() == Vec3() && design["version"].whole() == 1);
  check("màn: ghi chú cho game lưu rồi đọc lại đúng", std::as_const(stage.find("thùng")->notes)["sang màn"].text() == "man2.json" &&
                                                           std::as_const(stage.find("thùng")->notes)["máu"].whole() == 5);

  // vật liệu không có trong kho
  const auto file = folder.path / "materials.json";
  std::ofstream(file) << "[ hỏng";
  try {
    materials.load(file);
  } catch (const std::exception &) {
  }
  materials.save(file);
  check("giữ vật liệu: kho hỏng mà không sửa gì thì không đụng vào file", readAll(file) == "[ hỏng");
  Model &model = stage.find("thùng")->model;
  model.material = materials.get("gạch");
  check("giữ vật liệu: thiếu thì màn vẫn nhớ đúng tên", stage.toData().toText().find("\"gạch\"") != std::string::npos);
  materials.fromData(Data::fromText("[{\"name\": \"gạch\", \"color\": \"#0a0b0c\"}]"));
  check("giữ vật liệu: có lại thì vật đang chờ hiện đúng ngay", model.material->color == Color{10, 11, 12});
  materials.save(file);
  check("giữ vật liệu: sửa rồi lưu thì bản hỏng được cất", readAll(folder.path / "materials.json.cu") == "[ hỏng" && loadData(file));
}

// Thêm bớt vật giữa lúc chơi không được đụng tới vật khác
static void testLiveChanges() {
  const TempFolder folder;
  Render render(32, 32);
  Assets assets(folder.path);
  MaterialLibrary materials(assets);
  Stage stage(render, assets, materials);
  stage.start();
  const auto put = [&](StageKind kind, const char *name, const Vec3 &position, StageBody body) {
    StageObject &object = stage.add(kind, name);
    object.model.position = position;
    object.body = body;
    return object.id;
  };
  const int floor = put(StageKind::BOX, "sàn", Vec3(0, -0.5f, 0), StageBody::FIXED);
  stage.find(floor)->model.scale = Vec3(40, 1, 40);
  const int ball = put(StageKind::BALL, "bóng", Vec3(0, 0.5f, 0), StageBody::FREE);
  const int coin = put(StageKind::BOX, "xu", Vec3(5, 0.5f, 5), StageBody::FIXED);
  const int zone = put(StageKind::ZONE, "vùng", Vec3(0, 1, 0), StageBody::NONE);
  stage.find(zone)->model.scale = Vec3(30, 2, 30);
  PhysicsWorld world;
  StageBodies bodies;
  bodies.update(world, stage);
  const BodyId rolling = bodies.get(*stage.find(ball)), gold = bodies.get(*stage.find(coin));
  world.setVelocity(rolling, Vec3(4, 0, 0));
  for (int i = 0; i < 30; i++)
    world.step(STEP);
  const Vec3 speed = world.getVelocity(rolling);
  const int run = stage.getRun();
  stage.remove(coin);
  const int extra = put(StageKind::BOX, "thùng mới", Vec3(-6, 3, 0), StageBody::FREE);
  bodies.update(world, stage);
  check("đang chơi: nhặt một đồng xu thì bóng vẫn lăn tiếp", bodies.get(*stage.find(ball)) == rolling && speed.x > 1 &&
                                                                 world.getVelocity(rolling) == speed && stage.getRun() == run);
  check("đang chơi: vật bị xóa thì thân cũng hết, vật mới có thân", bodies.find(stage, gold) == nullptr &&
                                                                       bodies.get(*stage.find(extra)) != NO_BODY);
  world.step(STEP);
  check("đang chơi: vùng cảm ứng chỉ báo vật mới vào", world.getZoneEvents().size() <= 1);

  stage.find(extra)->body = StageBody::FIXED;
  stage.touch();
  bodies.update(world, stage);
  check("đang chơi: đổi kiểu vật lý thì chỉ vật đó dựng lại",
        world.getMotion(bodies.get(*stage.find(extra))) == Motion::FIXED && bodies.get(*stage.find(ball)) == rolling);
  world.remove(rolling);
  stage.remove(ball); // game tự gỡ thân rồi mới xóa vật
  bodies.update(world, stage);
  world.step(STEP);
  const BodyId ground = bodies.get(*stage.find(floor));
  stage.restart();
  bodies.update(world, stage);
  check("bấm Chạy thì dựng lại từ đầu", stage.getRun() == run + 1 && bodies.get(*stage.find(floor)) != ground);
}

// Một tam giác: ba đỉnh, tọa độ ảnh, màu ở đỉnh. material và extra là đoạn JSON chèn thêm.
static void writeTriangle(const std::filesystem::path &path, const std::string &material, const std::string &extra = "",
                          bool colors = false, float width = 1) {
  const float numbers[] = {0, 0, 0, width, 0, 0, 0, 1, 0, /* uv */ 0, 0, 1, 0, 0, 1, /* màu */ 1, 0, 0, 0, 1, 0, 0, 0, 1};
  std::filesystem::path bin = path;
  bin.replace_extension(".bin");
  std::ofstream(bin, std::ios::binary).write(reinterpret_cast<const char *>(numbers), sizeof(numbers));
  const std::u8string file = bin.filename().u8string();
  std::ofstream(path, std::ios::binary)
      << R"({"asset":{"version":"2.0"},"nodes":[{"name":"a","mesh":0}],"meshes":[{"primitives":[{"material":0,"attributes":{"POSITION":0,"TEXCOORD_0":1)"
      << (colors ? R"(,"COLOR_0":2)" : "") << R"(}}]}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[9,1,0]},
        {"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"},{"bufferView":2,"componentType":5126,"count":3,"type":"VEC3"}],
        "bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":24},{"buffer":0,"byteOffset":60,"byteLength":36}],
        "buffers":[{"byteLength":96,"uri":")" << std::string(file.begin(), file.end()) << R"("}],"materials":[{)" << material << "}]" << extra << "}";
}

static const char *RED_DOT = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGM4wcUFAAJ6AN1nJ0J9AAAAAElFTkSuQmCC"; // ảnh PNG một điểm, màu (200, 10, 10)

static std::string named(const std::u8string &text) { return {text.begin(), text.end()}; }

static void testForeignModels() {
  const TempFolder folder;
  const auto at = [&](const char *name) { return folder.path / name; };
  const auto image = [](const std::string &uri) { return R"(,"textures":[{"source":0}],"images":[{"uri":")" + uri + "\"}]"; };
  const std::string withImage = R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0}})";

  // tên và thư mục có dấu, chữ không có trong bảng mã cũ của Windows
  const auto home = folder.path / u8"thư mục nhân vật ậ";
  std::filesystem::create_directories(home);
  writeTriangle(home / u8"kỵ sĩ.gltf", R"("pbrMetallicRoughness":{"baseColorFactor":[1,1,1,1]})");
  writeBmp(home / u8"ảnh ậ.bmp", 4, {9, 8, 7});
  Assets assets(home);
  check("mở file: tên và thư mục có dấu", assets.model(named(u8"kỵ sĩ.gltf"))->parts.size() == 1 &&
                                              assets.texture(named(u8"ảnh ậ.bmp"))->front().getAverage().b == 7);

  writeTriangle(at("mau.gltf"), R"("pbrMetallicRoughness":{"baseColorFactor":[0.5,1,1,1]})", "", true);
  auto file = loadModelFile(at("mau.gltf"));
  // 1/3 ánh sáng mỗi màu, riêng đỏ còn một nửa
  check("mở file: màu tô ở đỉnh nhân với màu vật liệu", file->parts[0].mesh.triangleColors.front() == Color{113, 156, 156});
  writeTriangle(at("mau.gltf"), R"("doubleSided":true,"pbrMetallicRoughness":{"baseColorFactor":[0.2158605,1,0,1]})");
  file = loadModelFile(at("mau.gltf"));
  check("mở file: màu vật liệu đổi đúng sang màu nhìn thấy, mặt sau cũng có màu",
        file->parts[0].mesh.triangleColors == std::vector<Color>(2, Color{128, 255, 0}));

  writeTriangle(at("anh.gltf"), withImage, image(std::string("data:image/png;base64,") + RED_DOT));
  file = loadModelFile(at("anh.gltf"));
  check("mở file: ảnh nhúng dạng chữ", file->parts[0].mesh.textures && file->parts[0].mesh.textures->front().getAverage() == Color{200, 10, 10});
  Log::clear();
  writeTriangle(at("thieu.gltf"), withImage, image("khong-co.png"));
  file = loadModelFile(at("thieu.gltf"));
  check("mở file: thiếu ảnh thì vẫn mở được và ghi lỗi", !file->parts[0].mesh.textures && Log::count(LogLevel::FAIL) == 1);

  writeTriangle(at("mat.gltf"), R"("pbrMetallicRoughness":{"metallicFactor":1,"roughnessFactor":0.1},"emissiveFactor":[0,0.5,0])");
  Look look = loadModelFile(at("mat.gltf"))->parts[0].look;
  const bool metal = near(look.gloss, 0.9f, 1e-3f) && near(look.glow, 0.5f, 1e-3f) && look.refraction == 0;
  writeTriangle(at("mat.gltf"), R"("pbrMetallicRoughness":{"metallicFactor":0,"roughnessFactor":0.5},
      "extensions":{"KHR_materials_transmission":{"transmissionFactor":1},"KHR_materials_ior":{"ior":1.33}})",
                R"(,"extensionsUsed":["KHR_materials_transmission","KHR_materials_ior"])");
  look = loadModelFile(at("mat.gltf"))->parts[0].look;
  check("mở file: kim loại, phát sáng, thủy tinh", metal && look.gloss == 0 && near(look.refraction, 1.33f, 1e-3f));

  writeTriangle(at("mo.gltf"), R"("alphaMode":"BLEND","pbrMetallicRoughness":{"baseColorFactor":[1,0,0,0.5]})");
  file = loadModelFile(at("mo.gltf"));
  check("mở file: trong mờ mà không có ảnh", file->parts[0].mesh.textures && file->parts[0].mesh.textures->front().getKind() == Texture::Kind::TRANSLUCENT &&
                                                 file->parts[0].mesh.cornerUVs.size() == 3);

  // ví dụ trong tài liệu của KHR_texture_transform: góc dưới trái của ảnh, xoay 90 độ
  writeTriangle(at("xoay.gltf"), R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0,"extensions":{"KHR_texture_transform":
      {"offset":[0,1],"rotation":1.57079632679,"scale":[0.5,0.5]}}}})", image(std::string("data:image/png;base64,") + RED_DOT));
  file = loadModelFile(at("xoay.gltf"));
  bool inside = true;
  for (const Vec2 &uv : file->parts[0].mesh.cornerUVs)
    inside = inside && uv.x > -1e-4f && uv.x < 0.5001f && uv.y > -1e-4f && uv.y < 0.5001f;
  check("mở file: ảnh ghép nhiều hình thì lấy đúng ô", inside);

  std::string refusal;
  writeTriangle(at("nen.gltf"), "", R"(,"extensionsRequired":["KHR_draco_mesh_compression"])");
  try {
    loadModelFile(at("nen.gltf"));
  } catch (const std::exception &error) {
    refusal = error.what();
  }
  check("mở file: lưới bị nén thì nói rõ chứ không ra một điểm", refusal.find("Draco") != std::string::npos);
  Log::clear();
  writeTriangle(at("go.gltf"), R"("normalTexture":{"index":0})", image(std::string("data:image/png;base64,") + RED_DOT));
  file = loadModelFile(at("go.gltf"));
  const auto &bumpy = file->parts[0].mesh.textures;
  check("mở file: ảnh gồ ghề đi vào ảnh dán, màu vẫn trắng",
        bumpy && bumpy->front().hasRelief() && bumpy->front().getAverage() == Color{255, 255, 255} && bumpy->front().slopeAt(0.5f, 0.5f).right > 50 &&
            bumpy->front().slopeAt(0.5f, 0.5f).up < -90 && Log::count(LogLevel::WARN) == 0);
  writeTriangle(at("go.gltf"), R"("pbrMetallicRoughness":{"metallicRoughnessTexture":{"index":0}})", image(std::string("data:image/png;base64,") + RED_DOT));
  loadModelFile(at("go.gltf"));
  check("mở file: có thứ chưa vẽ được thì nhắc một dòng", Log::count(LogLevel::WARN) == 1 && Log::getEntries().back().text.find("ảnh độ bóng") != std::string::npos);
}

static void testKeeping() {
  const TempFolder folder;
  Assets assets(folder.path);
  writeBmp(folder.path / "a.bmp", 8, {1, 2, 3});
  writeBmp(folder.path / "b.bmp", 8, {4, 5, 6});
  const void *first = assets.texture("a.bmp").get();
  const auto held = assets.texture("b.bmp");
  check("kho: không ai giữ thì vẫn khỏi đọc lại", assets.texture("a.bmp").get() == first);
  assets.releaseUnused();
  check("kho: dọn thì bỏ thứ không ai dùng, giữ thứ đang dùng", assets.getCount() == 1 && assets.texture("b.bmp") == held);

  int scene = 0, always = 0;
  std::ofstream(folder.path / "x.txt") << "1";
  assets.watch(folder.path / "x.txt", "màn", [&] { scene++; });
  assets.watch(folder.path / "x.txt", "engine", [&] { always++; }, true);
  assets.forgetSceneWatches(); // màn cũ sắp bị hủy
  touchFile(folder.path / "x.txt");
  assets.refresh();
  assets.refresh();
  check("kho: sang màn thì thôi báo cho màn cũ", scene == 0 && always == 1);

  writeTriangle(folder.path / "m.gltf", "");
  const auto model = assets.model("m.gltf");
  writeTriangle(folder.path / "m.gltf", "", "", false, 5);
  touchFile(folder.path / "m.bin"); // chỉ file nằm cạnh đổi giờ
  assets.refresh();
  assets.refresh();
  check("nạp lại: file .bin cạnh mô hình đổi thì mô hình cũng đổi", model->parts[0].mesh.vertices[1].positon.x == 5 && model->version > 0);

  setSaveName(named(u8"trò ậ"));
  const auto place = savePath("van.json").parent_path();
  setSaveName("");
  check("ván lưu: thư mục theo tên đã đặt, không theo tên file chạy", place.filename() == std::filesystem::path(u8"trò ậ") &&
                                                                             savePath("van.json").parent_path() != place);
  std::error_code ignored;
  std::filesystem::remove(place, ignored);
}

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const std::pair<const char *, void (*)()> TESTS[] = {
      {"nhóm", testGroups}, {"vùng", testZones}, {"mốc", testMarksAndMix}, {"phím", testActions}, {"nạp lại", testReload},
      {"vết dán", testDecals}, {"luồng sáng", testMist}, {"mẫu", testPrefabs}, {"màn", testStageParts},
      {"giữ màn", testKeepWork}, {"đang chơi", testLiveChanges},
      {"mở file", testForeignModels}, {"kho", testKeeping}};
  for (const auto &[name, test] : TESTS)
    try {
      test();
    } catch (const std::exception &error) {
      std::printf("[HỎNG] %s dừng giữa chừng: %s\n", name, error.what());
      failures++;
    }
  std::printf(failures ? "\n%d bài hỏng\n" : "\nTất cả đều đạt\n", failures);
  return failures != 0;
}
