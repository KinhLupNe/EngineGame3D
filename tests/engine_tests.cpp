// Bài thử cho engine, chạy bằng: build.cmd test
#include "engine/physics/Body.h"
#include "engine/platform/FixedStep.h"
#include "engine/platform/Input.h"
#include "engine/platform/TerminalDisplay.h"
#include "engine/platform/ImageFile.h"
#include "engine/render/DayCycle.h"
#include "engine/render/Rasterization.h"
#include "engine/render/Render.h"
#include "modules/voxel/Raycast.h"
#include "modules/voxel/WorldMesh.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>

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

using Image = std::vector<Pixel>;
static const int SIZE = 60;
static Camera camera(Vec3(0, 0, 5), 0, 0, 0.5f, 100.0f, 1.0f, 3.14159f / 3);

static Image draw(const std::vector<Model *> &models) {
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  for (Model *model : models)
    render.getScene().addModel(model);
  render.drawFrame();
  return render.getFrameBuffer().getPixels();
}

static Pixel center(const Image &image) { return image[SIZE / 2 * SIZE + SIZE / 2]; }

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

  const Image before = draw({&cube});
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
    const Image image = draw({&ball});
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
  check("bản thu nhỏ là trung bình của ảnh gốc",
        t.getLevelCount() == 2 && t.sample(0, 0, 1).color == Color{128, 128, 128});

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
  const Image empty = render.getFrameBuffer().getPixels();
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
  check("khựng 3 giây không chạy đuổi theo", during == 5 && after <= 1);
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

  FrameBuffer bright(2, 2);
  bright.clear({0, 0, 0});
  for (int i = 0; i < 4; i++)
    bright.set(i % 2, i / 2, Pixel({255, 255, 255}, 255));
  const std::string ascii = TerminalEncoder().encode(bright, 2, 1, TerminalMode::ASCII);
  check("terminal: sáng nhất là ký tự @", ascii.find("@@") != std::string::npos);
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
  const PointLight lamp(Vec3(4.5f, 1.5f, 4.5f), 5, Vec3(1, 1, 1));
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
  const Image dull = draw({&ball});
  ball.gloss = 0.8f;
  const Image shiny = draw({&ball});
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
        input.wasPressed(Key::Space) && !input.isDown(Key::Space));

  input.moveMouse(3, -2);
  input.moveMouse(4, 1);
  const bool summed = input.getMouseX() == 7 && input.getMouseY() == -1;
  input.endStep();
  check("chuột cộng dồn rồi về 0 sau mỗi bước", summed && input.getMouseX() == 0);

  input.releaseAll();
  check("mất cửa sổ thì nhả hết phím", !input.isDown(Key::W) && !input.isDown(Key::D));
}

int main() {
  testScene();
  testLighting();
  testOcclusion();
  testShadow();
  testTexture();
  testSeeThrough();
  testImageFile();
  testCurves();
  testFixedStep();
  testColor();
  testNoHoles();
  testSharedEdge();
  testTerminal();
  testInput();
  testRaycast();
  testLamps();
  testDay();
  testBody();
  testLines();
  std::printf(failures ? "\n%d bài hỏng\n" : "\nTất cả đều đạt\n", failures);
  return failures != 0;
}
