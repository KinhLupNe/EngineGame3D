/**
 * @file Scene.h
 * @brief Mọi thứ đang có mặt: vật, đèn, hạt, và camera đang nhìn
 * @detail Cảnh không sở hữu gì, vật nằm ở phía game. Vật bị hủy thì tự rời khỏi cảnh.
 */
#ifndef SCENE_H
#define SCENE_H
#include "engine/render/PointLight.h"
#include "engine/scene/Camera.h"
#include "engine/scene/Decal.h"
#include "engine/scene/Model.h"
#include "engine/scene/Particles.h"
#include "engine/scene/Roster.h"
#include <memory>

class Scene {
private:
  Camera *camera = nullptr;
  // vật nhớ địa chỉ của danh sách, nên danh sách phải nằm yên khi Scene bị dời chỗ
  std::unique_ptr<Roster<Model>> models = std::make_unique<Roster<Model>>();
  std::unique_ptr<Roster<PointLight>> lights = std::make_unique<Roster<PointLight>>();
  std::unique_ptr<Roster<Particles>> particles = std::make_unique<Roster<Particles>>();
  std::unique_ptr<Roster<Decal>> decals = std::make_unique<Roster<Decal>>();

public:
  // thêm hai lần cũng như một lần, nullptr thì bỏ qua
  void addModel(Model *model);

  void removeModel(Model *model);

  void clearModels() { models->clear(); }

  void addLight(PointLight *light);

  void removeLight(PointLight *light);

  void addParticles(Particles *cloud);

  void removeParticles(Particles *cloud);

  void addDecal(Decal *decal);

  void removeDecal(Decal *decal);

  //-------------getter, setter-------------
  Camera *get_camera() const { return camera; }

  // camera phải còn sống tới khi đổi sang cái khác
  void set_camera(Camera *camera) { this->camera = camera; }

  const std::vector<Model *> &get_models() const { return models->getMembers(); }

  const std::vector<PointLight *> &get_lights() const { return lights->getMembers(); }

  const std::vector<Decal *> &get_decals() const { return decals->getMembers(); }

  const std::vector<Particles *> &get_particles() const { return particles->getMembers(); }
};
#endif
