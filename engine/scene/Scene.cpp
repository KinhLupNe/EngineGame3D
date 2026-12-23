#include "engine/scene/Scene.h"

void Scene::addModel(const Model *model) {
  if (model)
    models->add(model);
}

void Scene::removeModel(const Model *model) {
  if (model)
    models->remove(model);
}

void Scene::addLight(const PointLight *light) {
  if (light)
    lights->add(light);
}

void Scene::removeLight(const PointLight *light) {
  if (light)
    lights->remove(light);
}

void Scene::addParticles(const Particles *cloud) {
  if (cloud)
    particles->add(cloud);
}

void Scene::removeParticles(const Particles *cloud) {
  if (cloud)
    particles->remove(cloud);
}
