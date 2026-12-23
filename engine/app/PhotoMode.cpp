#include "engine/app/PhotoMode.h"
#include <algorithm>

void PhotoMode::enter(Engine &engine) {
  Scene &scene = engine.render.getScene();
  if (active || !scene.get_camera())
    return;
  active = true;
  gameCamera = scene.get_camera();
  camera = *gameCamera;
  scene.set_camera(&camera);
  lens = false;
  wasSilent = engine.audio.isPaused();
  engine.audio.setPaused(true);
  engine.render.startPhoto(!engine.option("--cpu"));
}

void PhotoMode::leave(Engine &engine) {
  if (!active)
    return;
  active = false;
  engine.render.stopPhoto();
  gameCamera->aspect = engine.getAspect(); // có thể vừa đổi độ phân giải
  engine.render.getScene().set_camera(gameCamera);
  engine.audio.setPaused(wasSilent);
}

void PhotoMode::focus(Engine &engine) {
  PathTracer &tracer = *engine.render.getPhoto();
  const float distance = tracer.distanceTo(camera.pos, camera.getForward());
  tracer.settings.aperture = lens ? 0.16f : 0;
  tracer.settings.vignette = lens ? 1.0f : 0;
  if (lens)
    tracer.settings.focus = distance > 0 ? distance : 30;
}

void PhotoMode::update(Engine &engine) {
  const Input &input = engine.input;
  const auto axis = [&](Key positive, Key negative) {
    return static_cast<float>(input.isDown(positive) - input.isDown(negative));
  };
  const float turn = axis(Key::Left, Key::Right), tilt = axis(Key::Up, Key::Down);
  camera.yaw += turn * 0.02f - input.getMouseX() * 0.002f;
  camera.pitch = std::clamp(camera.pitch + tilt * 0.02f - input.getMouseY() * 0.002f, -1.5f, 1.5f);
  if (input.getWheel() != 0)
    camera.fovY = std::clamp(camera.fovY * (1 - input.getWheel() * 0.08f), 0.15f, 1.6f);

  const Vec3 way = camera.getForward() * axis(Key::W, Key::S) +
                   camera.getRight() * axis(Key::D, Key::A) +
                   Vec3(0, 1, 0) * axis(Key::Space, Key::Shift);
  const float speed = input.isDown(Key::Ctrl) ? 0.2f : 0.06f;
  camera.pos = camera.pos + way * speed; // không bấm gì thì đứng yên tuyệt đối, hình mới dồn được

  const bool moved = turn != 0 || tilt != 0 || input.getMouseX() != 0 || input.getMouseY() != 0 ||
                     Vec3::multi(way, way) > 0;
  if (input.wasPressed(Key::Z)) {
    lens = !lens;
    focus(engine);
  } else if (lens && moved) {
    focus(engine);
  }
}

void PhotoMode::drawHint(Engine &engine, Canvas &canvas, const Font &font) const {
  const PathTracer &tracer = *engine.render.getPhoto();
  const std::string text = "Chụp ảnh" + std::string(tracer.isOnGpu() ? "" : " (CPU)") + ", lượt " + std::to_string(tracer.getPasses()) +
                           "\nF4 thoát   F5 lưu   Z xóa phông";
  const int height = 2 * font.getLineHeight() + 2;
  canvas.fillRect({0, canvas.getHeight() - height, font.measure(text) + 10, height}, {0, 0, 0}, 0.4f);
  canvas.drawText(font, text, 5, canvas.getHeight() - 2 * font.getLineHeight() - 3,
                  {{235, 235, 225}, 0.85f});
}
