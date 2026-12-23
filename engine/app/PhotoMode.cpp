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
  engine.settings.lens = false;
  wasSilent = engine.audio.isPaused();
  engine.audio.setPaused(true);
  begin(engine);
  const float distance = engine.render.getPhoto()->distanceTo(camera.pos, camera.getForward());
  middle = distance > 0 ? distance : 30;
}

void PhotoMode::begin(Engine &engine) {
  onGpu = engine.settings.photoGpu && !engine.option("--cpu");
  engine.render.startPhoto(onGpu);
}

void PhotoMode::leave(Engine &engine) {
  if (!active)
    return;
  active = false;
  engine.settings.lens = false;
  engine.render.stopPhoto();
  gameCamera->aspect = engine.getAspect(); // có thể vừa đổi độ phân giải
  engine.render.getScene().set_camera(gameCamera);
  engine.audio.setPaused(wasSilent);
}

void PhotoMode::applySettings(Engine &engine) {
  const Settings &s = engine.settings;
  if (onGpu != (s.photoGpu && !engine.option("--cpu")))
    begin(engine);
  PathTracer::Settings &tracer = engine.render.getPhoto()->settings;
  tracer.smooth = s.photoSmooth;
  tracer.aperture = s.lens ? s.aperture : 0;
  tracer.vignette = s.lens ? s.vignette : 0;
  tracer.focus = !s.lens ? 5 : s.autoFocus ? middle : s.focus;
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
  if (input.wasPressed(Key::Z))
    engine.settings.lens = !engine.settings.lens;
  if (moved || input.wasPressed(Key::Z)) {
    const float distance = engine.render.getPhoto()->distanceTo(camera.pos, camera.getForward());
    middle = distance > 0 ? distance : 30;
  }
  applySettings(engine);
}
