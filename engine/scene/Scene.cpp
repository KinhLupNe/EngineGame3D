#include "engine/scene/Scene.h"
#include <algorithm>

void Scene::addModel(Model *m) {
    if (m != nullptr)
        models.push_back(m);
}

void Scene::removeModel(Model *m) {
    auto it = std::find(models.begin(), models.end(), m);
    if (it != models.end())
        models.erase(it);
}

void Scene::clearModels() { models.clear(); }

void Scene::addLight(const PointLight *light) {
    if (light != nullptr)
        lights.push_back(light);
}

void Scene::removeLight(const PointLight *light) { std::erase(lights, light); }
