/**
 * @file scene.h
 * @brief khởi tạo scene
 */
#ifndef SCENE_H
#define SCENE_H
#include "engine/scene/Camera.h"
#include "engine/render/PointLight.h"
#include "engine/scene/Model.h"

class Scene {
private:
  Camera *camera = nullptr;
  std::vector<Model *> models;
  std::vector<const PointLight *> lights;

public:
  Scene() = default;

  ~Scene() = default;

  void addModel(Model *m);

  void removeModel(Model *m);

  void clearModels();

  // cảnh chỉ giữ địa chỉ, đèn phải còn sống tới khi removeLight
  void addLight(const PointLight *light);

  void removeLight(const PointLight *light);

  const std::vector<const PointLight *> &get_lights() const { return lights; }

  //-------------getter, setter-------------
  Camera *get_camera() const {
    return camera;
  }

  void set_camera(Camera *camera) {
    this->camera = camera;
  }

  const std::vector<Model *> &get_models() const {
    return models;
  }

  void set_models(const std::vector<Model *> &models) {
    this->models = models;
  }
};

#endif
