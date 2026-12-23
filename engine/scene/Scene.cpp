#include "engine/scene/Scene.h"

void Scene::addModel(Model *model) {
  if (model)
    models->add(model);
}

void Scene::removeModel(Model *model) {
  if (model)
    models->remove(model);
}

void Scene::addLight(PointLight *light) {
  if (light)
    lights->add(light);
}

void Scene::removeLight(PointLight *light) {
  if (light)
    lights->remove(light);
}

void Scene::addParticles(Particles *cloud) {
  if (cloud)
    particles->add(cloud);
}

void Scene::removeParticles(Particles *cloud) {
  if (cloud)
    particles->remove(cloud);
}

void Scene::addDecal(Decal *decal) {
  if (decal)
    decals->add(decal);
}

void Scene::removeDecal(Decal *decal) {
  if (decal)
    decals->remove(decal);
}
