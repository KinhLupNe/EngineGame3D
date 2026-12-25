/**
 * Dựng lại cảnh đầu tiên của engine, tháng 8/2025: chữ HUST bằng khối tím treo giữa nền đen, một khối lập
 * phương bay vòng quanh. Bản đồ khối, chỗ đặt mắt, hướng đèn, đường bay lấy đúng số trong mã hồi đó
 * (commit 691eeee), ảnh gốc là assets/demo.jpg. Khác ngày xưa: giờ bấm được F1, F2, F6.
 */
#include "engine/app/Game.h"
#include "engine/platform/AssetPath.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <stdexcept>

static const Color PURPLE{228, 39, 255}; // màu chữ tím của Command Prompt (136, 23, 152), kéo sáng hết mức

class HustGoc : public Game {
private:
  struct Shot { // một góc máy
    Vec3 place;
    float yaw, pitch;
  };
  // số đọc từ cửa sổ PSLogger trong hai tấm ảnh chụp ngày 7/8/2025 và khung đầu của clip ngày 8/8/2025
  static constexpr int SHOTS = 3;
  const std::array<Shot, SHOTS> shots = {{{Vec3(-1.333373f, 9.599999f, 9.452485f), -0.5652f, -0.5966f},
                                          {Vec3(9.963075f, 11.199998f, 17.613113f), 0.0314f, -0.5652f},
                                          {Vec3(20.154488f, 13.999995f, 13.443338f), 0.8164f, -0.7222f}}};

  Camera camera;
  std::deque<Model> blocks; // cảnh giữ địa chỉ của từng model
  Model cube;
  float angle = 0;

  void look(const Shot &shot) {
    camera.pos = shot.place;
    camera.yaw = shot.yaw;
    camera.pitch = shot.pitch;
  }

  void dress(Model &model) const {
    model.color = PURPLE;
    model.matter = Matter::CLASSIC;
  }

  void moveCube() {
    angle = std::fmod(angle + 0.02f, 6.28f);
    cube.rotation = cube.rotation + Vec3(0.03f, 0.03f, 0.03f);
    cube.position = Vec3(8 + std::cos(angle) * 12, 3 + std::sin(angle) * 8, 3);
  }

public:
  void start(Engine &engine) override {
    engine.actions.add("tới trước", {Key::W});
    engine.actions.add("lùi lại", {Key::S});
    engine.actions.add("sang trái", {Key::A});
    engine.actions.add("sang phải", {Key::D});
    engine.actions.add("bay lên", {Key::Space});
    engine.actions.add("bay xuống", {Key::Shift});
    engine.actions.add("bay nhanh", {Key::Ctrl});
    engine.shortcuts = {{"1, 2, 3", "ba góc máy ngày xưa"}, {"Chuột, mũi tên", "nhìn quanh"}};

    Render &render = engine.render;
    render.setBackground({0, 0, 0});
    render.setShadows(1024, 40);
    DistantLight &sun = render.getShader().getDistantLight();
    sun.setDir(Vec3(0.5f, 0.5f, 1));
    sun.setColor(Vec3(1, 1, 1));
    sun.setIntensity(1.06f);
    const Vec3 dim(0.35f, 0.35f, 0.35f); // ra chừng một phần mười ánh sáng thật, đúng bằng hệ số 0.1 hồi đó
    render.getShader().setAmbientLight(AmbientLight(dim, dim));
    render.setSkyOcclusion(false);

    camera = Camera(Vec3(), 0, 0, 0.1f, 120, engine.getAspect(), 3.14f / 3);
    render.getScene().set_camera(&camera);
    const auto wanted = engine.option("--goc"); // --goc=2: mở ra ở góc máy thứ hai
    look(shots[wanted ? std::clamp(std::atoi(wanted->c_str()), 1, SHOTS) - 1 : 0]);

    const auto box = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    std::ifstream map(assetPath("worldMap.txt"));
    for (int x, y, z, kind; map >> x >> y >> z >> kind;) {
      Model &block = blocks.emplace_back(Vec3(x + 0.5f, y + 0.5f, z + 0.5f), box);
      block.name = "khối chữ";
      dress(block);
    }
    if (blocks.empty())
      throw std::runtime_error("Không đọc được bản đồ worldMap.txt");
    cube = Model(Vec3(10, 8, 3), box);
    cube.name = "khối bay";
    cube.scale = Vec3(1.5f, 1.5f, 1.5f);
    cube.rotation = Vec3(3.14f / 8, 3.14f / 10, 3.14f / 12);
    dress(cube);
    for (Model &block : blocks)
      render.getScene().addModel(&block);
    render.getScene().addModel(&cube);
  }

  void update(Engine &engine) override {
    moveCube();
    const Input &input = engine.input;
    static const Key NUMBERS[SHOTS] = {Key::Num1, Key::Num2, Key::Num3};
    for (int i = 0; i < SHOTS; i++)
      if (input.wasPressed(NUMBERS[i]))
        look(shots[i]);
    const auto axis = [&](const char *positive, const char *negative) {
      return static_cast<float>(engine.actions.isDown(positive) - engine.actions.isDown(negative));
    };
    const auto arrows = [&](Key positive, Key negative) { return static_cast<float>(input.isDown(positive) - input.isDown(negative)); };
    camera.yaw -= input.getMouseX() * 0.003f + arrows(Key::Right, Key::Left) * 0.02f;
    camera.pitch = std::clamp(camera.pitch - input.getMouseY() * 0.003f + arrows(Key::Up, Key::Down) * 0.02f, -1.5f, 1.5f);
    const Vec3 way = camera.getForward() * axis("tới trước", "lùi lại") + camera.getRight() * axis("sang phải", "sang trái") +
                     Vec3(0, 1, 0) * axis("bay lên", "bay xuống");
    camera.pos = camera.pos + way * ((engine.actions.isDown("bay nhanh") ? 16.0f : 6.0f) * engine.step);
    engine.stats.set("đứng ở", camera.pos);
    engine.stats.set("yaw", camera.yaw);
    engine.stats.set("pitch", camera.pitch);
  }
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"HUST 2025";
  config.saveName = "hust_goc";
  return runGame(argc, argv, config, std::make_unique<HustGoc>());
}
