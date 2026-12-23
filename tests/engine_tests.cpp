// Bài thử cho engine, chạy bằng: build.cmd test
#include "engine/platform/FixedStep.h"
#include "engine/platform/Input.h"
#include "engine/platform/TerminalDisplay.h"
#include "engine/render/Rasterization.h"
#include "engine/render/Render.h"
#include "engine/voxel/WorldMesh.h"
#include <cstdio>
#include <memory>

static int failures = 0;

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
  shader.getFragmentPayLoad() = FragmentPayLoad(Vec3(0, 0, 1), 0, Vec3(), Vec3());
  check("mặt đối diện đèn sáng tối đa", shader.shade() == Vec3(1, 1, 1));
  shader.getFragmentPayLoad().normal = Vec3(0, 0, -1);
  shader.setAmbientLight(AmbientLight(1, Vec3(1, 1, 1), Vec3(0.5f, 0.5f, 0.5f)));
  check("mặt khuất vẫn đủ ánh sáng nền", shader.shade() == Vec3(0.5f, 0.5f, 0.5f));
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

  World world(3, 3, 3);
  world.setBlock(1, 1, 1, BlockType::GRASS);
  const Mesh grass = buildWorldMesh(world);
  int top = 0, side = 0;
  for (const Color &color : grass.triangleColors) {
    top += color == blockColor(BlockType::GRASS, true);
    side += color == blockColor(BlockType::GRASS, false);
  }
  check("khối cỏ: 2 tam giác trên xanh, 10 tam giác còn lại nâu", top == 2 && side == 10);
  world.setBlock(2, 1, 1, BlockType::STONE);
  check("hai khối sát nhau bỏ mặt chung", buildWorldMesh(world).indices.size() == 2 * 5 * 6);
}

// Tường kín chụp từ nhiều góc: điểm nền nằm lọt giữa bốn điểm tường là lỗ thủng.
static void testNoHoles() {
  World world(12, 12, 1);
  for (int x = 0; x < 12; x++)
    for (int y = 0; y < 12; y++)
      world.setBlock(x, y, 0, BlockType::BRICK);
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
  const auto draw = [&](int x, int y, float) { count[y * 16 + x]++; };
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

  frame.plot(0, 3, 0.5f, Pixel({255, 0, 0}, 255)); // góc trên bên trái
  const std::string changed = encoder.encode(frame, 4, 2, TerminalMode::COLOR);
  check("terminal: chỉ gửi ô vừa đổi",
        changed == "\x1b[1;1H\x1b[48;2;10;20;30m\x1b[38;2;255;0;0m\xe2\x96\x80\x1b[0m");

  FrameBuffer bright(2, 2);
  bright.clear({0, 0, 0});
  for (int i = 0; i < 4; i++)
    bright.plot(i % 2, i / 2, 0.5f, Pixel({255, 255, 255}, 255));
  const std::string ascii = TerminalEncoder().encode(bright, 2, 1, TerminalMode::ASCII);
  check("terminal: sáng nhất là ký tự @", ascii.find("@@") != std::string::npos);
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
  testFixedStep();
  testColor();
  testNoHoles();
  testSharedEdge();
  testTerminal();
  testInput();
  std::printf(failures ? "\n%d bài hỏng\n" : "\nTất cả đều đạt\n", failures);
  return failures != 0;
}
