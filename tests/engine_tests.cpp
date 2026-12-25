// Bài thử cho engine, chạy bằng: build.cmd test
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Assets.h"
#include "engine/app/Settings.h"
#include "engine/app/Stats.h"
#include "engine/app/Timers.h"
#include "engine/audio/Audio.h"
#include "engine/data/Data.h"
#include "engine/draw/Canvas.h"
#include "engine/physics/Body.h"
#include "engine/physics/Physics.h"
#include "engine/physics/StageBodies.h"
#include "engine/platform/CrashHandler.h"
#include "engine/platform/Log.h"
#include "engine/platform/FixedStep.h"
#include "engine/platform/Input.h"
#include "engine/platform/Parallel.h"
#include "engine/platform/Profiler.h"
#include "engine/platform/TerminalDisplay.h"
#include "engine/platform/ImageFile.h"
#include "engine/render/DayCycle.h"
#include "engine/render/GpuTracer.h"
#include "engine/render/Rasterization.h"
#include "engine/render/LightMath.h"
#include "engine/render/Render.h"
#include "engine/scene/Pick.h"
#include "engine/scene/CameraRig.h"
#include "modules/voxel/Raycast.h"
#include "modules/voxel/WorldMesh.h"
#include "modules/voxel/WorldModels.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <set>
#include <deque>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>
#include <process.h>

static int failures = 0;

// bộ khối riêng cho bài thử, không dính tới game nào
enum : BlockId { STONE = 1, GRASS, GLASS };

static std::shared_ptr<BlockSet> testBlocks() {
  auto set = std::make_shared<BlockSet>();
  set->kinds.resize(GLASS + 1);
  set->kinds[STONE].side = set->kinds[STONE].top = {150, 150, 150};
  set->kinds[GRASS].side = {130, 90, 60};
  set->kinds[GRASS].top = {100, 170, 60};
  set->kinds[GLASS].opaque = false;
  set->kinds[GLASS].joinsSame = true;
  return set;
}

struct TestWorld : World {
  TestWorld(int width, int height, int depth) : World(width, height, depth, testBlocks()) {}
};

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "[ok]  " : "[HỎNG]", name);
  if (!ok)
    failures++;
}

using Pixels = std::vector<Pixel>;
static const int SIZE = 60;
static Camera camera(Vec3(0, 0, 5), 0, 0, 0.5f, 100.0f, 1.0f, 3.14159f / 3);

static Pixels draw(const std::vector<Model *> &models) {
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  for (Model *model : models)
    render.getScene().addModel(model);
  render.drawFrame();
  return render.getFrameBuffer().getPixels();
}

static Pixel center(const Pixels &image) { return image[SIZE / 2 * SIZE + SIZE / 2]; }

static std::shared_ptr<Mesh> cubeMesh() {
  return std::make_shared<Mesh>(Mesh::createCube(1, 1, 1));
}

static std::shared_ptr<Mesh> triangleMesh(Vec3 a, Vec3 b, Vec3 c) {
  return std::make_shared<Mesh>(Mesh::createTriangle(a, b, c));
}

static void testScene() {
  Model cube(Vec3(-1, 0, 0), cubeMesh());
  Model triangle(Vec3(1, 0, 0), triangleMesh({-1, -1, 0}, {1, -1, 0}, {0, 1, 0}));
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  render.getScene().addModel(&cube);
  render.getScene().addModel(&triangle);
  render.getScene().removeModel(&cube);
  render.drawFrame();
  check("xóa một vật, vật còn lại vẽ đúng",
        render.getFrameBuffer().getPixels() == draw({&triangle}));

  Model empty(Vec3(0, 0, 0));
  check("vật chưa có lưới không làm sập", draw({&empty}) == draw({}));

  const Pixels before = draw({&cube});
  cube.mesh->indices.resize(6);
  check("sửa lưới là thấy ngay trên hình", draw({&cube}) != before);
}

static void testLighting() {
  const float quarter = 3.14159265f / 2;
  Model cube(Vec3(0, 0, 0), cubeMesh());
  const Pixel expected = center(draw({&cube}));
  bool same = expected.light > 0;
  for (int i = 1; i < 4; i++) {
    cube.rotation = Vec3(0, i * quarter, 0);
    same = same && center(draw({&cube})) == expected;
  }
  check("mặt nào quay ra trước cũng sáng như nhau", same);

  // kéo bằng scale phải sáng giống lưới dựng sẵn ở kích thước đó
  const Vec3 a(-1, -1, 0.5f), b(1, -1, -0.5f), c(0, 1, 0);
  Model scaled(Vec3(0, 0, 0), triangleMesh(a, b, c));
  scaled.scale = Vec3(0.5f, 1, 2);
  Model built(Vec3(0, 0, 0), triangleMesh({-0.5f, -1, 1}, {0.5f, -1, -1}, {0, 1, 0}));
  check("scale lệch trục vẫn sáng đúng",
        center(draw({&built})).light > 0 && center(draw({&scaled})) == center(draw({&built})));

  FragmentShader shader;
  shader.getDistantLight().setDir(Vec3(0, 0, 1));
  check("mặt đối diện đèn sáng tối đa, quay lưng thì không có nắng",
        shader.direct(Vec3(0, 0, 1)) == Vec3(1, 1, 1) &&
            shader.direct(Vec3(0, 0, -1)) == Vec3(0, 0, 0));
}

static void testOcclusion() {
  TestWorld world(5, 5, 5);
  world.setBlock(2, 1, 2, STONE);
  const Mesh alone = buildWorldMesh(world);
  check("khối đứng một mình không có góc khuất",
        std::all_of(alone.cornerOcclusion.begin(), alone.cornerOcclusion.end(),
                    [](float open) { return open == 1; }));

  // thêm một khối chéo phía trên: mặt trên của khối dưới có đúng hai góc bị chắn
  world.setBlock(3, 2, 2, STONE);
  const Mesh stairs = buildWorldMesh(world);
  bool nearDark = true, farBright = true;
  for (size_t i = 0; i < stairs.indices.size(); i++) {
    const size_t k = i / 3 * 3;
    const auto at = [&](size_t n) { return stairs.vertices[stairs.indices[n]].positon; };
    if (at(k).y != 2 || at(k + 1).y != 2 || at(k + 2).y != 2 || (at(k) + at(k + 1) + at(k + 2)).x > 9)
      continue;
    if (at(i).x == 3)
      nearDark = nearDark && stairs.cornerOcclusion[i] < 1;
    else
      farBright = farBright && stairs.cornerOcclusion[i] == 1;
  }
  check("chỉ góc sát khối bên cạnh mới tối", nearDark && farBright);
}

// Lưới kín quay mặt ra ngoài: cạnh nào cũng có đúng một cạnh ngược chiều đi cùng,
// và thể tích tính theo chiều các mặt phải dương.
static bool isClosed(const Mesh &mesh, float &volume) {
  std::vector<std::pair<Vec3, Vec3>> edges;
  volume = 0;
  for (size_t k = 0; k < mesh.indices.size(); k += 3) {
    Vec3 p[3];
    for (int i = 0; i < 3; i++)
      p[i] = mesh.vertices[mesh.indices[k + i]].positon;
    volume += Vec3::multi(p[0], p[1] * p[2]) / 6;
    for (int i = 0; i < 3; i++)
      edges.push_back({p[i], p[(i + 1) % 3]});
  }
  for (const auto &edge : edges)
    if (std::count(edges.begin(), edges.end(), std::pair(edge.second, edge.first)) != 1)
      return false;
  return true;
}

static void testCurves() {
  float volume;
  check("hình cầu kín, đúng thể tích",
        isClosed(Mesh::createSphere(1, 48), volume) && volume > 4.10f && volume < 4.19f);
  check("hình trụ kín, đúng thể tích",
        isClosed(Mesh::createCylinder(1, 2, 48), volume) && volume > 6.20f && volume < 6.29f);

  // cắt ngang quả cầu: mặt cong đổi sáng từng chút, mặt phẳng thì nhảy bậc
  const auto biggestStep = [](bool smooth) {
    auto mesh = std::make_shared<Mesh>(Mesh::createSphere(1.5f, 16));
    mesh->smooth = smooth;
    Model ball(Vec3(0, 0, 0), mesh);
    const Pixels image = draw({&ball});
    int step = 0;
    for (int x = SIZE / 2 - 8; x < SIZE / 2 + 8; x++)
      step = (std::max)(step, std::abs(image[SIZE / 2 * SIZE + x].light -
                                       image[SIZE / 2 * SIZE + x + 1].light));
    return step;
  };
  const int smooth = biggestStep(true), flat = biggestStep(false);
  check("mặt cong sáng tối chuyển mượt", smooth * 2 < flat);
}

static const Texel RED{{255, 0, 0}}, GREEN{{0, 255, 0}}, BLUE{{0, 0, 255}}, WHITE{{255, 255, 255}};

static std::shared_ptr<const std::vector<Texture>> oneTexture(int size, std::vector<Texel> texels) {
  return std::make_shared<std::vector<Texture>>(1, Texture(size, std::move(texels)));
}

// tấm vuông cạnh 2 đứng trước camera, ảnh phủ kín một lần
static std::shared_ptr<Mesh> board(std::shared_ptr<const std::vector<Texture>> textures) {
  auto mesh = std::make_shared<Mesh>(Mesh::createQuad(2, 2));
  mesh->textures = std::move(textures);
  return mesh;
}

// chiếu một điểm trong thế giới lên khung hình
static Pixel seenAt(const Render &render, const Camera &view, const Vec3 &p) {
  const Vec4 clip = view.getProjectionMatrix() * view.getViewMatrix() * Vec4(p.x, p.y, p.z, 1);
  const FrameBuffer &frame = render.getFrameBuffer();
  return frame.at(static_cast<int>((clip.x / clip.w + 1) / 2 * frame.getWidth()),
                  static_cast<int>((clip.y / clip.w + 1) / 2 * frame.getHeight()));
}

static void testTexture() {
  const Texture t(2, {RED, GREEN, BLUE, WHITE}); // dòng trên: đỏ, xanh lá
  check("lấy đúng điểm trên ảnh, quá mép thì lặp lại",
        t.sample(0.25f, 0.75f).color == RED.color && t.sample(0.75f, 0.25f).color == WHITE.color &&
            t.sample(-0.75f, 1.75f).color == RED.color);
  // nửa lượng ánh sáng thật hiện trên màn hình là 188 chứ không phải 128
  check("bản thu nhỏ là trung bình của ảnh gốc",
        t.getLevelCount() == 2 && t.sample(0, 0, 1).color == Color{188, 188, 188});

  Render render(SIZE, SIZE);
  render.disableShadows();
  render.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(1, 1, 1)));
  render.getScene().set_camera(&camera);
  Model sign(Vec3(0, 0, 0), board(oneTexture(2, {RED, GREEN, BLUE, WHITE})));
  render.getScene().addModel(&sign);
  render.drawFrame();
  check("ảnh dán đứng thẳng, không lộn ngược hay soi gương",
        seenAt(render, camera, Vec3(-0.5f, 0.5f, 0)).color() == RED.color &&
            seenAt(render, camera, Vec3(0.5f, 0.5f, 0)).color() == GREEN.color &&
            seenAt(render, camera, Vec3(-0.5f, -0.5f, 0)).color() == BLUE.color);

  // nghiêng tấm gần nằm ngang: ranh giới giữa hai nửa ảnh vẫn phải nằm đúng giữa tấm
  sign.rotation = Vec3(-1.2f, 0, 0);
  render.drawFrame();
  const Mat4 world = sign.getWorldMatrix();
  bool straight = true;
  for (float y : {-0.8f, -0.4f, -0.15f, 0.15f, 0.4f, 0.8f}) {
    const Vec4 p = world * Vec4(-0.5f, y, 0, 1);
    straight = straight && seenAt(render, camera, Vec3(p.x, p.y, p.z)).color() ==
                               (y > 0 ? RED : BLUE).color;
  }
  check("mặt nghiêng thì ảnh không bị méo", straight);

  // ảnh bên: nửa trên xanh lá, nửa dưới đỏ
  const auto blocks = testBlocks();
  blocks->textures = oneTexture(2, {GREEN, GREEN, RED, RED});
  bool upright = true;
  for (int side = 0; side < 4; side++) {
    World one(1, 1, 1, blocks);
    one.setBlock(0, 0, 0, GRASS);
    Model block(Vec3(-0.5f, -0.5f, -0.5f), std::make_shared<Mesh>(buildWorldMesh(one)));
    const Vec3 eyes[4] = {{0, 0, 2}, {2, 0, 0}, {0, 0, -2}, {-2, 0, 0}};
    Camera around(eyes[side], side * 3.14159265f / 2, 0, 0.1f, 100, 1, 3.14159f / 3);
    Render close(SIZE, SIZE);
    close.disableShadows();
    close.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(1, 1, 1)));
    close.getScene().set_camera(&around);
    close.getScene().addModel(&block);
    close.drawFrame();
    const Vec3 face = eyes[side] * 0.25f;
    const Pixel high = seenAt(close, around, face + Vec3(0, 0.46f, 0));
    const Pixel low = seenAt(close, around, face - Vec3(0, 0.3f, 0));
    upright = upright && high.g > high.r && low.r > low.g;
  }
  check("ảnh trên bốn mặt bên của khối đều đứng thẳng", upright);
}

static void testSeeThrough() {
  const Texel hole{{0, 0, 0}, 0}, pane{{0, 0, 255}, 128};
  Render render(SIZE, SIZE);
  render.disableShadows();
  render.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(1, 1, 1)));
  render.getScene().set_camera(&camera);
  Model back(Vec3(0, 0, -1), board(oneTexture(1, {RED})));
  Model leaf(Vec3(0, 0, 0), board(oneTexture(2, {GREEN, hole, hole, GREEN})));
  render.getScene().addModel(&back);
  render.getScene().addModel(&leaf);
  render.drawFrame();
  check("lá đục lỗ: qua lỗ thấy vật phía sau",
        seenAt(render, camera, Vec3(-0.4f, 0.4f, 0)).color() == GREEN.color &&
            seenAt(render, camera, Vec3(0.4f, 0.4f, 0)).color() == RED.color);

  // hai tấm kính khác màu, thêm vào cảnh theo thứ tự ngược vẫn phải pha đúng
  Model nearPane(Vec3(0, 0, 0.5f), board(oneTexture(1, {pane})));
  Model farPane(Vec3(0, 0, 0), board(oneTexture(1, {Texel{{0, 255, 0}, 128}})));
  render.getScene().removeModel(&leaf);
  render.getScene().addModel(&nearPane);
  render.getScene().addModel(&farPane);
  render.drawFrame();
  const Pixel mixed = seenAt(render, camera, Vec3(0.1f, 0.1f, 0));
  check("kính pha màu theo đúng thứ tự xa gần", mixed.b > mixed.g && mixed.g > mixed.r && mixed.r > 40);
}

static void testImageFile() {
  // tự ghi một file BMP 2 x 2 rồi đọc lại
  const auto path = std::filesystem::temp_directory_path() / "enginegame3d_test.bmp";
  unsigned char bmp[54 + 16] = {'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2};
  bmp[22] = 2, bmp[26] = 1, bmp[28] = 24, bmp[34] = 16;
  const unsigned char rows[16] = {255, 0, 0, 255, 255, 255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 0};
  std::copy(rows, rows + 16, bmp + 54); // dòng dưới: xanh dương, trắng. Dòng trên: đỏ, xanh lá
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<char *>(bmp), sizeof(bmp));
  const Texture t = loadTexture(path);
  std::filesystem::remove(path);
  check("đọc ảnh từ file đúng màu, đúng chiều",
        t.getSize() == 2 && t.sample(0, 0.9f).color == RED.color &&
            t.sample(0.9f, 0.9f).color == GREEN.color && t.sample(0, 0).color == BLUE.color);
}

static void testShadow() {
  // nhìn thẳng xuống một tấm nền, mặt trời ở ngay trên đầu hơi lệch
  TestWorld world(9, 1, 9);
  for (int x = 0; x < 9; x++)
    for (int z = 0; z < 9; z++)
      world.setBlock(x, 0, z, STONE);
  Model floor(Vec3(-4.5f, -1, -4.5f), std::make_shared<Mesh>(buildWorldMesh(world)));
  Model cube(Vec3(0, 2, 0), cubeMesh());
  Camera view(Vec3(0, 5, 5), 0, -0.785f, 0.5f, 100.0f, 1.0f, 3.14159f / 3);
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&view);
  render.getScene().addModel(&floor);
  render.getShader().getDistantLight().setDir(Vec3(0.5f, 1, 0));
  render.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(0.1f, 0.1f, 0.1f)));

  render.drawFrame();
  const Pixels empty = render.getFrameBuffer().getPixels();
  render.disableShadows();
  render.drawFrame();
  check("nền trống không tự đổ bóng lốm đốm", empty == render.getFrameBuffer().getPixels());

  render.setShadows(1024, 24.0f);
  render.getScene().addModel(&cube);
  render.drawFrame();
  // khối ở độ cao 2, nắng chếch 0.5 nên bóng rơi về x = -1 trên mặt nền y = 0
  const auto lightAt = [&](const Vec3 &p) {
    const Vec4 clip = view.getProjectionMatrix() * view.getViewMatrix() * Vec4(p.x, p.y, p.z, 1);
    const int x = static_cast<int>((clip.x / clip.w + 1) / 2 * SIZE);
    const int y = static_cast<int>((clip.y / clip.w + 1) / 2 * SIZE);
    return render.getFrameBuffer().at(x, y).light;
  };
  const int inside = lightAt(Vec3(-1, 0, 0)), outside = lightAt(Vec3(1.5f, 0, 0.5f));
  check("bóng đổ đúng chỗ", inside > 0 && inside < outside / 2);
}

static void testFixedStep() {
  FixedStep fast(60);
  int steps = 0;
  for (int i = 0; i < 1000; i++)
    steps += fast.advance(0.001);
  check("máy nhanh: 1 giây chạy 60 bước", steps >= 59 && steps <= 60);

  FixedStep slow(60);
  steps = 0;
  for (int i = 0; i < 20; i++)
    steps += slow.advance(0.05);
  check("máy chậm 20 hình/giây: vẫn 60 bước", steps >= 59 && steps <= 60);

  FixedStep stalled(60);
  const int during = stalled.advance(3.0);
  const int after = stalled.advance(1.0 / 60);
  check("khựng 3 giây không chạy đuổi theo", during == 3 && after <= 1);
}

static void testProfiler() {
  Profiler profiler;
  int counted = 0;
  for (int i = 0; i < 5; i++) {
    profiler.add("vẽ", 2);
    profiler.add("vẽ", 1);
    counted += profiler.endFrame();
  }
  check("đo tốc độ: bỏ ba khung đầu", counted == 2 && profiler.getHistory().size() == 2);
  check("đo tốc độ: cộng dồn trong một khung", profiler.getHistory().back().parts.at(0) == 3);
  profiler.add("vẽ", 500);
  profiler.skipFrames();
  check("mở cửa sổ không bị tính là game giật", !profiler.endFrame() && profiler.getHistory().size() == 2);
  for (size_t i = 0; i < Profiler::KEPT + 10; i++)
    profiler.endFrame();
  check("đo tốc độ: chỉ nhớ số khung có hạn", profiler.getHistory().size() == Profiler::KEPT);

  std::deque<Profiler::Frame> frames(198, {10, {}});
  frames.push_back({40, {}});
  frames.push_front({60, {}});
  check("1% chậm nhất: lấy trung bình đúng mấy khung tệ nhất", std::abs(Profiler::slowestPercent(frames) - 20) < 0.01f);
  check("1% chậm nhất: chưa có khung nào thì là 0", Profiler::slowestPercent({}) == 0);
}

static void testStats() {
  Stats stats;
  stats.set("tốc độ", 1.5f);
  stats.set("số vật", 3);
  stats.set("chạm đất", true);
  stats.set("đứng ở", Vec3(1, -0.001f, 2));
  for (int i = 0; i < 400; i++)
    stats.endFrame();
  stats.set("tốc độ", 2.0f);
  const auto &items = stats.getItems();
  check("thông số: cùng tên thì thay số cũ", items.size() == 4 && items[0].text == "2.00" && items[1].text == "3");
  check("thông số: chữ và vị trí", items[2].text == "có" && items[3].text == "1.00   0.00   2.00");
  check("thông số: chỉ số mới có đường, dài có hạn", items[0].history.size() == 300 && items[3].history.empty());
}

static void testColor() {
  Model cube(Vec3(0, 0, 0), cubeMesh());
  cube.color = {200, 0, 0};
  const Pixel red = center(draw({&cube}));
  check("vật lấy màu của model", red.r > 0 && red.g == 0 && red.b == 0);

  TestWorld world(3, 3, 3);
  world.setBlock(1, 1, 1, GRASS);
  const Mesh grass = buildWorldMesh(world);
  int top = 0, side = 0;
  for (const Color &color : grass.triangleColors) {
    top += color == Color{100, 170, 60};
    side += color == Color{130, 90, 60};
  }
  check("khối cỏ: 2 tam giác trên xanh, 10 tam giác còn lại nâu", top == 2 && side == 10);
  world.setBlock(2, 1, 1, STONE);
  check("hai khối sát nhau bỏ mặt chung", buildWorldMesh(world).indices.size() == 2 * 5 * 6);
}

// Tường kín chụp từ nhiều góc: điểm nền nằm lọt giữa bốn điểm tường là lỗ thủng.
static void testNoHoles() {
  TestWorld world(12, 12, 1);
  for (int x = 0; x < 12; x++)
    for (int y = 0; y < 12; y++)
      world.setBlock(x, y, 0, STONE);
  Model wall(Vec3(-6, -6, 0), std::make_shared<Mesh>(buildWorldMesh(world)));
  const int size = 160;
  Render render(size, size);
  Camera view(Vec3(0, 0, 9), 0, 0, 0.5f, 100.0f, 1.0f, 3.14159f / 3);
  render.getScene().set_camera(&view);
  render.getScene().addModel(&wall);
  int holes = 0;
  for (int i = 0; i < 300; i++) {
    view.pos = Vec3(i % 7 - 3.0f, i % 5 - 2.0f, 7 + i % 11 * 0.5f);
    view.yaw = (i % 13 - 6) * 0.07f;
    view.pitch = (i % 17 - 8) * 0.04f;
    render.drawFrame();
    const FrameBuffer &frame = render.getFrameBuffer();
    for (int y = 1; y < size - 1; y++)
      for (int x = 1; x < size - 1; x++)
        holes += frame.at(x, y).light == 0 && frame.at(x - 1, y).light && frame.at(x + 1, y).light &&
                 frame.at(x, y - 1).light && frame.at(x, y + 1).light;
  }
  check("tường kín không có lỗ thủng", holes == 0);
}

// Hai tam giác ghép thành hình vuông: điểm nào cũng được tô đúng một lần.
static void testSharedEdge() {
  const ScreenPoint corners[4] = {{2, 2, 0.5f}, {12, 2, 0.5f}, {12, 12, 0.5f}, {2, 12, 0.5f}};
  std::vector<int> count(16 * 16);
  const auto draw = [&](int x, int y, float, float, float) { count[y * 16 + x]++; };
  rasterizeTriangle(corners[0], corners[1], corners[2], 16, 16, draw);
  rasterizeTriangle(corners[0], corners[2], corners[3], 16, 16, draw);
  int once = 0, more = 0;
  for (int c : count) {
    once += c == 1;
    more += c > 1;
  }
  check("điểm trên cạnh chung chỉ tô một lần", once == 100 && more == 0);
}

// ở chế độ ký tự, chữ nhỏ của game được in thành chữ thật, có dấu, đúng dòng
static void testCaptions() {
  FrameBuffer frame(40, 20);
  frame.clear({90, 120, 200});
  Font font(std::filesystem::path("C:/Windows/Fonts/tahoma.ttf"), 10);
  frame.startCaptions(true);
  Canvas(frame).drawText(font, "Bấm để chơi", 20, 4, {{255, 255, 255}, 1, true, Align::CENTER});
  const std::string text = TerminalEncoder().encode(frame, 40, 10, TerminalMode::ASCII);
  size_t at = 0;
  for (const char *letter : {"B", "ấ", "m", " ", "đ", "ể", " ", "c", "h", "ơ", "i"})
    if (at != std::string::npos)
      at = text.find(letter, at);
  check("terminal: chữ nhỏ in thành chữ thật", frame.getCaptions().size() == 1 && at != std::string::npos);
  // dạng tô kín: chữ thật trên nền tối, không được thành khối trắng
  const std::string solid = TerminalEncoder().encode(frame, 40, 10, TerminalMode::COLOR);
  check("terminal: dạng tô kín cũng in chữ thật trên nền tối",
        solid.find("ấ") != std::string::npos && solid.find("48;2;12;12;16m") != std::string::npos && solid.find("48;2;255;255;255m") == std::string::npos);
  frame.startCaptions(false);
  Canvas(frame).drawText(font, "Bấm", 2, 4);
  int painted = 0;
  for (const Pixel &pixel : frame.getPixels())
    painted += pixel.color() != Color{90, 120, 200};
  check("terminal: tắt đi thì chữ lại tô bằng điểm ảnh", frame.getCaptions().empty() && painted > 0);
}

// Ô chữ nhỏ thì ghép chữ từ ký tự chấm nổi, vẫn nằm trên hình, chừng nửa cỡ so với tô bằng điểm ảnh
static void testDottedCaptions() {
  FrameBuffer frame(320, 180);
  frame.clear({90, 120, 200});
  frame.startCaptions(true);
  frame.addCaption({4, 12, U"FPS 60", {255, 255, 255}});
  TerminalEncoder encoder;
  const std::string text = encoder.encode(frame, 320, 90, TerminalMode::ASCII);
  int dots = 0;
  for (size_t at = text.find("\xe2\xa0"); at != std::string::npos; at = text.find("\xe2\xa0", at + 1))
    dots++;
  check("terminal: ô nhỏ thì chữ ghép từ chấm, nằm trên hình", dots > 8 && text.find("FPS 60") == std::string::npos);
  check("terminal: chữ không đổi thì không in lại", encoder.encode(frame, 320, 90, TerminalMode::ASCII).empty());
}

static void testTerminal() {
  FrameBuffer frame(4, 4);
  frame.clear({10, 20, 30});
  TerminalEncoder encoder;
  const std::string first = encoder.encode(frame, 4, 2, TerminalMode::COLOR);
  check("terminal: gửi đúng màu nền", first.find("48;2;10;20;30m") != std::string::npos);
  check("terminal: hình không đổi thì không gửi gì",
        encoder.encode(frame, 4, 2, TerminalMode::COLOR).empty());

  frame.set(0, 3, Pixel({255, 0, 0}, 255)); // góc trên bên trái
  const std::string changed = encoder.encode(frame, 4, 2, TerminalMode::COLOR);
  check("terminal: chỉ gửi ô vừa đổi",
        changed == "\x1b[1;1H\x1b[48;2;10;20;30m\x1b[38;2;255;0;0m\xe2\x96\x80\x1b[0m");

  // Chế độ ký tự: chỉ có chữ trên nền đen, chất liệu chọn loại chữ, màu chữ giữ đúng tông của hình
  struct Letter {
    char glyph = ' ';
    int r = 0, g = 0, b = 0;
    bool painted = false; // có tô nền
  };
  const auto letterOf = [](const Color &color, Matter matter) {
    FrameBuffer frame(8, 8);
    frame.clear(color);
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++)
        frame.setMatter(x, y, matter);
    const std::string text = TerminalEncoder().encode(frame, 8, 4, TerminalMode::ASCII);
    Letter out;
    out.painted = text.find("48;2;") != std::string::npos;
    if (const size_t at = text.find("38;2;"); at != std::string::npos) {
      std::sscanf(text.c_str() + at, "38;2;%d;%d;%dm", &out.r, &out.g, &out.b);
      out.glyph = text[text.find('m', at) + 1];
    }
    return out;
  };
  bool black = true, sameHue = true;
  for (const Color &color : {Color{120, 180, 230}, Color{200, 40, 36}, Color{60, 120, 50}, Color{90, 60, 40}, Color{255, 170, 60}, Color{255, 255, 255}})
    for (const Matter matter : {Matter::STONE, Matter::WOOD, Matter::PLANT, Matter::METAL, Matter::SKY, Matter::LIGHT}) {
      const Letter letter = letterOf(color, matter);
      black = black && !letter.painted && letter.glyph != ' ';
      // tỉ lệ giữa ba kênh, tính trên lượng sáng thật, phải y như của hình
      const auto linear = [](int v) { return std::pow(v / 255.0f, 2.2f); };
      const float most = (std::max)({linear(color.r), linear(color.g), linear(color.b)}), shown = (std::max)({linear(letter.r), linear(letter.g), linear(letter.b)});
      for (const auto &[own, seen] : {std::pair(color.r, letter.r), std::pair(color.g, letter.g), std::pair(color.b, letter.b)})
        sameHue = sameHue && std::abs(linear(own) / most - linear(seen) / shown) < 0.05f;
    }
  check("ký tự: chỉ có chữ, không bao giờ tô nền", black);
  check("ký tự: màu chữ đúng tông màu của hình", sameHue);
  const std::set<char> kinds = {letterOf({150, 150, 150}, Matter::STONE).glyph, letterOf({150, 150, 150}, Matter::WOOD).glyph, letterOf({150, 150, 150}, Matter::METAL).glyph,
                                letterOf({150, 150, 150}, Matter::GLASS).glyph, letterOf({150, 150, 150}, Matter::PLANT).glyph};
  check("ký tự: mỗi chất liệu một loại chữ", kinds.size() == 5);
  // càng sáng thì mực nhân màu càng nhiều, không bao giờ tụt
  bool rising = true;
  const std::string order = "';^*vyYwVWMg@"; // cỏ, từ ít mực tới nhiều
  size_t last = 0;
  for (int v = 40; v <= 255; v += 5) {
    const size_t at = order.find(letterOf({0, static_cast<uint8_t>(v), 0}, Matter::PLANT).glyph);
    rising = rising && (at == std::string::npos || at + 2 >= last);
    last = at == std::string::npos ? last : (std::max)(at, last);
  }
  check("ký tự: hình sáng dần thì chữ đậm dần", rising && last + 1 == order.size());
  const auto front = letterOf({255, 255, 255}, Matter::CLASSIC), above = letterOf({188, 188, 188}, Matter::CLASSIC), side = letterOf({80, 80, 80}, Matter::CLASSIC);
  check("ký tự: chữ đời đầu, sáng tối chỉ do chữ, màu như nhau", front.glyph == '@' && above.glyph == '*' && side.glyph == '.' && front.r == side.r && front.g == side.g && front.b == side.b);
  check("ký tự: tối thui thì để trống", letterOf({8, 10, 14}, Matter::SKY).glyph == ' ');
  check("ký tự: đoán đúng chất liệu", guessMatter({110, 170, 80}, 0, 0, 0) == Matter::PLANT && guessMatter({150, 100, 60}, 0, 0, 0) == Matter::WOOD &&
                                          guessMatter({160, 158, 150}, 0, 0, 0) == Matter::STONE && guessMatter({250, 250, 250}, 0, 0, 0) == Matter::CLOUD &&
                                          guessMatter({255, 200, 100}, 1, 0, 0) == Matter::METAL && guessMatter({255, 255, 255}, 0, 0, 1.5f) == Matter::GLASS &&
                                          guessMatter({255, 90, 40}, 0, 1, 0) == Matter::LIGHT && guessMatter({200, 30, 40}, 0, 0, 0) == Matter::CLOTH);
}

// Bộ vẽ ghi đúng chất của từng điểm ảnh, cả khi có tấm kính đứng trước
static void testMatters() {
  const auto cube = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  Render render(64, 64);
  render.setMatters(true);
  Camera eye(Vec3(0, 0, 5), 0, 0, 0.1f, 60, 1);
  render.getScene().set_camera(&eye);
  Model left(Vec3(-1, 0, 0), cube), right(Vec3(1, 0, 0), cube), pane(Vec3(1, 0, 2), cube);
  left.color = {150, 100, 60};
  right.matter = Matter::STONE;
  pane.refraction = 1.5f;
  pane.scale = Vec3(0.4f, 0.4f, 0.1f);
  for (Model *model : {&left, &right, &pane})
    render.getScene().addModel(model);
  render.drawFrame();
  const FrameBuffer &frame = render.getFrameBuffer();
  check("chất liệu: đoán gỗ, nghe theo đá, thấy kính, còn lại là trời",
        frame.matterAt(21, 32) == Matter::WOOD && frame.matterAt(37, 36) == Matter::STONE && frame.matterAt(48, 32) == Matter::GLASS && frame.matterAt(32, 60) == Matter::SKY);
}

static void testRaycast() {
  TestWorld world(8, 8, 8);
  world.setBlock(5, 2, 3, STONE);
  const auto solid = [&](int x, int y, int z) { return world.isOpaque(x, y, z); };
  const auto hit = castRay(Vec3(0.5f, 2.5f, 3.5f), Vec3(1, 0, 0), 10, solid);
  check("tia trúng đúng khối, đúng mặt, đúng khoảng cách",
        hit && hit->x == 5 && hit->y == 2 && hit->z == 3 && hit->nx == -1 && hit->ny == 0 &&
            hit->nz == 0 && std::abs(hit->distance - 4.5f) < 0.001f);
  check("tia quá ngắn hoặc sai hướng thì không trúng",
        !castRay(Vec3(0.5f, 2.5f, 3.5f), Vec3(1, 0, 0), 4, solid) &&
            !castRay(Vec3(0.5f, 2.5f, 3.5f), Vec3(0, 1, 0), 50, solid));

  // so với cách dò từng bước thật nhỏ, ở nhiều hướng bất kỳ
  bool same = true;
  for (int i = 0; i < 300; i++) {
    const Vec3 origin(1.3f, 2.2f, 1.7f);
    const Vec3 direction = Vec3(1 + i % 7 * 0.4f, i % 11 * 0.1f - 0.5f, i % 13 * 0.2f).normalize();
    bool stepped = false;
    for (float d = 0; d < 9 && !stepped; d += 0.002f) {
      const Vec3 p = origin + direction * d;
      stepped = p.x >= 0 && p.y >= 0 && p.z >= 0 &&
                world.getBlock(int(p.x), int(p.y), int(p.z)) != AIR;
    }
    same = same && stepped == castRay(origin, direction, 9, solid).has_value();
  }
  check("tia theo 300 hướng khớp với cách dò từng chút một", same);
}

static void testLamps() {
  TestWorld world(9, 3, 9);
  for (int x = 0; x < 9; x++)
    for (int z = 0; z < 9; z++)
      world.setBlock(x, 0, z, STONE);
  for (int z = 0; z < 9; z++)
    world.setBlock(6, 1, z, STONE); // bức tường chắn ngang
  Model ground(Vec3(0, 0, 0), std::make_shared<Mesh>(buildWorldMesh(world)));
  Camera above(Vec3(4.5f, 12, 4.6f), 0, -1.5f, 0.5f, 100, 1, 3.14159f / 3);
  Render render(SIZE * 2, SIZE * 2);
  render.disableShadows();
  render.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(0.02f, 0.02f, 0.02f)));
  render.getShader().getDistantLight().setIntensity(0);
  render.getScene().set_camera(&above);
  render.getScene().addModel(&ground);
  PointLight lamp(Vec3(4.5f, 1.5f, 4.5f), 5, Vec3(1, 1, 1));
  render.getScene().addLight(&lamp);
  render.setLightBlocker([&](const Vec3 &a, const Vec3 &b) { return isBlocked(world, a, b); });
  render.drawFrame();
  const auto lightAt = [&](float x) { return int(seenAt(render, above, Vec3(x, 1, 4.5f)).light); };
  check("đuốc: gần sáng, xa tối dần",
        lightAt(4) > lightAt(2.5f) && lightAt(2.5f) > lightAt(1) && lightAt(1) > 5);
  check("đuốc: ánh sáng không xuyên tường", lightAt(7.5f) <= 6 && lightAt(5.5f) > 60);
  render.getScene().removeLight(&lamp);
  render.drawFrame();
  check("đuốc: tắt đi thì tối lại", lightAt(4) <= 6);

  Model ball(Vec3(0, 0, 0), std::make_shared<Mesh>(Mesh::createSphere(1)));
  ball.color = {100, 0, 0};
  const Pixels dull = draw({&ball});
  ball.gloss = 0.8f;
  const Pixels shiny = draw({&ball});
  int highlights = 0;
  for (size_t i = 0; i < dull.size(); i++)
    highlights += shiny[i].g > 100 && dull[i].g == 0;
  check("mặt bóng có một đốm loáng nhỏ", highlights > 3 && highlights < 200);

  ball.gloss = 0;
  render = Render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  render.getScene().addModel(&ball);
  render.setBackground({10, 200, 30});
  render.setFog(1, 3);
  render.drawFrame();
  const bool faded = center(render.getFrameBuffer().getPixels()).color() == Color{10, 200, 30};
  render.setFog(50, 60);
  render.drawFrame();
  check("sương mù: vật ở xa tan vào màu trời, vật gần thì không",
        faded && center(render.getFrameBuffer().getPixels()).g == 0);
}

static void testBody() {
  TestWorld world(12, 8, 12);
  for (int x = 0; x < 12; x++)
    for (int z = 0; z < 12; z++)
      world.setBlock(x, 0, z, STONE);
  for (int z = 0; z < 12; z++)
    for (int y = 1; y < 4; y++)
      world.setBlock(8, y, z, STONE); // tường
  const auto blocks = [&](const Box &area, std::vector<Box> &out) { world.collectBoxes(area, out); };
  const auto run = [&](Body &body, int steps, float gravity) {
    for (int i = 0; i < steps; i++) {
      body.velocity.y -= gravity / 60;
      moveBody(body, blocks, 1.0f / 60);
    }
  };

  Body body;
  body.position = Vec3(4.5f, 5, 4.5f);
  run(body, 120, 28);
  check("rơi xuống và đứng trên mặt đất",
        body.onGround && std::abs(body.position.y - 1) < 0.01f);

  body.position = Vec3(4.5f, 7, 4.5f);
  body.velocity = Vec3(0, -5000, 0);
  moveBody(body, blocks, 1.0f / 60);
  check("rơi cực nhanh cũng không lọt qua sàn", body.onGround && body.position.y >= 1);

  body.position = Vec3(6, 1.01f, 3);
  for (int i = 0; i < 60; i++) {
    body.velocity = Vec3(4, -1, 4);
    moveBody(body, blocks, 1.0f / 60);
  }
  check("đi chéo vào tường thì trượt dọc tường",
        std::abs(body.position.x - 7.7f) < 0.01f && body.position.z > 6.9f);

  body.position = Vec3(4.5f, 1.01f, 4.5f);
  const auto onlyPillar = [](const Box &, std::vector<Box> &out) {
    out.push_back({Vec3(5.5f, 1, 4), Vec3(6.5f, 4, 5)});
  };
  for (int i = 0; i < 60; i++) {
    body.velocity = Vec3(4, 0, 0);
    moveBody(body, onlyPillar, 1.0f / 60);
  }
  check("game không có khối vẫn va chạm được", std::abs(body.position.x - 5.2f) < 0.01f);

  // đi lung tung trong mê cung khối ngẫu nhiên: không lúc nào được lấn vào khối
  uint32_t seed = 12345;
  const auto random = [&] {
    seed = seed * 1103515245 + 12345;
    return (seed >> 16 & 32767) / 32767.0f;
  };
  for (int i = 0; i < 260; i++)
    world.setBlock(int(random() * 12), 1 + int(random() * 7), int(random() * 12), STONE);
  world.setBlock(4, 1, 4, AIR), world.setBlock(4, 2, 4, AIR);
  body = Body();
  body.position = Vec3(4.5f, 1.01f, 4.5f);
  bool clean = true;
  for (int i = 0; i < 20000 && clean; i++) {
    if (i % 25 == 0)
      body.velocity = Vec3(random() * 24 - 12, random() * 24 - 12, random() * 24 - 12);
    moveBody(body, blocks, 1.0f / 60);
    const Box box = body.box();
    for (int x = int(box.min.x); x <= int(box.max.x); x++)
      for (int y = int(box.min.y); y <= int(box.max.y); y++)
        for (int z = int(box.min.z); z <= int(box.max.z); z++)
          clean = clean && (box.min.x < 0 || box.min.y < 0 || box.min.z < 0 ||
                            world.getBlock(x, y, z) == AIR);
    if (box.min.x < 0 || box.min.z < 0 || box.max.x > 12 || box.max.z > 12 || box.min.y < 0)
      body.position = Vec3(4.5f, 1.01f, 4.5f);
  }
  check("20.000 bước lung tung không lần nào lấn vào khối", clean);
}

static float lengthOf(const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); }

static bool near(float value, float expected, float error) {
  return std::abs(value - expected) <= error;
}

static void testPhysics() {
  const float dt = 1.0f / 60;
  const auto run = [&](PhysicsWorld &world, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60 + 0.5f); i++)
      world.step(dt);
  };
  BodySettings fixed;
  fixed.motion = Motion::FIXED;
  const auto addFloor = [&](PhysicsWorld &world) {
    return world.add(Shape::box(Vec3(100, 1, 100)), Vec3(0, -0.5f, 0), {}, fixed);
  };

  {
    PhysicsWorld world;
    const BodyId ball = world.add(Shape::sphere(0.5f), Vec3(0, 50, 0));
    run(world, 2);
    // h = g t^2 / 2 = 19.62, v = g t = 19.62
    check("vật lý: rơi tự do đúng công thức", near(world.getPosition(ball).y, 50 - 19.62f, 0.2f) &&
                                                  near(world.getVelocity(ball).y, -19.62f, 0.05f));
  }
  {
    PhysicsWorld world(Vec3(0, 0, 0));
    BodySettings elastic;
    elastic.bounce = 1;
    elastic.friction = 0;
    elastic.mass = 2;
    const BodyId a = world.add(Shape::sphere(0.5f), Vec3(-3, 0, 0), {}, elastic);
    const BodyId b = world.add(Shape::sphere(0.5f), Vec3(0, 0, 0), {}, elastic);
    world.setVelocity(a, Vec3(4, 0, 0));
    run(world, 1.5f);
    const float momentum = world.getVelocity(a).x + world.getVelocity(b).x;
    check("vật lý: bi-a, bi đứng yên nhận hết tốc độ, tổng động lượng giữ nguyên",
          near(world.getVelocity(a).x, 0, 0.05f) && near(world.getVelocity(b).x, 4, 0.05f) &&
              near(momentum, 4, 0.01f));
  }
  {
    PhysicsWorld world;
    addFloor(world);
    BodySettings bouncy;
    bouncy.bounce = 0.7f;
    const BodyId ball = world.add(Shape::sphere(0.25f), Vec3(0, 4.25f, 0), {}, bouncy);
    const BodyId dead = world.add(Shape::sphere(0.25f), Vec3(5, 4.25f, 0));
    float top = 0;
    bool touched = false, reported = false;
    for (int i = 0; i < 100; i++) {
      world.step(dt);
      for (const auto &contact : world.getContacts())
        reported = reported || near(contact.speed, 8.8f, 0.6f); // căn(2 g h)
      touched = touched || world.getVelocity(ball).y > 1;
      if (touched)
        top = (std::max)(top, world.getPosition(ball).y - 0.25f);
    }
    // nảy lại còn 0.7 tốc độ, tức 0.49 độ cao
    check("vật lý: độ nảy đúng công thức", near(top, 4 * 0.49f, 0.25f));
    run(world, 1);
    check("vật lý: không có độ nảy thì nằm im trên sàn",
          near(world.getPosition(dead).y, 0.25f, 0.03f) && lengthOf(world.getVelocity(dead)) < 0.05f);
    check("vật lý: báo được cú va và tốc độ va", reported);
  }
  {
    PhysicsWorld world;
    addFloor(world);
    std::vector<BodyId> tower;
    for (int i = 0; i < 10; i++)
      tower.push_back(world.add(Shape::box(Vec3(1, 1, 1)), Vec3(0, 0.5f + i, 0)));
    run(world, 5);
    const Vec3 top = world.getPosition(tower.back());
    check("vật lý: chồng 10 hộp đứng vững", near(top.y, 9.5f, 0.15f) && near(top.x, 0, 0.1f));
    check("vật lý: đứng yên rồi thì ngủ, không tốn sức tính", world.getAwakeCount() == 0);
    world.push(tower[5], Vec3(0, 0, 20000));
    run(world, 3);
    // hộp giữa văng ra, phần trên rơi xuống đúng một bậc
    check("vật lý: đẩy văng hộp giữa thì phần trên sụp xuống",
          world.getPosition(tower.back()).y < 9 && world.getPosition(tower[5]).z > 10);
  }
  {
    // cùng một dốc 30 độ: trơn thì trượt, nhám thì đứng, bóng thì lăn
    PhysicsWorld world;
    const float angle = 0.5236f;
    const Quat tilt = Quat::around(Vec3(0, 0, 1), -angle);
    world.add(Shape::box(Vec3(60, 1, 60)), Vec3(0, 0, 0), tilt, fixed);
    BodySettings ice, rough;
    ice.friction = 0;
    rough.friction = 1;
    const auto above = [&](float z, float half) {
      return tilt.rotate(Vec3(0, 0.5f + half + 0.01f, 0)) + Vec3(0, 0, z);
    };
    const BodyId slider = world.add(Shape::box(Vec3(1, 1, 1)), above(0, 0.5f), tilt, ice);
    const BodyId stuck = world.add(Shape::box(Vec3(1, 1, 1)), above(5, 0.5f), tilt, rough);
    const BodyId roller = world.add(Shape::sphere(0.5f), above(-5, 0.5f), {}, rough);
    run(world, 2);
    // trượt không ma sát: v = g sin(30) t = 9.81, lăn không trượt chậm hơn: 5/7 số đó
    const float slide = lengthOf(world.getVelocity(slider)), roll = lengthOf(world.getVelocity(roller));
    check("vật lý: dốc trơn thì trượt đúng công thức", slide > 5 && slide < 10.5f);
    check("vật lý: dốc nhám thì đứng yên, bóng thì lăn",
          lengthOf(world.getVelocity(stuck)) < 0.05f && roll > 5.5f && roll < 8);
  }
  {
    PhysicsWorld world;
    BodySettings heavy;
    heavy.mass = 5;
    const BodyId bob = world.add(Shape::sphere(0.2f), Vec3(2, 5, 0), {}, heavy);
    world.addBallJoint(NO_BODY, bob, Vec3(0, 5, 0));
    const BodyId door = world.add(Shape::box(Vec3(2, 2, 0.1f)), Vec3(10, 1, 0), {}, heavy);
    world.addHinge(NO_BODY, door, Vec3(9, 1, 0), Vec3(0, 1, 0));
    world.push(door, Vec3(0, 0, 10), Vec3(11, 1, 0));
    bool constant = true;
    float lowest = 5, opened = 0;
    for (int i = 0; i < 90; i++) {
      world.step(dt);
      const Vec3 p = world.getPosition(bob), d = world.getPosition(door) - Vec3(9, 1, 0);
      constant = constant && near(lengthOf(p - Vec3(0, 5, 0)), 2, 0.05f) &&
                 near(lengthOf(d), 1, 0.05f) && near(d.y, 0, 0.02f);
      lowest = (std::min)(lowest, p.y);
      opened = (std::max)(opened, std::abs(d.z));
    }
    check("vật lý: quả lắc và cánh cửa giữ đúng khớp", constant && lowest < 3.1f && opened > 0.5f);
    world.remove(bob);
    world.remove(door);
    run(world, 0.2f);
    check("vật lý: gỡ vật đang có khớp nối không sập", world.getAwakeCount() == 0);
  }
  {
    PhysicsWorld world;
    const BodyId floor = addFloor(world);
    const BodyId box = world.add(Shape::box(Vec3(1, 1, 1)), Vec3(5, 0.5f, 0));
    const auto hit = world.castRay(Vec3(0, 0.5f, 0), Vec3(1, 0, 0), 20);
    const auto below = world.castRay(Vec3(0, 3, 0), Vec3(0, -1, 0), 20);
    check("vật lý: tia trúng đúng vật, đúng chỗ, đúng hướng mặt",
          hit && hit->body == box && near(hit->distance, 4.5f, 0.01f) &&
              near(hit->normal.x, -1, 0.01f) && below && below->body == floor &&
              !world.castRay(Vec3(0, 0.5f, 0), Vec3(1, 0, 0), 20, box));

    Model model;
    const Quat turn = Quat::around(Vec3(0, 1, 0), 1.5707963f);
    const BodyId turned = world.add(Shape::box(Vec3(1, 1, 1)), Vec3(0, 9, 0), turn);
    world.attach(turned, model);
    const Vec4 corner = model.getWorldMatrix() * Vec4(1, 0, 0, 1);
    check("vật lý: model nằm và xoay đúng theo vật",
          near(corner.x, 0, 0.001f) && near(corner.y, 9, 0.001f) && near(corner.z, -1, 0.001f));
  }
}

static void testCharacter() {
  const float dt = 1.0f / 60;
  BodySettings fixed;
  fixed.motion = Motion::FIXED;
  PhysicsWorld world;
  world.add(Shape::box(Vec3(100, 1, 100)), Vec3(0, -0.5f, 0), {}, fixed);
  const auto ramp = [&](float z, float angle) { // chân dốc ở x = 3
    const Quat tilt = Quat::around(Vec3(0, 0, 1), angle);
    world.add(Shape::box(Vec3(12, 1, 3)), Vec3(3, 0, z) + tilt.rotate(Vec3(6, -0.5f, 0)), tilt, fixed);
  };
  ramp(0, 0.52f);  // 30 độ
  ramp(10, 1.13f); // 65 độ
  world.add(Shape::box(Vec3(4, 0.3f, 3)), Vec3(5, 0.15f, 20), {}, fixed);
  world.add(Shape::box(Vec3(4, 0.8f, 3)), Vec3(5, 0.4f, 30), {}, fixed);
  const auto walk = [&](float z, float seconds) {
    Character person(world, Vec3(0, 0.05f, z));
    for (int i = 0; i < seconds * 60; i++) {
      person.move(Vec3(4, 0, 0), 0, dt);
      world.step(dt);
    }
    return person.getPosition();
  };
  check("nhân vật: leo được dốc 30 độ", walk(0, 2).y > 1.5f);
  check("nhân vật: không leo nổi dốc 65 độ", walk(10, 2).y < 0.8f);
  check("nhân vật: tự bước lên bậc thấp", near(walk(20, 1.2f).y, 0.3f, 0.06f));
  const Vec3 blocked = walk(30, 1.2f);
  check("nhân vật: bậc cao thì bị chặn", blocked.y < 0.1f && near(blocked.x, 2.7f, 0.06f));

  Character person(world, Vec3(-10, 0.05f, 0));
  for (int i = 0; i < 20; i++)
    person.move(Vec3(), 0, dt), world.step(dt);
  const bool standing = person.isOnGround();
  float top = 0;
  for (int i = 0; i < 80; i++) {
    person.move(Vec3(), i == 0 ? 5.0f : 0, dt);
    world.step(dt);
    top = (std::max)(top, person.getPosition().y);
  }
  check("nhân vật: nhảy đúng độ cao rồi đáp xuống", // v^2 / 2g = 1.27
        standing && near(top, 1.27f, 0.12f) && person.isOnGround());

  BodySettings light;
  light.mass = 10;
  const BodyId crate = world.add(Shape::box(Vec3(0.8f, 0.8f, 0.8f)), Vec3(-8, 0.4f, 0), {}, light);
  for (int i = 0; i < 90; i++)
    person.move(Vec3(3, 0, 0), 0, dt), world.step(dt);
  check("nhân vật: đẩy được thùng nhẹ", world.getPosition(crate).x > -7);
  const auto eye = person.getPosition() + Vec3(0, 1.6f, 0);
  const auto self = world.castRay(eye - Vec3(5, 0, 0), Vec3(1, 0, 0), 5);
  check("nhân vật: tia bắn trúng người, trừ khi bỏ qua chính mình",
        self && self->body == person.getBody() &&
            !world.castRay(eye - Vec3(5, 0, 0), Vec3(1, 0, 0), 5, person.getBody()));
}

static void testCamera() {
  // khung hình (ma trận) và phần lần ngược tia (ba trục) phải nói cùng một thứ, kể cả khi nghiêng
  bool agree = true;
  for (int i = 0; i < 50; i++) {
    Camera c(Vec3(1, 2, 3), i * 0.37f, (i % 9 - 4) * 0.3f);
    c.roll = (i % 5 - 2) * 0.4f;
    const Mat4 view = c.getViewMatrix();
    const Vec3 rows[3] = {c.getRight(), c.getUp(), c.getForward() * -1};
    for (int k = 0; k < 3; k++)
      agree = agree && near(view.m[k][0], rows[k].x, 0.0001f) &&
              near(view.m[k][1], rows[k].y, 0.0001f) && near(view.m[k][2], rows[k].z, 0.0001f);
  }
  check("camera: nghiêng đầu mà các trục vẫn khớp nhau", agree);

  // cùng một giây, chia 30 bước hay 120 bước phải ra cùng một chỗ
  const auto chase = [](int steps) {
    CameraRig rig;
    Camera c;
    rig.distance = 5;
    rig.followTime = 0.3f;
    rig.update(c, Vec3(0, 0, 0), 0);
    for (int i = 0; i < steps / 4; i++)
      rig.update(c, Vec3(10, 0, 0), 1.0f / steps);
    return c.pos;
  };
  const Vec3 slow = chase(32), fast = chase(128);
  check("camera: máy nhanh hay chậm thì bám theo vẫn như nhau", near(slow.x, fast.x, 0.01f));
  check("camera: bám theo có độ trễ", slow.x > 2 && slow.x < 9);

  CameraRig rig;
  Camera c;
  rig.distance = 6;
  rig.yaw = 0.8f;
  rig.pitch = -0.3f;
  rig.update(c, Vec3(3, 1, 2), 0.016f);
  const Vec3 toTarget = Vec3(3, 1, 2) - c.pos;
  check("camera: góc thứ ba đứng đúng khoảng cách, mục tiêu ở giữa hình",
        near(lengthOf(toTarget), 6, 0.01f) &&
            near(Vec3::multi(toTarget.normalize(), c.getForward()), 1, 0.0001f));
  rig.lookAt(c.pos, Vec3(-4, 5, 9));
  c.yaw = rig.yaw, c.pitch = rig.pitch;
  check("camera: lookAt nhìn đúng điểm",
        near(Vec3::multi((Vec3(-4, 5, 9) - c.pos).normalize(), c.getForward()), 1, 0.0001f));

  // phóng to gấp đôi: vật trên màn hình to đúng gấp đôi
  rig.zoom = 2;
  const float before = std::tan(c.fovY / 2);
  for (int i = 0; i < 120; i++)
    rig.update(c, Vec3(), 1.0f / 60);
  check("camera: phóng to đúng tỉ lệ", near(before / std::tan(c.fovY / 2), 2, 0.01f));

  CameraRig fresh;
  fresh.turn(0.5f, 0.2f);
  check("camera: xoay được ngay cả trước lần cập nhật đầu tiên",
        near(fresh.yaw, 0.5f, 0.0001f) && near(fresh.pitch, 0.2f, 0.0001f));

  rig.turn(0, 99);
  check("camera: ngước lên không bị lộn ngược", rig.pitch <= rig.maxPitch);

  rig = CameraRig();
  rig.shake(0.9f);
  float most = 0, last = 1;
  for (int i = 0; i < 60; i++) {
    rig.update(c, Vec3(), 1.0f / 60);
    last = std::abs(c.yaw) + std::abs(c.pitch) + std::abs(c.roll);
    most = (std::max)(most, last);
  }
  check("camera: rung rồi tắt hẳn", most > 0.02f && most < 0.25f && last == 0);
}

static void testCameraWalls() {
  // nhân vật đứng trong phòng kín 4 x 4, camera muốn lùi 8: xoay hướng nào cũng phải ở trong phòng
  PhysicsWorld world;
  BodySettings fixed;
  fixed.motion = Motion::FIXED;
  world.add(Shape::box(Vec3(6, 1, 6)), Vec3(0, -0.5f, 0), {}, fixed);
  world.add(Shape::box(Vec3(6, 1, 6)), Vec3(0, 3.5f, 0), {}, fixed);
  for (float side : {-2.5f, 2.5f}) {
    world.add(Shape::box(Vec3(1, 5, 6)), Vec3(side, 1.5f, 0), {}, fixed);
    world.add(Shape::box(Vec3(6, 5, 1)), Vec3(0, 1.5f, side), {}, fixed);
  }
  const BodyId ball = world.add(Shape::sphere(0.3f), Vec3(0, 1.6f, 1.2f));
  const auto wall = world.castSphere(Vec3(0, 1.6f, 0), Vec3(0, 0, 1), 0.2f, 8, NO_BODY, true);
  const auto anything = world.castSphere(Vec3(0, 1.6f, 0), Vec3(0, 0, 1), 0.2f, 8);
  check("vật lý: cầu bay trúng tường đúng chỗ, bỏ qua được đồ vật",
        wall && near(wall->distance, 1.8f, 0.01f) && anything && anything->body == ball &&
            near(anything->distance, 0.7f, 0.01f));

  CameraRig rig;
  Camera c;
  rig.distance = 8;
  rig.shoulder = Vec3(0.6f, 0.3f, 0);
  const FreePath freePath = [&](const Vec3 &from, const Vec3 &direction, float distance) {
    const auto hit = world.castSphere(from, direction, 0.2f, distance, NO_BODY, true);
    return hit ? hit->distance : distance;
  };
  bool inside = true;
  for (int i = 0; i < 600; i++) {
    rig.yaw = i * 0.05f;
    rig.pitch = std::sin(i * 0.031f) * 1.3f;
    const Vec3 feet(1.6f * std::sin(i * 0.02f), 0, 1.6f * std::cos(i * 0.017f));
    rig.update(c, feet + Vec3(0, 1.6f, 0), 1.0f / 60, freePath);
    // 0.15 là khoảng cách từ mắt tới góc của mặt cắt gần, gần tường hơn là nhìn xuyên
    inside = inside && std::abs(c.pos.x) < 1.85f && std::abs(c.pos.z) < 1.85f &&
             c.pos.y > 0.15f && c.pos.y < 2.85f;
  }
  check("camera: không bao giờ chui vào tường", inside);
}

static void testParallel() {
  bool once = true;
  for (int round = 0; round < 300; round++) {
    const int count = round * 7 % 500;
    std::vector<std::atomic<int>> done(count);
    parallelFor(count, [&](int first, int last) {
      for (int i = first; i < last; i++) {
        done[i]++;
        if (i % 50 == 0) // gọi lồng nhau không được treo
          parallelFor(3, [&](int a, int b) { done[i] += (b - a) * 10; });
      }
    });
    for (int i = 0; i < count; i++)
      once = once && done[i] == (i % 50 == 0 ? 31 : 1);
  }
  check("nhiều nhân: việc nào cũng làm đúng một lần", once);
}

// Phòng tối hình vuông cạnh 10, camera đặt được ở bất kỳ đâu, chỉ có đèn do bài thử thêm vào
struct DarkRoom {
  Render render{SIZE * 2, SIZE * 2};
  Camera eye{Vec3(), 0, 0, 0.1f, 100, 1, 1.4f};
  std::deque<Model> models;

  DarkRoom() {
    render.disableShadows();
    render.getShader().getDistantLight().setIntensity(0);
    render.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(0.02f, 0.02f, 0.02f)));
    render.getScene().set_camera(&eye);
    for (const Vec3 &side : {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0),
                             Vec3(0, 0, 1), Vec3(0, 0, -1)})
      add(Vec3(side.x ? 1 : 12, side.y ? 1 : 12, side.z ? 1 : 12), side * 5.5f);
  }

  Model &add(const Vec3 &size, const Vec3 &at) {
    Model &m = models.emplace_back(at, std::make_shared<Mesh>(Mesh::createBox(size)));
    render.getScene().addModel(&m);
    return m;
  }

  int brightness(const Vec3 &from, const Vec3 &at) {
    CameraRig rig;
    rig.lookAt(from, at);
    eye.pos = from;
    eye.yaw = rig.yaw;
    eye.pitch = rig.pitch;
    render.drawFrame();
    return seenAt(render, eye, at).light;
  }
};

static void testSpot() {
  DarkRoom room;
  SpotLight spot(Vec3(0, 0, 0), Vec3(0, 0, -1), 0.4f, 12, Vec3(1, 1, 1), 1, 0.2f);
  room.render.getScene().addLight(&spot);
  const Vec3 eye(0, 0, 3);
  const int middle = room.brightness(eye, Vec3(0, 0, -5));
  const int inside = room.brightness(eye, Vec3(1.3f, 0, -5)); // 14 độ, nón rộng 23 độ
  const int outside = room.brightness(eye, Vec3(2.6f, 0, -5)); // 27 độ
  check("đèn nón: trong nón sáng, ngoài nón tối", middle > 100 && inside > 80 && outside < 10);
  spot.setAim(Vec3(1, 0, 0));
  check("đèn nón: quay đèn thì vệt sáng đi theo", room.brightness(eye, Vec3(0, 0, -5)) < 10);
}

static void testLampShadow() {
  DarkRoom room;
  PointLight lamp(Vec3(0, 0, 0), 12, Vec3(1, 1, 1));
  room.render.getScene().addLight(&lamp);

  // phòng trống: bật bóng hay không cũng phải sáng y như nhau, không lốm đốm
  int speckles = 0;
  for (int i = 0; i < 24; i++) {
    room.eye.pos = Vec3(1, 0.5f, -0.7f);
    room.eye.yaw = i * 0.7f;
    room.eye.pitch = std::sin(i * 1.3f) * 1.2f;
    lamp.setShadows(false);
    room.render.drawFrame();
    const Pixels open = room.render.getFrameBuffer().getPixels();
    lamp.setShadows(true);
    room.render.drawFrame();
    for (size_t k = 0; k < open.size(); k++)
      speckles += std::abs(open[k].light - room.render.getFrameBuffer().getPixels()[k].light) > 2;
  }
  check("bóng của đèn: phòng trống không bị lốm đốm hay hở góc", speckles <= 5); // trong 345.600 điểm

  // chắn lần lượt sáu hướng quanh đèn
  bool blocked = true, besideLit = true;
  Model &shield = room.add(Vec3(1, 1, 1), Vec3(0, 0, -2));
  for (const Vec3 &side : {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0),
                           Vec3(0, 0, 1), Vec3(0, 0, -1)}) {
    shield.position = side * 2;
    const Vec3 beside(side.y ? 3.5f : 0, side.x || side.z ? 3.5f : 0, 0);
    const Vec3 eye = side * 1.2f + beside;
    blocked = blocked && room.brightness(eye, side * 5) < 10;
    besideLit = besideLit && room.brightness(eye, side * 5 + beside) > 60;
  }
  check("bóng của đèn: vật chắn ở cả sáu hướng đều đổ bóng", blocked && besideLit);
}

static void testBounce() {
  // sàn trắng, tường đỏ có nắng chiếu thẳng, chân tường nằm trong bóng của một mái che
  Render render(SIZE * 2, SIZE * 2);
  Camera eye(Vec3(-3, 3, 0), -1.5708f, -0.6f, 0.1f, 100, 1, 1.2f);
  render.getScene().set_camera(&eye);
  render.getShader().getDistantLight().setDir(Vec3(-1, 0.25f, 0));
  render.getShader().setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(0.1f, 0.1f, 0.1f)));
  Model floor(Vec3(0, -0.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(30, 1, 30))));
  Model wall(Vec3(3, 2.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 5, 12))));
  Model fence(Vec3(-6, 0.8f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1.6f, 30))));
  wall.color = {230, 30, 30};
  for (Model *model : {&floor, &wall, &fence})
    render.getScene().addModel(model);
  const auto redness = [&](float x) {
    const Pixel p = seenAt(render, eye, Vec3(x, 0, 0));
    // sàn trắng, nên phần đỏ dư ra là do tường hắt. Đo bằng lượng ánh sáng thật, vì chỗ tối thì màn
    // hình phóng đại chênh lệch lên.
    return (LightMath::linearOf(p.color()).x - LightMath::linearOf(p.color()).y) * 255;
  };
  render.setBounce(0);
  render.drawFrame();
  const float off = redness(2);
  render.setBounce(1);
  for (int i = 0; i < 40; i++)
    render.drawFrame();
  const float close = redness(2), away = redness(-1.5f);
  check("ánh sáng hắt: sàn cạnh tường đỏ thì ửng đỏ, càng xa càng nhạt",
        off == 0 && close > 15 && away > 3 && away < close);

  // đứng yên thì không nhấp nháy, camera nhích đi cũng không đổi độ sáng đột ngột
  float jump = 0, last = redness(2);
  for (int i = 0; i < 60; i++) {
    eye.pos.z = i * 0.02f;
    render.drawFrame();
    const float now = redness(2);
    jump = (std::max)(jump, std::abs(now - last));
    last = now;
  }
  check("ánh sáng hắt: camera đi không bị nhấp nháy", jump <= 4);
}

// Cảnh lộn xộn: vẽ chung mọi vật, so với vẽ bằng cách tắt việc bỏ vật ngoài tầm nhìn.
// Bỏ nhầm một vật là hình khác ngay.
static void testCulling() {
  std::deque<Model> models;
  const auto box = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  const auto ball = std::make_shared<Mesh>(Mesh::createSphere(0.6f, 12));
  // cùng những vật đó nhưng gộp thành một lưới khổng lồ: luôn được coi là nằm trong tầm nhìn
  auto all = std::make_shared<Mesh>();
  for (int i = 0; i < 260; i++) {
    Model &m = models.emplace_back(
        Vec3(i * 37 % 41 - 20.0f, i * 17 % 13 - 6.0f, i * 29 % 43 - 21.0f), i % 3 ? box : ball);
    m.rotation = Vec3(i * 0.7f, i * 0.3f, 0);
    m.scale = Vec3(1, 0.5f + i % 5 * 0.6f, 1);
    m.color = {static_cast<uint8_t>(i * 13), static_cast<uint8_t>(i * 7), static_cast<uint8_t>(i * 29)};
  }
  for (Model &m : models) {
    const Mat4 world = m.getWorldMatrix();
    const uint32_t first = static_cast<uint32_t>(all->vertices.size());
    for (const Vertex &v : m.mesh->vertices) {
      const Vec4 p = world * Vec4(v.positon.x, v.positon.y, v.positon.z, 1);
      all->vertices.emplace_back(Vec3(p.x, p.y, p.z), Vec3());
    }
    for (uint32_t index : m.mesh->indices)
      all->indices.push_back(first + index);
    all->triangleColors.insert(all->triangleColors.end(), m.mesh->indices.size() / 3, m.color);
  }
  ball->smooth = false;
  Model merged(Vec3(0, 0, 0), all);

  Render apart(96, 64), together(96, 64);
  Camera eye(Vec3(), 0, 0, 0.1f, 60, 1.5f, 1.0f);
  for (Render *render : {&apart, &together}) {
    render->getScene().set_camera(&eye);
    render->getShader().getDistantLight().setDir(Vec3(0.4f, 0.8f, 0.3f));
    render->setShadows(512, 16);
  }
  for (Model &m : models)
    apart.getScene().addModel(&m);
  together.getScene().addModel(&merged);
  int different = 0;
  for (int i = 0; i < 60; i++) {
    eye.pos = Vec3(std::sin(i * 0.9f) * 12, std::sin(i * 0.4f) * 5, std::cos(i * 0.7f) * 12);
    eye.yaw = i * 0.61f;
    eye.pitch = std::sin(i * 1.1f);
    apart.drawFrame();
    together.drawFrame();
    const Pixels &a = apart.getFrameBuffer().getPixels(), &b = together.getFrameBuffer().getPixels();
    for (size_t k = 0; k < a.size(); k++)
      different += std::abs(a[k].light - b[k].light) > 3;
  }
  // tọa độ tính theo hai đường khác nhau nên vài điểm ở mép lệch là bình thường
  check("bỏ vật ngoài tầm nhìn: không bỏ nhầm vật nào", different < 60 * 96 * 64 / 1000);
}

static void testWorldModels() {
  TestWorld world(40, 20, 40);
  uint32_t seed = 7;
  const auto random = [&](int limit) {
    seed = seed * 1103515245 + 12345;
    return static_cast<int>((seed >> 16 & 32767) % limit);
  };
  for (int i = 0; i < 6000; i++)
    world.setBlock(random(40), random(20), random(40), static_cast<BlockId>(1 + random(3)));

  Camera eye(Vec3(20, 24, 60), 0, -0.4f, 0.1f, 200, 1, 1.0f);
  const auto picture = [&](Scene &source) {
    Render render(SIZE, SIZE);
    render.disableShadows();
    render.getScene().set_camera(&eye);
    for (Model *model : source.get_models())
      render.getScene().addModel(model);
    Pixels all;
    for (int i = 0; i < 6; i++) {
      eye.pos = Vec3(20 + std::sin(i * 1.05f) * 40, 24, 20 + std::cos(i * 1.05f) * 40);
      eye.yaw = i * 1.05f;
      render.drawFrame();
      const Pixels &p = render.getFrameBuffer().getPixels();
      all.insert(all.end(), p.begin(), p.end());
    }
    return all;
  };
  const auto whole = [&] {
    Model model(Vec3(0, 0, 0), std::make_shared<Mesh>(buildWorldMesh(world)));
    Scene scene;
    scene.addModel(&model);
    return picture(scene);
  };
  WorldModels chunks(world);
  Scene scene;
  chunks.addTo(scene);
  const bool sameAtFirst = picture(scene) == whole();
  for (int i = 0; i < 400; i++) { // đập và đặt lung tung, gồm cả khối ở mép các mảnh
    const int x = i % 3 ? random(40) : 15 + random(2), y = random(20), z = random(40);
    world.setBlock(x, y, z, static_cast<BlockId>(random(4)));
    chunks.rebuildAround(x, y, z);
  }
  check("chia mảnh: hình giống hệt dựng cả thế giới một lần", sameAtFirst);
  check("chia mảnh: đập và đặt 400 khối vẫn giống hệt", picture(scene) == whole());
}

static void testResize() {
  Model cube(Vec3(0, 0, 0), cubeMesh());
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  render.getScene().addModel(&cube);
  render.drawFrame();
  const Pixels before = render.getFrameBuffer().getPixels();
  for (int size : {160, 24, 97}) {
    render.resize(size, size);
    render.drawFrame();
  }
  const bool scaled = render.getFrameBuffer().getPixels().size() == 97 * 97 &&
                      render.getFrameBuffer().at(48, 48).light > 0;
  render.resize(SIZE, SIZE);
  render.drawFrame();
  check("đổi độ phân giải qua lại, hình vẫn đúng",
        scaled && render.getFrameBuffer().getPixels() == before);
}

static void testBigFloor() {
  // đứng giữa một tấm sàn lớn, nhìn chếch xuống: quay hướng nào cũng phải thấy sàn
  Model floor(Vec3(0, 0, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(60, 1, 60))));
  Render render(SIZE, SIZE);
  Camera eye(Vec3(3, 2, 14), 0, -0.6f, 0.1f, 100, 1, 3.14159f / 3);
  render.getScene().set_camera(&eye);
  render.getScene().addModel(&floor);
  bool always = true;
  for (int i = 0; i < 72; i++) {
    eye.yaw = i * 3.14159f / 36;
    render.drawFrame();
    always = always && center(render.getFrameBuffer().getPixels()).light > 0;
  }
  check("sàn lớn không biến mất khi quay đầu", always);
}

static void testLines() {
  Model cube(Vec3(0, 0, 0), cubeMesh());
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  render.getScene().addModel(&cube);
  const auto whitePixels = [&](const Vec3 &at) {
    render.setLines(boxLines(at - Vec3(0.3f, 0.3f, 0.3f), at + Vec3(0.3f, 0.3f, 0.3f), {1, 2, 3}));
    render.drawFrame();
    int count = 0;
    for (const Pixel &pixel : render.getFrameBuffer().getPixels())
      count += pixel.color() == Color{1, 2, 3};
    return count;
  };
  check("đường viền thấy được, bị vật phía trước che thì mất",
        whitePixels(Vec3(0, 0, 1)) > 40 && whitePixels(Vec3(0, 0, -1.2f)) == 0);
  check("đường viền ở sau lưng thì không vẽ", whitePixels(Vec3(0, 0, 9)) == 0);
}

static void testDay() {
  Render render(SIZE, SIZE);
  const auto brightness = [&](float hour) {
    setTimeOfDay(render, hour);
    const Vec3 light = render.getShader().getDistantLight().getRadiance(Vec3());
    return light.x + light.y + light.z;
  };
  check("trưa sáng hơn chiều, chiều sáng hơn đêm",
        brightness(12) > brightness(17.5f) && brightness(17.5f) > brightness(0));

  float jump = 0, turn = 0;
  Vec3 before = (brightness(0), render.getShader().getDistantLight().getDir());
  for (int minute = 1; minute <= 24 * 60; minute++) {
    const float last = brightness((minute - 1) / 60.0f), now = brightness(minute / 60.0f);
    jump = (std::max)(jump, std::abs(now - last));
    const Vec3 direction = render.getShader().getDistantLight().getDir();
    const Vec3 change = direction - before;
    // hướng đèn được phép nhảy, nhưng chỉ khi đèn gần như tắt
    turn = (std::max)(turn, std::sqrt(Vec3::multi(change, change)) * (std::min)(last, now));
    before = direction;
  }
  check("cả ngày đêm chuyển dần, không giật", jump < 0.03f && turn < 0.06f);
}

static void testInput() {
  Input input;
  input.setKey(Key::W, true);
  input.setKey(Key::D, true);
  check("giữ được nhiều phím cùng lúc", input.isDown(Key::W) && input.isDown(Key::D));

  const bool first = input.wasPressed(Key::W);
  input.endStep();
  input.setKey(Key::W, true); // Windows gửi lặp lại khi giữ
  check("giữ phím chỉ tính một lần bấm",
        first && !input.wasPressed(Key::W) && input.isDown(Key::W));

  input.setKey(Key::Space, true);
  input.setKey(Key::Space, false);
  check("bấm-nhả thật nhanh vẫn không bị sót",
        input.wasPressed(Key::Space) && input.isDown(Key::Space));

  input.moveMouse(3, -2);
  input.moveMouse(4, 1);
  const bool summed = input.getMouseX() == 7 && input.getMouseY() == -1;
  input.endStep();
  check("chuột cộng dồn rồi về 0 sau mỗi bước", summed && input.getMouseX() == 0);

  input.releaseAll();
  check("mất cửa sổ thì nhả hết phím", !input.isDown(Key::W) && !input.isDown(Key::D));
}

static bool closeTo(const Vec3 &a, const Vec3 &b, float allowed) {
  const Vec3 d = a - b;
  return std::sqrt(Vec3::multi(d, d)) < allowed;
}

// Hai khúc xương chồng lên nhau, khớp ở độ cao 1. Đỉnh 0 dính khúc trên, đỉnh 1 dính đều cả hai.
static std::shared_ptr<ModelFile> bendingStick() {
  auto file = std::make_shared<ModelFile>();
  file->bones = {{"low", -1, {}}, {"high", 0, {Vec3(0, 1, 0)}}, {"tip", 1, {Vec3(0, 1, 0)}}};
  ModelFile::Part part;
  part.name = "stick";
  part.bone = 0;
  part.mesh = Mesh::createTriangle(Vec3(0, 2, 0), Vec3(0, 2, 0), Vec3(0, 0, 0));
  part.joints = {0, 1};
  float down[4][4] = {{1, 0, 0, 0}, {0, 1, 0, -1}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  float same[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  part.toJoint = {Mat4(same), Mat4(down)};
  part.glue = {{{1, 0, 0, 0}, {1, 0, 0, 0}}, {{0, 1, 0, 0}, {0.5f, 0.5f, 0, 0}},
               {{0, 0, 0, 0}, {1, 0, 0, 0}}};
  file->parts.push_back(part);
  const Vec3 z(0, 0, 1);
  using Kind = ModelFile::Track::Kind;
  const Quat bent = Quat::around(z, 1.5707963f);
  file->clips.push_back({"bend", 1, {{1, Kind::TURN, false, {0, 1}, {Quat{}, bent}}}});
  file->clips.push_back({"straight", 1, {{1, Kind::TURN, false, {0}, {Quat{}}}}});
  file->clips.push_back({"bent", 1, {{1, Kind::TURN, false, {0}, {bent}}}});
  file->clips.push_back({"slide", 1, {{0, Kind::MOVE, false, {0}, {Quat{5, 0, 0, 0}}}}});
  return file;
}

static void testAnimation() {
  const auto file = bendingStick();
  {
    AnimatedModel stick(file);
    const auto at = [&](int i) { return stick.getPart("stick").mesh->vertices[i].positon; };
    check("không có động tác thì lưới đứng nguyên", closeTo(at(0), Vec3(0, 2, 0), 1e-4f));
    stick.play("bend", 0, false);
    stick.update(0.5f);
    const float s = std::sqrt(0.5f);
    check("xương gập nửa chừng thì đỉnh theo đúng nửa góc", closeTo(at(0), Vec3(-s, 1 + s, 0), 1e-3f));
    stick.update(5);
    check("đỉnh đi theo xương đã gập", closeTo(at(0), Vec3(-1, 1, 0), 1e-3f));
    check("đỉnh dính hai xương thì nằm giữa", closeTo(at(1), Vec3(-0.5f, 1.5f, 0), 1e-3f));
    check("động tác không lặp thì dừng ở cuối", stick.isFinished());
    check("đầu xương con đi theo xương cha", closeTo(stick.getBonePosition("tip"), Vec3(-1, 1, 0), 1e-3f));
  }
  {
    AnimatedModel stick(file);
    const auto top = [&] { return stick.getPart("stick").mesh->vertices[0].positon; };
    stick.play("bend", 0, true);
    stick.update(1.5f);
    const float s = std::sqrt(0.5f);
    check("động tác lặp thì quay vòng", closeTo(top(), Vec3(-s, 1 + s, 0), 1e-3f) && !stick.isFinished());
  }
  {
    AnimatedModel stick(file);
    const auto top = [&] { return stick.getPart("stick").mesh->vertices[0].positon; };
    stick.play("straight", 0);
    stick.update(0.1f);
    stick.play("bent", 0.5f);
    float biggest = 0;
    Vec3 last = top();
    for (int i = 0; i < 40; i++) {
      if (i == 12) // đổi ý giữa chừng cũng không được giật
        stick.play("straight", 0.5f);
      stick.update(1 / 60.0f);
      const Vec3 d = top() - last;
      biggest = (std::max)(biggest, std::sqrt(Vec3::multi(d, d)));
      last = top();
    }
    check("đổi động tác không giật", biggest < 0.1f);
    stick.update(1);
    check("pha xong thì đúng động tác mới", closeTo(top(), Vec3(0, 2, 0), 1e-3f));
  }
  {
    AnimatedModel stick(file);
    const auto at = [&](int i) { return stick.getPart("stick").mesh->vertices[i].positon; };
    stick.play("slide", 0);
    stick.playOver("bent", "high");
    stick.update(0.3f);
    check("động tác đè chỉ đụng phần thân được chọn",
          closeTo(at(0), Vec3(4, 1, 0), 1e-3f) && closeTo(at(2), Vec3(5, 0, 0), 1e-3f));
    for (int i = 0; i < 60; i++)
      stick.update(1 / 60.0f);
    check("đè xong thì trả lại động tác toàn thân",
          !stick.isPlayingOver() && closeTo(at(0), Vec3(5, 2, 0), 1e-3f));
  }
}

static void testModelFile() {
  const auto file = loadModelFile(KNIGHT_FILE);
  bool ordered = true;
  for (size_t i = 0; i < file->bones.size(); i++)
    ordered = ordered && file->bones[i].parent < static_cast<int>(i);
  check("đọc đủ xương, mảnh, động tác từ file .glb",
        file->bones.size() == 57 && file->parts.size() == 15 && file->clips.size() == 76);
  check("xương cha luôn đứng trước xương con", ordered);

  // số đối chiếu tính riêng bằng một chương trình Python, không dùng mã của engine
  struct Expected {
    const char *clip;
    float time;
    const char *part;
    Vec3 first, mean;
  };
  const Expected expected[] = {
      {nullptr, 0.0f, "Knight_ArmRight", {-0.9348f, 1.021f, 0.0797f}, {-0.548f, 1.1152f, -0.0085f}},
      {"Walking_A", 0.4f, "Knight_ArmRight", {-0.4848f, 0.7381f, 0.045f}, {-0.4069f, 0.9489f, -0.1234f}},
      {"Walking_A", 0.4f, "1H_Sword", {-0.4677f, 0.7253f, -0.1521f}, {-0.5131f, 0.8064f, 0.0694f}},
      {"Walking_A", 0.4f, "Knight_LegLeft", {0.2462f, 0.1182f, -0.1237f}, {0.1685f, 0.2023f, -0.1065f}},
      {"1H_Melee_Attack_Chop", 0.5f, "Knight_ArmRight", {-0.4786f, 1.1806f, 0.3411f}, {-0.411f, 1.0598f, 0.0142f}},
      {"1H_Melee_Attack_Chop", 0.5f, "1H_Sword", {-0.4346f, 0.995f, 0.3018f}, {-0.5144f, 1.2182f, 0.2633f}},
      {"1H_Melee_Attack_Chop", 0.5f, "Knight_Helmet", {0.5824f, 1.6056f, -0.4335f}, {0.0845f, 1.8214f, -0.1441f}},
  };
  bool right = true;
  for (const Expected &e : expected) {
    AnimatedModel knight(file);
    if (e.clip)
      knight.play(e.clip, 0);
    knight.update(e.time);
    const Mesh &mesh = *knight.getPart(e.part).mesh;
    Vec3 sum;
    for (const Vertex &vertex : mesh.vertices)
      sum = sum + vertex.positon;
    right = right && closeTo(mesh.vertices[0].positon, e.first, 2e-3f) &&
            closeTo(sum * (1.0f / mesh.vertices.size()), e.mean, 2e-3f);
  }
  check("hiệp sĩ đứng đúng dáng như số tính riêng", right);

  bool complained = false;
  try {
    loadModelFile("khong-co-file-nay.glb");
  } catch (const std::runtime_error &) {
    complained = true;
  }
  {
    std::ofstream("hong.glb", std::ios::binary) << "glTF day khong phai mo hinh";
    try {
      loadModelFile("hong.glb");
      complained = false;
    } catch (const std::runtime_error &) {
    }
    std::filesystem::remove("hong.glb");
  }
  check("file thiếu hay hỏng thì báo lỗi chứ không sập", complained);
}

// thư mục tạm riêng, xong thì tự xóa
struct TempFolder {
  std::filesystem::path path = std::filesystem::temp_directory_path() / "enginegame3d_tests";

  TempFolder() { std::filesystem::create_directories(path); }

  ~TempFolder() {
    std::error_code ignored; // file còn đang mở thì để đó, không đáng để sập
    std::filesystem::remove_all(path, ignored);
  }
};

static void testCanvas() {
  FrameBuffer frame(40, 30);
  frame.clear({0, 0, 0});
  Canvas canvas(frame);
  const auto at = [&](int x, int y) { return frame.at(x, 29 - y).color(); };
  const Color red{255, 0, 0}, black{0, 0, 0};
  canvas.fillRect({2, 3, 4, 5}, red);
  int painted = 0;
  for (const Pixel &pixel : frame.getPixels())
    painted += pixel.r > 0;
  check("ô màu đúng chỗ, gốc ở góc trên trái",
        painted == 20 && at(2, 3) == red && at(5, 7) == red && at(6, 7) == black && at(2, 8) == black);
  canvas.fillRect({-10, -10, 1000, 1000}, {0, 0, 200}, 0.5f);
  check("vẽ lòi ra ngoài không sao, mờ một nửa thì pha một nửa",
        at(0, 0) == Color{0, 0, 100} && at(2, 3) == Color{128, 0, 100});

  frame.clear(black);
  canvas.setClip({10, 10, 5, 5});
  canvas.fillRect({0, 0, 40, 30}, red);
  canvas.clearClip();
  check("chỉ vẽ trong khung đã giới hạn", at(10, 10) == red && at(14, 14) == red && at(9, 10) == black &&
                                              at(15, 14) == black);

  // ảnh 2 x 2: đỏ, xanh lá / xanh dương, trong suốt
  const Image image(2, 2, {{{255, 0, 0}}, {{0, 255, 0}}, {{0, 0, 255}}, {{255, 255, 255}, 0}});
  frame.clear(black);
  canvas.drawImage(image, 0, 0);
  canvas.drawImage(image, {10, 10, 8, 4});
  canvas.drawImage(image, {20, 20, 3, 3}, {1, 0, 1, 1}, {255, 128, 255});
  check("ảnh đúng chiều, chỗ trong suốt để nguyên nền",
        at(0, 0) == red && at(1, 0) == Color{0, 255, 0} && at(0, 1) == Color{0, 0, 255} && at(1, 1) == black);
  check("ảnh phóng to và cắt một phần đều đúng", at(13, 11) == red && at(14, 11) == Color{0, 255, 0} &&
                                                     at(13, 12) == Color{0, 0, 255} && at(21, 21) == Color{0, 128, 0});
}

static void testFont() {
  check("tách đúng chữ tiếng Việt", lettersOf("Aệ₫") == U"A\u1EC7\u20AB" &&
                                        lettersOf("\xE1\xBB") == U"\uFFFD\uFFFD");
  const Font font = Font::system("tahoma.ttf", 12);
  const auto &missing = font.getGlyph(0x10FFFE);
  bool all = true;
  for (const char32_t letter : lettersOf("ăâđêôơưĂÂĐÊÔƠƯạảãấầẩẫậắằẳẵặẹẻẽếềểễệỉịọỏốồổỗộớờởỡợụủứừửữựỳỵỷỹ")) {
    const auto &glyph = font.getGlyph(letter);
    all = all && glyph.width > 0 && glyph.cover != missing.cover;
  }
  check("phông có đủ chữ tiếng Việt", all);

  FrameBuffer frame(200, 60);
  frame.clear({0, 0, 0});
  Canvas canvas(frame);
  const std::string text = "Xin chào\nviệt nam";
  canvas.drawText(font, text, 100, 10, {{255, 255, 255}, 1, false, Align::CENTER});
  int left = 200, right = 0, top = 60, bottom = 0;
  for (int y = 0; y < 60; y++)
    for (int x = 0; x < 200; x++)
      if (frame.at(x, 59 - y).r > 0) {
        left = (std::min)(left, x), right = (std::max)(right, x);
        top = (std::min)(top, y), bottom = (std::max)(bottom, y);
      }
  const int width = font.measure(text);
  check("chữ nằm gọn trong khung đo được, canh giữa đúng",
        width > 30 && left >= 99 - width / 2 && right <= 101 + width / 2 && right - left > width - 6 &&
            top >= 10 && bottom <= 10 + 2 * font.getLineHeight());
  const std::string wrapped = font.wrap("một hai ba bốn năm sáu bảy tám chín mười", 60);
  check("tự xuống dòng cho vừa bề ngang", font.measure(wrapped) <= 60 &&
                                              std::count(wrapped.begin(), wrapped.end(), '\n') >= 3);
}

// file WAV một kênh 16 bit
static void writeWav(const std::filesystem::path &path, const std::vector<float> &samples, int rate) {
  std::string out = "RIFF____WAVEfmt ";
  const auto put = [&](uint32_t value, int bytes) {
    for (int i = 0; i < bytes; i++)
      out += static_cast<char>(value >> (8 * i) & 255);
  };
  put(16, 4), put(1, 2), put(1, 2), put(rate, 4), put(rate * 2, 4), put(2, 2), put(16, 2);
  out += "data";
  put(static_cast<uint32_t>(samples.size() * 2), 4);
  for (float sample : samples)
    put(static_cast<uint32_t>(static_cast<int16_t>(sample * 32767)), 2);
  std::ofstream(path, std::ios::binary) << out;
}

static void testAudio() {
  const auto tone = [](float seconds, float level) {
    std::vector<float> samples(static_cast<size_t>(seconds * 48000));
    for (size_t i = 0; i < samples.size(); i++)
      samples[i] = level * std::sin(i * 6.2831853f * 440 / 48000);
    return samples;
  };
  auto sound = std::make_shared<Sound>();
  sound->samples = tone(0.5f, 0.5f);
  struct Loud {
    float left = 0, right = 0;
  };
  const auto listen = [](Audio &audio, float seconds) {
    Loud loud;
    const auto out = audio.mix(static_cast<int>(seconds * 48000));
    for (size_t i = 0; i < out.size(); i += 2) {
      loud.left = (std::max)(loud.left, std::abs(out[i]));
      loud.right = (std::max)(loud.right, std::abs(out[i + 1]));
    }
    return loud;
  };
  Audio audio(Audio::Output::NONE);
  audio.setListener(Vec3(), Vec3(0, 0, -1));
  const VoiceId voice = audio.play(sound);
  const Loud plain = listen(audio, 0.1f);
  check("phát ra tiếng đúng độ to", std::abs(plain.left - 0.5f) < 0.03f && std::abs(plain.right - 0.5f) < 0.03f);
  audio.update(1);
  check("phát xong thì tự dọn", !audio.isPlaying(voice) && audio.getVoiceCount() == 0);

  const auto from = [&](const Vec3 &place) {
    audio.playAt(sound, place);
    listen(audio, 0.05f); // vài mẫu đầu còn đang chỉnh âm lượng
    const Loud loud = listen(audio, 0.05f);
    audio.stopAll();
    return loud;
  };
  const Loud close = from(Vec3(0, 0, -1)), far_ = from(Vec3(0, 0, -20)), gone = from(Vec3(0, 0, -40));
  check("xa thì nhỏ dần, xa hẳn thì im", close.left > far_.left * 2 && far_.left > 0.01f && gone.left < 0.001f);
  const Loud right = from(Vec3(5, 0, 0)), left = from(Vec3(-5, 0, 0));
  check("tiếng ở bên nào thì nghe bên đó", right.right > right.left * 1.5f && left.left > left.right * 1.5f);

  PlaySettings forever;
  forever.loop = true;
  const VoiceId loop = audio.play(sound, forever);
  audio.update(1);
  audio.update(1);
  const bool stillOn = audio.isPlaying(loop);
  audio.stop(loop, 0.1f);
  audio.update(0.3f);
  audio.update(0.1f);
  check("tiếng lặp thì phát mãi tới khi bảo dừng", stillOn && audio.getVoiceCount() == 0);
  for (int i = 0; i < 300; i++)
    audio.play(sound);
  check("quá nhiều tiếng thì bỏ tiếng cũ", audio.getVoiceCount() == 64);
  audio.stopAll();
  audio.setPosition(voice, Vec3());
  audio.stop(voice);

  const TempFolder temp;
  writeWav(temp.path / "tiếng.wav", tone(0.25f, 0.4f), 24000);
  const auto loaded = loadSound(temp.path / "tiếng.wav");
  check("đọc file wav", loaded->channels == 1 && loaded->rate == 24000 && loaded->samples.size() == 12000);
  audio.playMusic(temp.path / "tiếng.wav", 1, 0.1f);
  float quietest = 1;
  for (int i = 0; i < 12; i++) { // dài gấp mấy lần bài, phải tự lặp
    std::this_thread::sleep_for(std::chrono::milliseconds(20)); // nhạc đọc dần ở luồng khác
    const Loud loud = listen(audio, 0.1f);
    if (i > 2)
      quietest = (std::min)(quietest, loud.left);
  }
  audio.stopMusic(0.1f);
  listen(audio, 0.3f);
  check("nhạc nền lặp liền mạch và tắt được", quietest > 0.3f && listen(audio, 0.1f).left < 0.001f);
  audio.update(0.01f);
  check("nhạc tắt hẳn thì trả lại file", std::filesystem::remove(temp.path / "tiếng.wav"));
  bool complained = false;
  try {
    loadSound(temp.path / "khong-co.wav");
  } catch (const std::runtime_error &) {
    complained = true;
  }
  check("thiếu file tiếng thì báo lỗi", complained);
}

static void testMembership() {
  Scene scene;
  {
    Model gone(Vec3(), cubeMesh());
    PointLight lamp(Vec3(), 5, Vec3(1, 1, 1));
    SpotLight spot(Vec3(), Vec3(0, 0, -1), 0.4f, 5, Vec3(1, 1, 1));
    Particles cloud;
    scene.addModel(&gone);
    scene.addModel(&gone);
    scene.addLight(&lamp);
    scene.addLight(&spot);
    scene.addParticles(&cloud);
    check("thêm hai lần cũng như một lần", scene.get_models().size() == 1 && scene.get_lights().size() == 2);
  }
  check("vật bị hủy thì tự rời cảnh",
        scene.get_models().empty() && scene.get_lights().empty() && scene.get_particles().empty());

  std::vector<Model> crowd;
  for (int i = 0; i < 50; i++) { // vector nới chỗ nhiều lần
    crowd.emplace_back(Vec3(static_cast<float>(i), 0, 0));
    scene.addModel(&crowd.back());
  }
  bool right = scene.get_models().size() == 50;
  for (int i = 0; i < 50 && right; i++)
    right = scene.get_models()[i] == &crowd[i];
  crowd.erase(crowd.begin() + 10);
  right = right && scene.get_models().size() == 49;
  for (int i = 0; i < 49 && right; i++)
    right = scene.get_models()[i] == &crowd[i] && crowd[i].position.x == i + (i >= 10);
  check("vector nới ra hay xóa bớt, cảnh vẫn trỏ đúng vật", right);

  Model survivor;
  {
    Scene shortLived;
    shortLived.addModel(&survivor);
    const Scene moved = std::move(shortLived);
    check("cảnh dời chỗ vẫn giữ đủ vật", moved.get_models().size() == 1);
  }
  scene.addModel(&survivor);
  const Model copy = survivor;
  check("cảnh mất trước thì vật vẫn dùng tiếp được, bản sao không tự vào cảnh",
        scene.get_models().size() == 50);
}

static void testFamily() {
  const auto placeOf = [](const Model &model, const Vec3 &p) {
    const Vec4 moved = model.getWorldMatrix() * Vec4(p.x, p.y, p.z, 1);
    return Vec3(moved.x, moved.y, moved.z);
  };
  Model tip(Vec3(0, 0, 1));
  {
    Model body(Vec3(10, 0, 0)), arm(Vec3(2, 0, 0));
    body.orientation = Quat::around(Vec3(0, 1, 0), 1.5707963f); // +x quay thành -z
    body.scale = Vec3(2, 2, 2);
    arm.attachTo(body);
    tip.attachTo(arm);
    check("con đi, xoay và to theo cha", closeTo(arm.getWorldPosition(), Vec3(10, 0, -4), 1e-4f) &&
                                             closeTo(tip.getWorldPosition(), Vec3(12, 0, -4), 1e-4f));
    bool refused = false;
    try {
      body.attachTo(tip);
    } catch (const std::invalid_argument &) {
      refused = true;
    }
    check("không cho gắn thành vòng tròn", refused);

    // cha méo, con xoay: pháp tuyến vẫn phải vuông góc với mặt
    body.scale = Vec3(3, 1, 0.5f);
    arm.orientation = Quat::around(Vec3(1, 2, 3), 0.8f);
    const Vec3 a = placeOf(arm, Vec3(1, 0, 0)) - placeOf(arm, Vec3());
    const Vec3 b = placeOf(arm, Vec3(0, 1, 0)) - placeOf(arm, Vec3());
    const Vec4 n = arm.getNormalMatrix() * Vec4(0, 0, 1, 0);
    const Vec3 normal = Vec3(n.x, n.y, n.z).normalize();
    check("pháp tuyến đúng cả khi cha méo", std::abs(Vec3::multi(normal, a)) < 1e-4f &&
                                                std::abs(Vec3::multi(normal, b)) < 1e-4f &&
                                                Vec3::multi(normal, a * b) > 0);
    std::vector<Model> moved;
    moved.push_back(std::move(arm));
    moved.reserve(100);
    check("dời chỗ thì họ hàng vẫn nhận ra nhau", tip.getParent() == &moved[0] &&
                                                      moved[0].getParent() == &body &&
                                                      body.getChildren().size() == 1);
  }
  check("cha bị hủy thì con tự rời ra", !tip.getParent() && closeTo(tip.getWorldPosition(), Vec3(0, 0, 1), 1e-6f));

  AnimatedModel stick(bendingStick());
  stick.position = Vec3(0, 0, 5);
  stick.scale = 2;
  Model held(Vec3(1, 0, 0));
  held.attachTo(stick.getBone("tip"));
  stick.play("bent", 0);
  stick.update(0.1f);
  // khúc trên gập 90 độ: đầu xương ở (-1, 1), trục x của nó giờ chỉ lên trời
  check("đồ gắn vào tay đi theo xương", closeTo(held.getWorldPosition(), Vec3(-2, 4, 5), 1e-3f));
}

static void testTimers() {
  Timers timers;
  std::string log;
  timers.after(0.5f, [&] {
    log += "a";
    timers.after(0.5f, [&] { log += "b"; });
  });
  const TimerId repeating = timers.every(0.25f, [&] { log += "."; });
  const TimerId never = timers.after(0.1f, [&] { log += "x"; });
  timers.cancel(never);
  for (int i = 0; i < 10; i++)
    timers.update(0.125f);
  timers.cancel(repeating);
  timers.update(10);
  check("hẹn giờ đúng thứ tự, lặp và hủy được", log == ".a...b." && timers.getCount() == 0);
}

static void testData() {
  Data save;
  save["tên"] = "Hiệp sĩ \"Lúp\"\n\\";
  save["máu"] = 80;
  save["chỗ"] = Vec3(0.1f, -2.5f, 1e-7f);
  save["sống"] = true;
  save["túi"].push("kiếm");
  save["túi"].push(Data());
  save["túi"].push(3);
  save["sâu"]["hơn"]["nữa"] = 1.0 / 3;
  const TempFolder temp;
  const auto path = temp.path / "lưu.json";
  saveData(path, Data(1));
  saveData(path, save); // ghi đè lên file cũ
  const Data back = loadData(path).value();
  check("lưu rồi đọc lại y nguyên",
        back["tên"].text() == "Hiệp sĩ \"Lúp\"\n\\" && back["máu"].whole() == 80 &&
            back["chỗ"].vec3() == Vec3(0.1f, -2.5f, 1e-7f) && back["sống"].flag() &&
            back["túi"].size() == 3 && back["túi"][0].text() == "kiếm" && back["túi"][1].isEmpty() &&
            back["sâu"]["hơn"]["nữa"].precise() == 1.0 / 3 && back.toText() == save.toText());
  check("thiếu mục nào thì dùng giá trị dự phòng",
        back["không có"]["gì cả"].number(7) == 7 && back["máu"].text("?") == "?" &&
            back["túi"][99].isEmpty() && !loadData(temp.path / "khong-co.json"));
  const Data other = Data::fromText(" { \"a\" : [ 1e2 , -0.5, true,null ] ,\r\n\"b\":\"\\u1ec7\\ud83d\\ude00\\/\", \"c\":{} } ");
  check("đọc được JSON do nơi khác viết", other["a"][0].number() == 100 && other["a"].size() == 4 &&
                                              other["b"].text() == "ệ\xF0\x9F\x98\x80/");
  int refused = 0;
  const char *broken[] = {"", "{", "[1,]", "{\"a\" 1}", "\"abc", "[1] 2", "tru", "{\"a\":1,}", "\"\\ud83d\"", "-", "nan"};
  for (const char *text : broken)
    try {
      Data::fromText(text);
    } catch (const std::runtime_error &) {
      refused++;
    }
  try {
    Data::fromText(std::string(100000, '['));
  } catch (const std::runtime_error &) {
    refused++;
  }
  check("file hỏng thì báo lỗi chứ không sập", refused == 12);
}

static void testAssets() {
  Assets assets(std::filesystem::path(KNIGHT_FILE).parent_path());
  auto first = assets.model("knight.glb");
  const auto second = assets.model("knight.glb");
  check("một file chỉ đọc một lần", first == second && assets.font("tahoma.ttf", 11) != nullptr);

  // ảnh 3 x 2 không vuông
  const TempFolder temp;
  unsigned char bmp[54 + 24] = {'B', 'M', 78, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 3};
  bmp[22] = 2, bmp[26] = 1, bmp[28] = 24, bmp[34] = 24;
  bmp[54 + 2] = 255;              // góc dưới trái đỏ
  bmp[54 + 12 + 6 + 1] = 255;     // góc trên phải xanh lá
  std::ofstream(temp.path / "a.bmp", std::ios::binary).write(reinterpret_cast<char *>(bmp), sizeof(bmp));
  Assets local(temp.path);
  const auto image = local.image("a.bmp");
  const auto texture = local.texture("a.bmp");
  check("ảnh không vuông vẫn dùng được",
        image->getWidth() == 3 && image->getHeight() == 2 && image->at(2, 0).color == Color{0, 255, 0} &&
            (*texture)[0].getSize() == 4 && (*texture)[0].sample(0.01f, 0.01f).color == Color{255, 0, 0} &&
            (*texture)[0].sample(0.99f, 0.99f).color == Color{0, 255, 0});
}

static void testParticles() {
  Particles::Settings settings;
  settings.rate = 100;
  settings.life = {1, 1};
  settings.speed = {2, 2};
  settings.spread = 0;
  Particles stream(settings);
  for (int i = 0; i < 180; i++)
    stream.update(1 / 60.0f);
  const int count = static_cast<int>(stream.getParticles().size());
  bool straight = true;
  for (const auto &p : stream.getParticles())
    straight = straight && closeTo(p.position, Vec3(0, p.age * 2, 0), 0.01f);
  check("nhả đúng số hạt, bay đúng đường", count >= 97 && count <= 102 && straight);
  stream.emitting = false;
  for (int i = 0; i < 70; i++)
    stream.update(1 / 60.0f);
  stream.burst(1000);
  check("tắt thì hết dần, không vượt quá giới hạn", stream.getParticles().size() == 400);

  // một hạt sáng ngay giữa màn hình, trước rồi sau bức tường
  Camera view(Vec3(0, 0, 5), 0, 0, 0.1f, 100, 1, 3.14159f / 3);
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&view);
  Model wall(Vec3(0, 0, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(4, 4, 1))));
  wall.color = {0, 0, 0};
  render.getScene().addModel(&wall);
  settings.sizeStart = settings.sizeEnd = 0.5f;
  settings.colorStart = settings.colorEnd = {255, 0, 0};
  settings.glow = 1;
  const auto redAt = [&](float z) {
    Particles dot(settings);
    dot.position = Vec3(0, 0, z);
    dot.burst(1);
    render.getScene().addParticles(&dot);
    render.drawFrame();
    return render.getFrameBuffer().at(SIZE / 2, SIZE / 2).r;
  };
  check("hạt hiện trước tường, khuất sau tường", redAt(2) > 200 && redAt(-3) == 0);
}

static void testDebugLines() {
  PhysicsWorld world;
  const BodyId box = world.add(Shape::box(Vec3(2, 4, 6)), Vec3(1, 2, 3));
  const auto lines = world.debugLines(Vec3(), 50);
  Vec3 low(99, 99, 99), high(-99, -99, -99);
  for (const Line &line : lines)
    for (const Vec3 &p : {line.from, line.to}) {
      low = Vec3((std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z));
      high = Vec3((std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z));
    }
  check("khung va chạm khớp với hộp", lines.size() == 12 && closeTo(low, Vec3(0, 0, 0), 1e-3f) &&
                                          closeTo(high, Vec3(2, 4, 6), 1e-3f));
  world.remove(box);
  check("ở xa hoặc đã gỡ thì không vẽ", world.debugLines(Vec3(), 50).empty());
  const Mesh ground = Mesh::createBox(Vec3(4, 1, 4));
  BodySettings fixed;
  fixed.motion = Motion::FIXED;
  world.add(Shape::triangles(ground), Vec3(), {}, fixed);
  {
    const Character person(world, Vec3(0, 1, 0));
    world.add(Shape::sphere(1), Vec3(0, 8, 0));
    world.add(Shape::cylinder(1, 2), Vec3(5, 8, 0));
    check("đủ loại hình đều vẽ được", world.debugLines(Vec3(), 50).size() > 12 * 3 + 100);
  }
}

static void testPathTracer() {
  // dò tia vào đống tam giác lộn xộn phải y như thử từng tam giác một
  {
    std::deque<Model> pile;
    Scene scene;
    uint32_t seed = 7;
    const auto random = [&](float size) {
      seed = seed * 1664525u + 1013904223u;
      return (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f) * 2 * size;
    };
    std::vector<std::array<Vec3, 3>> triangles;
    for (int i = 0; i < 400; i++) {
      const Vec3 a(random(8), random(8), random(8));
      const Vec3 b = a + Vec3(random(2), random(2), random(2)), c = a + Vec3(random(2), random(2), random(2));
      triangles.push_back({a, b, c});
      Model &model = pile.emplace_back(Vec3(), std::make_shared<Mesh>(Mesh::createTriangle(a, b, c)));
      scene.addModel(&model);
    }
    const FragmentShader shader;
    PathTracer tracer(false);
    tracer.setScene(scene, shader, Sky(), 0, 0);
    int hits = 0, wrong = 0;
    for (int i = 0; i < 6000; i++) {
      const Vec3 from(random(12), random(12), random(12));
      const Vec3 way = Vec3(random(1), random(1), random(1)).normalize();
      float nearest = 0;
      for (const auto &[a, b, c] : triangles) {
        const Vec3 normal = (b - a) * (c - a);
        const float facing = Vec3::multi(normal, way);
        if (facing >= 0)
          continue; // mặt sau
        const float t = Vec3::multi(normal, a - from) / facing;
        const Vec3 p = from + way * t;
        if (t > 1e-3f && (nearest == 0 || t < nearest) && Vec3::multi((b - a) * (p - a), normal) >= 0 &&
            Vec3::multi((c - b) * (p - b), normal) >= 0 && Vec3::multi((a - c) * (p - c), normal) >= 0)
          nearest = t;
      }
      const float found = tracer.distanceTo(from, way);
      hits += nearest > 0;
      wrong += std::abs(found - nearest) > 0.01f;
    }
    check("dò tia qua cây hộp y như thử từng tam giác", hits > 300 && wrong == 0);
  }

  Camera view(Vec3(0, 3, 0), 0, -1.5707f, 0.1f, 100, 1, 1.0f); // nhìn thẳng xuống
  Render render(SIZE, SIZE);
  Scene &scene = render.getScene();
  scene.set_camera(&view);
  render.setBackground({0, 0, 0});
  FragmentShader &shader = render.getShader();
  shader.getDistantLight().setIntensity(0);
  shader.setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(0.5f, 0.5f, 0.5f)));
  Model floor(Vec3(0, -0.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(40, 1, 40))));
  floor.color = {128, 128, 128};
  scene.addModel(&floor);
  const auto average = [&](const PathTracer &tracer, int channel) {
    float sum = 0;
    for (int y = 0; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++) {
        const Color c = tracer.colorAt(x, y);
        sum += channel == 0 ? c.r : channel == 1 ? c.g : c.b;
      }
    return sum / (SIZE * SIZE);
  };
  render.startPhoto(false);
  PathTracer &tracer = *render.getPhoto();
  tracer.trace(view, SIZE, SIZE, 60);
  // xám 128 là 0.216, nền 0.5 là 0.214, nhân 0.95 ra 0.0439, đổi về màn hình là 59
  check("mặt phẳng dưới trời đều màu sáng đúng như tính tay", std::abs(average(tracer, 0) - 59) < 2.5f);

  tracer.trace(view, SIZE, SIZE, 0);
  const int passes = tracer.getPasses();
  view.pos = Vec3(0, 3.1f, 0);
  tracer.trace(view, SIZE, SIZE, 0);
  check("camera đứng yên thì dồn lượt, nhúc nhích thì làm lại", passes >= 2 && tracer.getPasses() == 1);
  view.pos = Vec3(0, 3, 0);

  // gương nằm dưới sàn nhìn thẳng lên một tấm đỏ sau lưng camera
  Model red(Vec3(0, 6, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(30, 1, 30))));
  red.color = {255, 0, 0};
  red.glow = 1;
  scene.addModel(&red);
  floor.color = {255, 255, 255};
  floor.gloss = 1;
  render.startPhoto(false);
  render.getPhoto()->trace(view, SIZE, SIZE, 60);
  check("gương soi thấy vật sau lưng", average(*render.getPhoto(), 0) > 200 && average(*render.getPhoto(), 1) < 60);
  scene.removeModel(&red);

  // nhìn xuyên tấm thủy tinh vẫn thấy sàn phát sáng xanh lá, nhìn thẳng thì gần như không mất sáng
  floor.gloss = 0;
  floor.color = {0, 255, 0};
  floor.glow = 0.5f;
  Model glass(Vec3(0, 1.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(10, 0.4f, 10))));
  glass.refraction = 1.5f;
  render.startPhoto(false);
  render.getPhoto()->trace(view, SIZE, SIZE, 60);
  const float bare = average(*render.getPhoto(), 1);
  scene.addModel(&glass);
  render.startPhoto(false);
  render.getPhoto()->trace(view, SIZE, SIZE, 60);
  const float through = average(*render.getPhoto(), 1);
  check("nhìn xuyên thủy tinh, sáng chỉ hao một ít", through < bare && through > bare * 0.9f);

  render.stopPhoto();
  scene.removeModel(&glass);
  render.drawFrame();
  const Pixels before = render.getFrameBuffer().getPixels();
  render.startPhoto(false);
  render.drawFrame();
  render.stopPhoto();
  render.drawFrame();
  check("chụp xong thì hình lúc chơi y như trước", before == render.getFrameBuffer().getPixels());

  const TempFolder temp;
  FrameBuffer picture(3, 2);
  picture.set(0, 1, Pixel({255, 0, 0}, 1)); // góc trên trái
  picture.set(2, 0, Pixel({0, 0, 255}, 1)); // góc dưới phải
  savePicture(temp.path / "ảnh.png", picture, 4);
  const Image saved = loadImage(temp.path / "ảnh.png");
  check("lưu ảnh rồi mở lại đúng màu, đúng chiều",
        saved.getWidth() == 12 && saved.getHeight() == 8 && saved.at(3, 3).color == Color{255, 0, 0} &&
            saved.at(4, 0).color == Color{0, 0, 0} && saved.at(8, 4).color == Color{0, 0, 255});
}

// tổng độ sáng của một vùng hình
static int brightnessOf(const Render &render, int left, int bottom, int right, int top) {
  int sum = 0;
  for (int y = bottom; y < top; y++)
    for (int x = left; x < right; x++) {
      const Color c = render.getFrameBuffer().at(x, y).color();
      sum += c.r + c.g + c.b;
    }
  return sum;
}

static void testRelief() {
  // mái dốc đều: ảnh cao dần sang phải, tức là mặt nào cũng ngả về bên trái
  std::vector<float> ramp;
  for (int i = 0; i < 64; i++)
    ramp.push_back((i % 8) / 8.0f);
  Texture hill(8, std::vector<Texel>(64));
  const uint64_t before = hill.getId();
  hill.setRelief(ramp, 8);
  check("gồ ghề: dốc cao dần sang phải thì ngả về bên trái", hill.slopeAt(0.5f, 0.5f).right < -80 && hill.slopeAt(0.5f, 0.5f).up == 0);
  check("gồ ghề: đổi độ gồ ghề thì ảnh có số mới, card mới biết mà lấy lại", hill.getId() != before);

  // tường quay về phía mình, đèn đặt bên trái rồi bên phải. Hình soi gương và kéo lệch vẫn phải đúng chiều.
  for (const Vec3 scale : {Vec3(1, 1, 1), Vec3(3, 0.5f, 1)}) {
    std::vector<Slope> lean(64, Slope{-80, 0});
    Texture leaning(8, std::vector<Texel>(64, Texel{{160, 160, 160}}));
    leaning.setSlopes(lean);
    Model wall(Vec3(), std::make_shared<Mesh>(Mesh::createQuad(4, 4)));
    wall.scale = scale;
    wall.mesh->textures = std::make_shared<std::vector<Texture>>(1, std::move(leaning));
    Camera view(Vec3(0, 0, 3), 0, 0, 0.1f, 50, 1, 0.6f);
    const auto shoot = [&](float side, int how) {
      Render render(SIZE, SIZE);
      render.setBackground({0, 0, 0});
      render.setSkyOcclusion(false);
      PointLight lamp(Vec3(side, 0, 2), 12, Vec3(1, 1, 1), 1);
      render.getScene().set_camera(&view);
      render.getScene().addModel(&wall);
      render.getScene().addLight(&lamp);
      if (how > 0) {
        render.startPhoto(how == 2);
        render.getPhoto()->settings.smooth = false;
        render.getPhoto()->traceExactly(view, SIZE, SIZE, 8);
        int sum = 0;
        for (int y = 20; y < 40; y++)
          for (int x = 20; x < 40; x++)
            sum += render.getPhoto()->colorAt(x, y).g;
        return sum;
      }
      render.drawFrame();
      return brightnessOf(render, 20, 20, 40, 40);
    };
    const char *names[] = {"vẽ thường", "dò tia CPU", "dò tia card"};
    for (int how = 0; how < 3; how++) {
      const int left = shoot(-3, how), right = shoot(3, how);
      check((std::string("gồ ghề: mặt ngả về trái thì ăn đèn bên trái, ") + names[how] + (scale.x > 1 ? ", vật bị kéo dẹt" : "")).c_str(), left > right * 1.3f);
    }
  }
}

// Bóng của thứ đứng yên được giữ lại giữa các khung: phải y như vẽ mới hoàn toàn, dù camera đi hay vật bị dời
static void testStillShadow() {
  std::deque<Model> things;
  things.emplace_back(Vec3(0, -0.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(120, 1, 120)))).color = {200, 200, 200};
  const auto box = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 3, 1)));
  for (int i = 0; i < 40; i++)
    things.emplace_back(Vec3((i % 8) * 5.0f - 18, 1.5f, (i / 8) * -6.0f + 6), box).color = {static_cast<uint8_t>(120 + i * 3), 160, 90};
  Model extra(Vec3(3, 1.5f, -8), box);
  const Vec3 home(-4, 11, 4); // nhìn chúc xuống quanh vật thứ 12, 13, 14, bóng nằm trọn trong hình
  Camera view(home, 0, -1.1f, 0.1f, 100, 1, 1);
  const auto prepare = [&](Render &render) {
    setTimeOfDay(render, 9);
    render.setShadows(512, 20);
    render.setSkyOcclusion(false);
    render.setBounce(0.5f);
    render.getScene().set_camera(&view);
  };
  Render kept(SIZE * 2, SIZE * 2);
  prepare(kept);
  for (Model &one : things)
    kept.getScene().addModel(&one);
  bool extraShown = false;
  // số điểm ảnh lệch thấy được. Mép bóng làm tròn khác nhau thì được phép lệch vài điểm.
  const auto wrong = [&] {
    kept.setBounce(0); // sáng hắt tích dần qua các khung, bản mới vẽ thì chưa có
    kept.drawFrame();
    const FrameBuffer &mine = kept.getFrameBuffer();
    Render fresh(SIZE * 2, SIZE * 2);
    prepare(fresh);
    fresh.setBounce(0);
    for (Model *one : kept.getScene().get_models())
      fresh.getScene().addModel(one);
    fresh.drawFrame();
    int count = 0;
    for (size_t i = 0; i < mine.getPixels().size(); i++)
      count += std::abs(mine.getPixels()[i].g - fresh.getFrameBuffer().getPixels()[i].g) > 24;
    for (Model *one : std::vector<Model *>(fresh.getScene().get_models()))
      fresh.getScene().removeModel(one);
    kept.setBounce(0.5f);
    return count;
  };
  const auto run = [&](int frames) {
    for (int i = 0; i < frames; i++)
      kept.drawFrame();
  };
  const int limit = 60; // trên 14400 điểm
  run(8);
  check("bóng giữ lại: đứng yên thì y như vẽ mới", wrong() <= limit);
  int worst = 0;
  for (int i = 0; i < 30; i++) {
    view.pos = view.pos + Vec3(0.37f, 0, -0.61f);
    view.yaw += 0.02f;
    kept.drawFrame();
    if (i % 6 == 5)
      worst = (std::max)(worst, wrong());
  }
  check("bóng giữ lại: camera đi xa vẫn đúng", worst <= limit);
  view.pos = home;
  view.yaw = 0;
  run(8);
  // bài này chỉ có nghĩa khi một cái bóng to hơn hẳn mức cho phép
  const auto before = kept.getFrameBuffer().getPixels();
  things[12].castsShadow = false;
  kept.drawFrame();
  int shadowSize = 0;
  for (size_t i = 0; i < before.size(); i++)
    shadowSize += std::abs(before[i].g - kept.getFrameBuffer().getPixels()[i].g) > 24;
  check("bóng giữ lại: một cái bóng đủ to để bài thử nhìn thấy", shadowSize > limit * 3);
  things[12].castsShadow = true;
  run(8);
  things[12].position.x += 2.5f;
  kept.drawFrame();
  const int moved = wrong();
  kept.getScene().removeModel(&things[13]);
  kept.drawFrame();
  const int removed = wrong();
  kept.getScene().addModel(&extra);
  extraShown = true;
  kept.drawFrame();
  const int added = wrong();
  run(6);
  const int settled = wrong();
  things[14].castsShadow = false;
  kept.drawFrame();
  const int silent = wrong();
  std::printf("        bóng giữ lại: một bóng %d điểm, lệch %d %d %d %d %d\n", shadowSize, moved, removed, added, settled, silent);
  check("bóng giữ lại: vật dời đi, bị gỡ, mới thêm, thôi đổ bóng đều thấy ngay", (std::max)({moved, removed, added, settled, silent}) <= limit);
  view.pos = Vec3(12, 11, -14);
  kept.drawFrame();
  check("bóng giữ lại: nhảy cóc sang chỗ khác", wrong() <= limit);
  if (extraShown)
    kept.getScene().removeModel(&extra);
}

static void testAir() {
  // ảnh mềm: giữa hai điểm thì ra màu ở giữa, đúng tâm điểm thì ra đúng màu điểm đó
  Texture picture(2, {Texel{{0, 0, 0}}, Texel{{200, 200, 200}}, Texel{{0, 0, 0}}, Texel{{200, 200, 200}}});
  picture.setSoft(true);
  float right, up;
  check("ảnh mềm: chuyển dần giữa hai điểm", picture.sampleSoft(0.25f, 0.25f, 0, right, up).color.r == 0 && picture.sampleSoft(0.75f, 0.25f, 0, right, up).color.r == 200 &&
                                                std::abs(picture.sampleSoft(0.5f, 0.25f, 0, right, up).color.r - 100) <= 1);
  // mây lặp lại không lộ mối nối
  const CloudMap clouds(3, 0.5f, 1);
  float jump = 0, most = 0, least = 1;
  for (int i = 0; i < 200; i++) {
    const float v = i / 200.0f;
    jump = (std::max)(jump, std::abs(clouds.at(0.9999f, v).dense - clouds.at(0.0001f, v).dense));
    most = (std::max)(most, clouds.at(v * 0.7f, v).dense);
    least = (std::min)(least, clouds.at(v * 0.7f, v).dense);
  }
  check("mây: hai mép khớp nhau, có chỗ dày chỗ quang", jump < 0.12f && most > 0.6f && least < 0.1f);

  Render render(SIZE, SIZE);
  render.setSkyOcclusion(false);
  render.disableShadows();
  render.setBackground({200, 210, 230});
  render.getShader().getDistantLight().setDir(Vec3(0, 0.3f, -1)); // nắng ở phía sau tấm lá
  Model leaf(Vec3(), std::make_shared<Mesh>(Mesh::createQuad(3, 3)));
  leaf.color = {90, 160, 60};
  Camera view(Vec3(0, 0, 3), 0, 0, 0.1f, 500, 1, 1);
  render.getScene().set_camera(&view);
  render.getScene().addModel(&leaf);
  render.drawFrame();
  const int solid = brightnessOf(render, 25, 25, 35, 35);
  leaf.translucency = 0.9f;
  render.drawFrame();
  check("lá mỏng: ngược nắng thì rực lên", brightnessOf(render, 25, 25, 35, 35) > solid * 1.3f);

  // sương đọng dưới thấp: vật ở xa dưới thung lũng chìm trong sương, vật cùng khoảng cách trên cao thì không
  leaf.translucency = 0;
  leaf.color = {20, 20, 20};
  leaf.scale = Vec3(20, 20, 20);
  const auto lost = [&](float height) { // sương làm tấm đen sáng lên bao nhiêu
    view.pos = Vec3(0, height, 60);
    leaf.position = Vec3(0, height, 0);
    render.setLowFog(0, 5, 0);
    render.drawFrame();
    const int clear = brightnessOf(render, 25, 25, 35, 35);
    render.setLowFog(0, 5, 0.03f);
    render.drawFrame();
    return brightnessOf(render, 25, 25, 35, 35) - clear;
  };
  const int low = lost(0), high = lost(60);
  check("sương thấp: dày dưới thung lũng, trên cao thì trong", low > 100 * 60 && high < low / 10);
  render.setLowFog(0, 5, 0);

  // nhòe lúc lao nhanh: giữa hình giữ nguyên, tắt thì y như cũ
  render.drawFrame();
  const auto before = render.getFrameBuffer().getPixels();
  render.setRush(1);
  render.drawFrame();
  const bool centre = render.getFrameBuffer().at(SIZE / 2, SIZE / 2 + 3) == before[static_cast<size_t>(SIZE / 2 + 3) * SIZE + SIZE / 2];
  render.setRush(0);
  render.drawFrame();
  check("lao nhanh: giữa hình vẫn nét, tắt thì y như cũ", centre && before == render.getFrameBuffer().getPixels());
}

static void testBloom() {
  Render render(120, 120);
  render.setBackground({0, 0, 0});
  Model bulb(Vec3(), std::make_shared<Mesh>(Mesh::createSphere(0.3f, 16)));
  bulb.glow = 2;
  render.getShader().setDistantLight(DistantLight(Mat4::getRotationMatrix(Vec3(0, 0, 0)), 0, Vec3(1, 1, 1)));
  Camera view(Vec3(0, 0, 4), 0, 0, 0.1f, 50, 1, 1);
  render.getScene().set_camera(&view);
  render.getScene().addModel(&bulb);
  render.drawFrame();
  const auto plain = render.getFrameBuffer().getPixels();
  const int near = brightnessOf(render, 75, 55, 80, 65), far = brightnessOf(render, 0, 0, 6, 6);
  render.setBloom(0.6f);
  render.drawFrame();
  const int glowing = brightnessOf(render, 75, 55, 80, 65), mirrored = brightnessOf(render, 40, 55, 45, 65);
  check("quầng sáng: tỏa ra quanh bóng đèn, góc xa vẫn gần như đen", near == 0 && glowing > 50 * 20 && far == 0 && brightnessOf(render, 0, 0, 6, 6) < 36 * 3 * 12);
  check("quầng sáng: hai bên đều nhau", std::abs(glowing - mirrored) < glowing / 20);
  render.setBloom(0);
  render.drawFrame();
  check("quầng sáng: tắt thì hình y như chưa từng bật", plain == render.getFrameBuffer().getPixels());
  bulb.glow = 0.3f;
  render.setBloom(0.6f);
  render.drawFrame();
  check("quầng sáng: đèn mờ thì không tỏa", brightnessOf(render, 75, 55, 80, 65) == 0);

  // mắt quen dần
  render.setBloom(0);
  render.setBackground({12, 12, 12});
  bulb.glow = 0.1f;
  render.setEyeAdaptation(0.6f, 2);
  render.drawFrame();
  const float dark = render.getExposure();
  render.setBackground({250, 250, 250});
  render.drawFrame();
  const float still = render.getExposure();
  for (int i = 0; i < 30; i++)
    render.passTime(1 / 60.0f);
  render.drawFrame();
  const float halfway = render.getExposure();
  for (int i = 0; i < 600; i++)
    render.passTime(1 / 60.0f);
  render.drawFrame();
  const float bright = render.getExposure();
  check("mắt: chỗ tối thì hình được nâng sáng, chỗ sáng thì hạ xuống", dark > 1.5f && bright < 0.8f);
  check("mắt: đổi dần theo giờ trong game, đứng giờ thì đứng yên", still == dark && halfway < dark && halfway > bright);
  render.setBackground({12, 12, 12});
  render.resetEye();
  render.drawFrame();
  check("mắt: cắt cảnh thì quen ngay", std::abs(render.getExposure() - dark) < 0.01f);
}

static void testGpuTracer() {
  if (!PathTracer(true).isOnGpu()) {
    std::printf("[bỏ qua] máy này không có card màn hình phù hợp, không thử được bộ dò tia trên card\n");
    return;
  }
  // đủ mọi thứ một lúc: ảnh dán, lá thủng lỗ, kính mờ, thủy tinh, gương, vật phát sáng, đèn, sương, sao
  const auto picture = [](int kind) {
    std::vector<Texel> texels;
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++)
        texels.push_back({{static_cast<uint8_t>(90 + x * 20), static_cast<uint8_t>(200 - y * 20), 90},
                          static_cast<uint8_t>(kind == 0 || (x + y) % 3 ? 255 : kind == 1 ? 0 : 90)});
    Texture made(8, texels);
    if (kind == 0) // sàn gồ ghề
      made.setReliefFromImage(3);
    return std::make_shared<std::vector<Texture>>(1, std::move(made));
  };
  Render render(SIZE, SIZE);
  Scene &scene = render.getScene();
  setTimeOfDay(render, 20);
  std::deque<Model> all;
  const auto add = [&](Mesh mesh, const Vec3 &position, const Color &color) -> Model & {
    Model &model = all.emplace_back(position, std::make_shared<Mesh>(std::move(mesh)));
    model.color = color;
    scene.addModel(&model);
    return model;
  };
  add(Mesh::createBox(Vec3(20, 1, 20), 2), Vec3(0, -0.5f, 0), {220, 220, 220}).mesh->textures = picture(0);
  add(Mesh::createQuad(2, 2), Vec3(-2, 1, 0), {255, 255, 255}).mesh->textures = picture(1);
  add(Mesh::createQuad(2, 2), Vec3(2, 1, 0.5f), {255, 255, 255}).mesh->textures = picture(2);
  add(Mesh::createSphere(0.7f, 16), Vec3(-0.8f, 0.7f, 1.5f), {240, 250, 255}).refraction = 1.5f;
  add(Mesh::createSphere(0.7f, 16), Vec3(0.9f, 0.7f, 1.8f), {255, 210, 120}).gloss = 1;
  add(Mesh::createSphere(0.4f, 12), Vec3(0, 0.4f, 2.8f), {90, 120, 230}).gloss = 0.5f;
  add(Mesh::createBox(Vec3(0.3f, 0.3f, 0.3f)), Vec3(0, 2.5f, -1), {255, 200, 120}).glow = 1;
  PointLight lamp(Vec3(0, 2.5f, -1), 9, Vec3(1, 0.7f, 0.4f), 1.4f);
  SpotLight spot(Vec3(-3, 3, 3), Vec3(0.7f, -0.7f, -0.6f), 0.4f, 12, Vec3(0.6f, 0.8f, 1), 1.8f);
  scene.addLight(&lamp);
  scene.addLight(&spot);
  Camera view(Vec3(0, 1.8f, 6), 0, -0.15f, 0.1f, 100, 1, 1);

  const auto shoot = [&](bool gpu, bool smooth, int passes) {
    PathTracer tracer(gpu);
    tracer.settings.smooth = smooth;
    tracer.settings.aperture = 0.05f;
    tracer.settings.focus = 5;
    tracer.setScene(scene, render.getShader(), render.getSky(), 4, 30);
    tracer.traceExactly(view, SIZE, SIZE, passes);
    std::vector<Color> colors;
    for (int y = 0; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++)
        colors.push_back(tracer.colorAt(x, y));
    return colors;
  };
  const auto difference = [](const std::vector<Color> &a, const std::vector<Color> &b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); i++)
      sum += std::abs(a[i].r - b[i].r) + std::abs(a[i].g - b[i].g) + std::abs(a[i].b - b[i].b);
    return sum / (a.size() * 3);
  };
  const auto cpu = shoot(false, false, 48), gpu = shoot(true, false, 48), clean = shoot(true, false, 3000);
  check("card màn hình và CPU ra cùng một hình", difference(cpu, gpu) < 1);
  check("cảnh toàn kính, lá, gương: khử nhiễu không được làm hình tệ đi",
        difference(shoot(true, true, 64), clean) < difference(shoot(true, false, 64), clean) * 1.25);
  check("dồn nhiều lượt thì khử nhiễu không còn làm sai hình", difference(shoot(true, true, 3000), clean) < 0.5);

  // cảnh bình thường: sàn, tường, quả cầu dưới nắng
  Render plain(SIZE, SIZE);
  setTimeOfDay(plain, 9);
  std::deque<Model> things;
  const auto put = [&](Mesh mesh, const Vec3 &position, const Color &color) {
    things.emplace_back(position, std::make_shared<Mesh>(std::move(mesh))).color = color;
    plain.getScene().addModel(&things.back());
  };
  put(Mesh::createBox(Vec3(20, 1, 20)), Vec3(0, -0.5f, 0), {200, 200, 200});
  put(Mesh::createBox(Vec3(0.4f, 4, 8)), Vec3(2.4f, 2, 0), {220, 60, 50});
  put(Mesh::createSphere(1, 24), Vec3(-0.5f, 1, 1), {90, 140, 220});
  // camera bay tới dần rồi dừng đúng chỗ cũ. frames = 0 là đứng yên từ đầu.
  const auto fly = [&](bool smooth, int frames, int passes) {
    PathTracer tracer(true);
    tracer.settings.smooth = smooth;
    tracer.setScene(plain.getScene(), plain.getShader(), plain.getSky(), 0, 0);
    for (int i = frames; i >= 0; i--) {
      Camera eye = view;
      eye.pos = view.pos + Vec3(i * 0.03f, 0, 0);
      tracer.traceExactly(eye, SIZE, SIZE, passes);
    }
    std::vector<Color> colors;
    for (int y = 0; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++)
        colors.push_back(tracer.colorAt(x, y));
    return colors;
  };
  const auto truth = fly(false, 0, 3000);
  const double raw = difference(fly(false, 0, 2), truth), soft = difference(fly(true, 0, 2), truth),
               flying = difference(fly(true, 30, 2), truth);
  std::printf("        sai số: thô %.2f, khử nhiễu %.2f, đang bay %.2f\n", raw, soft, flying);
  check("khử nhiễu bớt được nhiều sai số", soft < raw * 0.6);
  check("camera đang bay thì dùng lại được khung trước", flying < raw * 0.4);
}

// Cảnh động đậy nhiều khung liền: thêm, xóa, dời vật, nhân vật cử động, đổi màu, thay lưới. Cảnh
// trên card sau từng ấy lần sửa phải cho ra hình y như gửi mới từ đầu.
static void testLiveWorld() {
  const auto card = GpuTracer::create();
  if (!card)
    return;
  Render render(SIZE, SIZE);
  Scene &scene = render.getScene();
  setTimeOfDay(render, 10);
  const Camera view(Vec3(0, 2.5f, 7), 0, -0.25f, 0.1f, 100, 1, 1);
  Model floor(Vec3(0, -0.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(20, 1, 20), 2)));
  scene.addModel(&floor);
  AnimatedModel knight(loadModelFile(KNIGHT_FILE));
  knight.play("Running_A", 0);
  knight.addTo(scene);
  const auto box = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  std::deque<Model> things;
  PointLight lamp(Vec3(0, 3, 2), 8, Vec3(1, 0.6f, 0.3f), 1.2f);
  scene.addLight(&lamp);
  GpuWorld world;
  const auto shoot = [&](GpuTracer &tracer, GpuWorld &source) {
    tracer.setWorld(source);
    GpuView look = GpuView::from(view, SIZE, SIZE);
    look.smooth = false;
    look.live = true;
    tracer.submit(look, 10, 8);
    tracer.fetch();
  };
  const auto colors = [&](const GpuTracer &tracer) {
    std::vector<Color> out;
    for (int y = 0; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++)
        out.push_back(tracer.colorAt(x, y));
    return out;
  };
  double worst = 0;
  int compared = 0;
  bool quiet = false;
  for (int step = 0; step < 90; step++) {
    if (step < 80) {
      knight.position = Vec3(std::sin(step * 0.1f) * 2, 0, 1);
      knight.orientation = Quat::around(Vec3(0, 1, 0), step * 0.05f);
      knight.update(1 / 60.0f);
      if (step % 9 == 0) {
        Model &thing = things.emplace_back(Vec3(step * 0.05f - 2, 0.5f, -1 - step * 0.02f), box);
        thing.color = {static_cast<uint8_t>(step * 3), 200, 90};
        scene.addModel(&thing);
      }
      if (step % 25 == 24)
        things.pop_front(); // tự rời khỏi cảnh
      for (size_t i = 0; i < things.size(); i++)
        things[i].position.y = 0.5f + std::abs(std::sin(step * 0.2f + i));
      if (step == 40)
        things.back().mesh = std::make_shared<Mesh>(Mesh::createSphere(0.6f, 16));
      if (step == 50)
        things.back().color = {255, 0, 0};
      lamp.setPosition(Vec3(std::cos(step * 0.1f), 3, 2));
    }
    world.update(scene, render.getShader(), render.getSky(), 0, 0);
    shoot(*card, world);
    quiet = !world.changed;
    if (step % 7 == 6) {
      // so với gửi mới hoàn toàn, bắn cùng dãy số ngẫu nhiên
      const auto again = GpuTracer::create();
      GpuWorld clean;
      clean.update(scene, render.getShader(), render.getSky(), 0, 0);
      shoot(*again, clean);
      const auto same = GpuTracer::create();
      world.nodes.all = world.facets.all = world.oldFacets.all = world.details.all = world.looks.all = world.lamps.all =
          world.images.all = world.texels.all = true;
      shoot(*same, world);
      const auto a = colors(*again), b = colors(*same);
      double sum = 0;
      for (size_t i = 0; i < a.size(); i++)
        sum += std::abs(a[i].r - b[i].r) + std::abs(a[i].g - b[i].g) + std::abs(a[i].b - b[i].b);
      worst = (std::max)(worst, sum / (a.size() * 3));
      compared++;
    }
  }
  check("cảnh sửa dần qua nhiều khung vẫn y như gửi mới từ đầu", compared > 10 && worst < 0.5);
  check("mọi thứ đứng yên thì báo là không đổi, để còn cộng dồn", quiet);

  // quả cầu đỏ lăn ngang, bóng chạy theo. Khung cuối phải gần với hình sạch của đúng khung đó.
  Render plain(SIZE, SIZE);
  setTimeOfDay(plain, 9);
  Model ground(Vec3(0, -0.5f, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(20, 1, 20))));
  Model ball(Vec3(), std::make_shared<Mesh>(Mesh::createSphere(0.8f, 20)));
  ball.color = {220, 40, 40};
  plain.getScene().addModel(&ground);
  plain.getScene().addModel(&ball);
  const auto roll = [&](bool smooth, bool still) {
    const auto tracer = GpuTracer::create();
    GpuWorld stage;
    for (int i = still ? 40 : 0; i <= 40; i++) {
      ball.position = Vec3(-3 + i * 0.08f, 0.8f, 1);
      stage.update(plain.getScene(), plain.getShader(), plain.getSky(), 0, 0);
      tracer->setWorld(stage);
      GpuView look = GpuView::from(view, SIZE, SIZE);
      look.smooth = smooth;
      look.live = !still;
      for (int k = 0; k < (still ? 300 : 1); k++) // hình sạch thì bắn thật nhiều
        tracer->submit(look, 10, still ? 8 : 3);
      tracer->fetch();
    }
    return colors(*tracer);
  };
  const auto apart = [](const std::vector<Color> &a, const std::vector<Color> &b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); i++)
      sum += std::abs(a[i].r - b[i].r) + std::abs(a[i].g - b[i].g) + std::abs(a[i].b - b[i].b);
    return sum / (a.size() * 3);
  };
  const auto truth = roll(false, true);
  const double moving = apart(roll(true, false), truth), rough = apart(roll(false, false), truth);
  std::printf("        quả cầu đang lăn: chưa khử nhiễu %.2f, khử nhiễu %.2f\n", rough, moving);
  check("vật đang chạy không kéo vệt, bóng theo kịp", moving < 3);
}

static std::string readAll(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  std::stringstream text;
  text << stream.rdbuf();
  return text.str();
}

static void testLog() {
  const TempFolder temp;
  Log::openFile(temp.path / "nhật ký.txt");
  Log::clear();
  Log::info("mở game");
  for (int i = 0; i < 5; i++)
    Log::warn("thiếu ảnh");
  const int line = __LINE__ + 1;
  Log::error("hỏng rồi");
  const auto entries = Log::getEntries();
  check("nhật ký gộp dòng lặp, nhớ đúng file và dòng",
        entries.size() == 3 && entries[1].count == 5 && Log::count(LogLevel::WARN) == 5 &&
            entries[2].line == line && entries[2].file == "engine_tests.cpp");
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; t++)
    threads.emplace_back([t] {
      for (int i = 0; i < 1000; i++)
        Log::info("luồng " + std::to_string(t) + " dòng " + std::to_string(i));
    });
  for (std::thread &thread : threads)
    thread.join();
  check("nhiều luồng ghi một lúc, chỉ giữ 2000 dòng gần nhất",
        Log::getEntries().size() == 2000 && Log::count(LogLevel::INFO) == 4001);
  Log::openFile(temp.path / "nhật ký.txt");
  const std::string before = readAll(temp.path / "nhật ký-truoc.txt");
  check("ghi ra file, giữ lại file của lần trước",
        before.find("[LỖI ] hỏng rồi  (engine_tests.cpp:" + std::to_string(line) + ")") != std::string::npos &&
            before.find("lặp lại 5 lần") != std::string::npos);
  Log::openFile(temp.path / "khac" / "khong-co-thu-muc.txt"); // trả file ra để xóa được
  Log::clear();
}

// ---- cố tình làm sập, chạy trong một chương trình con
#pragma optimize("", off)
__declspec(noinline) static void breakMemory(int *nowhere) { *nowhere = 7; }

__declspec(noinline) static int fallForever(int depth) {
  volatile char room[4096] = {};
  return fallForever(depth + 1) + room[depth % 4096];
}
#pragma optimize("", on)

static int crashOnPurpose(const std::string &kind, const std::filesystem::path &folder) {
  Log::openFile(folder / "log.txt");
  installCrashHandler(folder, false);
  if (kind == "memory")
    breakMemory(nullptr);
  if (kind == "stack")
    return fallForever(0);
  if (kind == "abort")
    std::abort();
  if (kind == "twice") {
    int *number = new int[64];
    delete[] number;
    delete[] number;
  }
  if (kind == "outside") {
    std::vector<int> three(3);
    return three[folder.string().size()]; // số phần tử tính lúc chạy, để trình biên dịch không biết trước
  }
  if (kind == "thread")
    std::thread([] { throw std::runtime_error("lỗi ở luồng phụ"); }).join();
  throw std::runtime_error("không ai bắt tôi");
}

__declspec(noinline) static void openEmptyBag(int slot) {
  if (slot > 10)
    throw std::runtime_error("túi chỉ có 10 chỗ");
}

static void testThrowPlace() {
  const TempFolder temp;
  installCrashHandler(temp.path, false);
  std::string place;
  try {
    openEmptyBag(static_cast<int>(temp.path.string().size()) + 11);
  } catch (const std::exception &) {
    place = describeLastThrow();
  }
  check("bắt được lỗi thì vẫn biết nó ném ra từ dòng nào", place.find("engine_tests.cpp:") != std::string::npos &&
                                                             place.find("testThrowPlace") != std::string::npos);
}

static void testPick() {
  Model front(Vec3(0, 0, 0), cubeMesh()), back(Vec3(0, 0, -5), cubeMesh()), hidden(Vec3(0, 0, 2), cubeMesh());
  hidden.visible = false;
  Scene scene;
  for (Model *model : {&back, &hidden, &front})
    scene.addModel(model);
  const Camera eye(Vec3(0, 0, 5), 0, 0, 0.1f, 100, 1, 1);
  const auto center = pickModel(scene, eye.pos, rayThrough(eye, 0, 0));
  const auto corner = pickModel(scene, eye.pos, rayThrough(eye, 0.98f, 0.98f));
  check("bấm chuột trúng vật gần nhất đang hiện", center && center->model == &front && !corner);
  const auto box = boundsOf(front);
  check("rayThrough đi qua đúng điểm đã vẽ", box && closeTo(rayThrough(eye, 1, 0), Vec3(std::sin(0.5f), 0, -std::cos(0.5f)), 1e-4f));
}

static std::string programPath;

static void testCrash() {
  const TempFolder temp;
  const auto crash = [&](const char *kind) {
    const auto folder = temp.path / kind;
    std::filesystem::create_directories(folder);
    const std::string where = folder.string();
    const auto code = _spawnl(_P_WAIT, programPath.c_str(), "engine_tests", "--crash", kind,
                              ("\"" + where + "\"").c_str(), nullptr);
    std::error_code ignored;
    return code == 3 && std::filesystem::file_size(folder / "sap.dmp", ignored) > 1000 ? readAll(folder / "log.txt")
                                                                                       : std::string();
  };
  const std::string memory = crash("memory");
  check("sập vì đụng bộ nhớ cấm: ghi đúng tên hàm và file",
        memory.find("GAME SẬP: ghi vào vùng nhớ") != std::string::npos &&
            memory.find("0. breakMemory  engine_tests.cpp:") != std::string::npos);
  check("lỗi không ai bắt: ghi lại lời nhắn", crash("throw").find("không ai bắt tôi") != std::string::npos &&
                                                  crash("thread").find("lỗi ở luồng phụ") != std::string::npos);
  check("tràn ngăn xếp và tự dừng cũng ghi được",
        crash("stack").find("fallForever") != std::string::npos && crash("abort").find("tự dừng") != std::string::npos);
  check("xóa một thứ hai lần cũng ghi được", crash("twice").find("GAME SẬP: bộ nhớ bị ghi đè") != std::string::npos);
  check("đọc quá cuối danh sách thì dừng ngay, chỉ đúng hàm", crash("outside").find("crashOnPurpose  engine_tests.cpp:") != std::string::npos);
}

static void testMaterials() {
  Assets assets(std::filesystem::temp_directory_path());
  MaterialLibrary library(assets);
  const auto gold = library.create("vàng", {{255, 200, 80}, 1});
  check("trùng tên thì tự thêm số", library.create("vàng")->name == "vàng 2");

  Model a, b(Vec3(1, 0, 0), std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1))));
  a.mesh = b.mesh;
  a.color = {1, 2, 3};
  a.material = b.material = gold;
  gold->color = {10, 20, 30};
  check("sửa một vật liệu thì mọi vật dùng nó đổi theo",
        a.getColor(0) == Color{10, 20, 30} && b.getColor(0) == Color{10, 20, 30} && a.getLook().gloss == 1);
  a.material = nullptr;
  check("bỏ vật liệu thì về màu riêng", a.getColor(0) == Color{1, 2, 3});

  library.setImage(*library.find("vàng 2"), "khong-co-anh.png");
  const Data saved = library.toData();
  gold->color = {0, 0, 0};
  library.create("thừa");
  library.fromData(Data::fromText(saved.toText()));
  check("lưu và mở lại kho, vật liệu đang dùng được sửa tại chỗ",
        library.getAll().size() == 2 && library.find("vàng") == gold && gold->color == Color{10, 20, 30} &&
            library.find("vàng 2")->image == "khong-co-anh.png");
  Log::clear();
  const bool pink = library.get("không có")->color == Color{255, 0, 200};
  check("thiếu vật liệu thì ghi lỗi và tô màu hồng", pink && Log::count(LogLevel::FAIL) == 1);
}

static void testStage() {
  Render render(SIZE, SIZE);
  Assets assets(std::filesystem::path(KNIGHT_FILE).parent_path());
  MaterialLibrary materials(assets);
  materials.create("gỗ", {{150, 100, 60}});
  Stage stage(render, assets, materials);
  StageObject &table = stage.add(StageKind::BOX, "bàn");
  table.model.position = Vec3(1, 2, 3);
  table.model.scale = Vec3(2, 0.5f, 1);
  table.model.material = materials.find("gỗ");
  table.body = StageBody::FIXED;
  StageObject &lamp = stage.add(StageKind::SPOT, "đèn bàn");
  lamp.model.attachTo(table.model);
  lamp.model.position = Vec3(0.5f, 1, 0);
  lamp.model.orientation = Quat::around(Vec3(1, 0, 0), -1.5707963f); // -z quay xuống đất
  StageObject &knight = stage.add(StageKind::FIGURE, "lính");
  stage.setFile(knight, "knight.glb");
  knight.clip = "Idle";
  stage.add(StageKind::PARTICLES, "lửa");
  stage.setEnvironment({20, 10, 50, 0.5f});
  stage.update(0.1f);
  check("đèn đi theo vật nó gắn vào", closeTo(lamp.light->getPosition(), Vec3(2, 2.5f, 3), 1e-3f) &&
                                          closeTo(lamp.light->getAim(), Vec3(0, -1, 0), 1e-3f));

  const std::string text = stage.toData().toText();
  Render other(SIZE, SIZE);
  Stage copy(other, assets, materials);
  copy.fromData(Data::fromText(text));
  const StageObject *read = copy.find("đèn bàn");
  check("lưu màn rồi mở lại y nguyên",
        copy.toData().toText() == text && read && read->model.getParent() == &copy.find("bàn")->model &&
            copy.find("lính")->figure && copy.getEnvironment() == stage.getEnvironment() &&
            other.getScene().get_models().size() == render.getScene().get_models().size() &&
            other.getScene().get_lights().size() == 1 && other.getScene().get_particles().size() == 1);

  StageObject &twin = stage.duplicate(table.id);
  check("nhân đôi chép cả con", twin.model.name == "bàn 2" && twin.model.getChildren().size() == 1 &&
                                    stage.getObjects().size() == 6 && stage.find("đèn bàn 2"));
  stage.remove(twin.id);
  check("xóa thì con mất theo, cảnh cũng sạch",
        stage.getObjects().size() == 4 && render.getScene().get_lights().size() == 1);
  check("tìm ra vật từ một mảnh của nhân vật",
        stage.ownerOf(&knight.figure->getParts()[3]) == &knight && !stage.ownerOf(nullptr));

  PhysicsWorld world;
  StageObject &ball = stage.add(StageKind::BALL, "bóng");
  ball.model.position = Vec3(1, 8, 3);
  ball.body = StageBody::FREE;
  const auto bodies = addStage(world, stage);
  for (int i = 0; i < 240; i++)
    world.step(1 / 60.0f);
  check("bóng của màn rơi xuống nằm trên bàn", bodies.size() == 2 && std::abs(ball.model.position.y - 2.75f) < 0.05f);
  ball.model.position = Vec3(20, 5, 0);
  world.step(1 / 60.0f);
  check("kéo vật bằng tay thì thân vật lý theo", std::abs(world.getPosition(bodies.at(ball.id)).x - 20) < 0.1f);
  stage.remove(ball.id);
  world.step(1 / 60.0f); // vật đã bị hủy, không được đụng vào nữa

  Log::clear();
  copy.fromData(Data::fromText(R"({"objects":[{"id":1,"kind":"box","name":"a","parent":2,"material":"mất"},
      {"id":2,"kind":"la","name":"b","parent":1},{"id":2,"kind":"figure","file":"khong.glb","parent":9}]})"));
  check("file màn sai chỗ nào ghi chỗ đó, vẫn mở được phần còn lại",
        copy.getObjects().size() == 3 && Log::count(LogLevel::FAIL) == 2 && Log::count(LogLevel::WARN) == 3);
}

static void testSettings() {
  Settings s;
  s.volume = 0.3f;
  s.width = 320, s.height = 180;
  s.rayTraced = true;
  s.photoGpu = false;
  s.aperture = 0.4f;
  s.lens = true;
  const Settings back = Settings::fromData(Data::fromText(s.toData().toText()));
  check("cài đặt lưu rồi đọc lại đúng, riêng ống kính, độ phân giải, path tracing thì lúc mới mở luôn về mặc định",
        back.volume == 0.3f && back.width == 0 && !back.rayTraced && !back.photoGpu && back.aperture == 0.4f && !back.lens);
  const Settings odd = Settings::fromData(Data::fromText(R"({"volume":99,"focus":-5,"aperture":"to"})"));
  check("file cài đặt sai số thì kẹp lại cho dùng được",
        odd.volume == 1 && odd.focus == 0.1f && odd.aperture == 0.16f);
}

static void runAll() {
  testSettings();
  testLog();
  testCrash();
  testThrowPlace();
  testPick();
  testMaterials();
  testStage();
  testPathTracer();
  testGpuTracer();
  testLiveWorld();
  testCanvas();
  testFont();
  testAudio();
  testMembership();
  testFamily();
  testTimers();
  testData();
  testAssets();
  testParticles();
  testDebugLines();
  testAnimation();
  testModelFile();
  testScene();
  testLighting();
  testOcclusion();
  testShadow();
  testTexture();
  testSeeThrough();
  testImageFile();
  testCurves();
  testFixedStep();
  testProfiler();
  testStats();
  testColor();
  testRelief();
  testStillShadow();
  testAir();
  testBloom();
  testNoHoles();
  testSharedEdge();
  testTerminal();
  testCaptions();
  testDottedCaptions();
  testMatters();
  testInput();
  testRaycast();
  testLamps();
  testDay();
  testParallel();
  testSpot();
  testLampShadow();
  testBounce();
  testCulling();
  testWorldModels();
  testResize();
  testBigFloor();
  testBody();
  testPhysics();
  testCharacter();
  testCamera();
  testCameraWalls();
  testLines();
}

int main(int argc, char **argv) {
  if (argc == 4 && std::string(argv[1]) == "--crash")
    return crashOnPurpose(argv[2], argv[3]);
  programPath = std::filesystem::absolute(argv[0]).string();
  std::setvbuf(stdout, nullptr, _IONBF, 0); // sập giữa chừng thì vẫn thấy bài nào chạy cuối
  try {
    runAll();
  } catch (const std::exception &error) {
    std::printf("[HỎNG] dừng giữa chừng: %s\n", error.what());
    failures++;
  }
  std::printf(failures ? "\n%d bài hỏng\n" : "\nTất cả đều đạt\n", failures);
  return failures != 0;
}
