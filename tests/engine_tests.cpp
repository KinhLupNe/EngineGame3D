// Bài thử cho engine, chạy bằng: build.cmd test
#include "engine/platform/FixedStep.h"
#include "engine/render/Render.h"
#include <cstdio>
#include <iostream>
#include <memory>

static int failures = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "[ok]  " : "[HỎNG]", name);
  if (!ok)
    failures++;
}

// nuốt phần Render::present in ra màn hình
struct NullBuffer : std::streambuf {
  int overflow(int c) override { return c; }
  std::streamsize xsputn(const char *, std::streamsize n) override { return n; }
};

using Image = std::vector<std::vector<char>>;
static const int SIZE = 60;
static Camera camera(Vec3(0, 0, 5), 0, 0, 0.5f, 100.0f, 1.0f, 3.14159f / 3);

static Image draw(const std::vector<Model *> &models) {
  Render render(SIZE, SIZE);
  render.getScene().set_camera(&camera);
  for (Model *model : models)
    render.getScene().addModel(model);
  render.present();
  return render.getFrameBuffer().t_buffer();
}

static char center(const Image &image) { return image[SIZE / 2 + 2][SIZE / 2 + 2]; }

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
  render.present();
  check("xóa một vật, vật còn lại vẽ đúng",
        render.getFrameBuffer().t_buffer() == draw({&triangle}));

  Model empty(Vec3(0, 0, 0));
  check("vật chưa có lưới không làm sập", draw({&empty}) == draw({}));

  const Image before = draw({&cube});
  cube.mesh->indices.resize(6);
  check("sửa lưới là thấy ngay trên hình", draw({&cube}) != before);
}

static void testLighting() {
  const float quarter = 3.14159265f / 2;
  Model cube(Vec3(0, 0, 0), cubeMesh());
  const char expected = center(draw({&cube}));
  bool same = expected != ' ';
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
        center(draw({&built})) != ' ' && center(draw({&scaled})) == center(draw({&built})));

  FragmentShader shader;
  shader.getDistantLight().setDir(Vec3(0, 0, 1));
  shader.getFragmentPayLoad() = FragmentPayLoad(Vec3(0, 0, 1), 0, Vec3(), Vec3());
  check("mặt sáng tối đa dùng ký tự sáng nhất", shader.shade() == '@');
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

int main() {
  NullBuffer null;
  std::streambuf *console = std::cout.rdbuf(&null);
  testScene();
  testLighting();
  testFixedStep();
  std::cout.rdbuf(console);
  std::printf(failures ? "\n%d bài hỏng\n" : "\nTất cả đều đạt\n", failures);
  return failures != 0;
}
