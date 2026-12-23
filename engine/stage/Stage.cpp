#include "engine/stage/Stage.h"
#include "engine/platform/Log.h"
#include "engine/render/DayCycle.h"
#include <algorithm>

static const char *KIND_KEYS[] = {"group", "box", "ball", "cylinder", "quad", "figure", "lamp", "spot", "particles"};
static const char *BODY_KEYS[] = {"none", "fixed", "free"};

const char *nameOf(StageKind kind) {
  static const char *NAMES[] = {"nhóm", "hộp", "cầu", "trụ", "tấm", "mô hình", "đèn tròn", "đèn nón", "hạt"};
  return NAMES[static_cast<int>(kind)];
}

template <typename Kind, size_t N>
static Kind kindFrom(const std::string &key, const char *(&keys)[N], Kind fallback) {
  for (size_t i = 0; i < N; i++)
    if (key == keys[i])
      return static_cast<Kind>(i);
  Log::warn("File màn chơi có loại lạ: \"" + key + "\"");
  return fallback;
}

// các vật cùng loại dùng chung một lưới
static std::shared_ptr<Mesh> meshFor(StageKind kind) {
  static const auto box = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  static const auto ball = std::make_shared<Mesh>(Mesh::createSphere(0.5f, 24));
  static const auto cylinder = std::make_shared<Mesh>(Mesh::createCylinder(0.5f, 1, 24));
  static const auto quad = std::make_shared<Mesh>(Mesh::createQuad(1, 1));
  switch (kind) {
  case StageKind::BOX: return box;
  case StageKind::BALL: return ball;
  case StageKind::CYLINDER: return cylinder;
  case StageKind::QUAD: return quad;
  default: return nullptr;
  }
}

StageObject &Stage::make(StageKind kind, int id) {
  touch();
  auto fresh = std::make_unique<StageObject>();
  StageObject &object = *fresh;
  object.id = id;
  lastId = (std::max)(lastId, id);
  object.kind = kind;
  object.model.mesh = meshFor(kind);
  Scene &scene = render.getScene();
  scene.addModel(&object.model);
  if (kind == StageKind::LAMP || kind == StageKind::SPOT) {
    if (kind == StageKind::LAMP)
      object.light = std::make_unique<PointLight>(Vec3(), 10.0f, Vec3(1, 0.85f, 0.65f), 1.4f);
    else
      object.light = std::make_unique<SpotLight>(Vec3(), Vec3(0, 0, -1), 0.45f, 18.0f, Vec3(1, 0.96f, 0.86f), 1.6f, 0.35f);
    object.light->setShadows(true);
    scene.addLight(object.light.get());
  }
  if (kind == StageKind::PARTICLES)
    setStyle(object, "fire");
  objects.push_back(std::move(fresh));
  return object;
}

void Stage::clear() {
  objects.clear(); // vật tự rời khỏi cảnh
  touch();
  environment = {};
  open = false;
  ownSky = true;
  path.clear();
}

void Stage::start(bool ownSky) {
  open = true;
  this->ownSky = ownSky;
  setEnvironment(environment);
}

StageObject &Stage::add(StageKind kind, const std::string &name) {
  StageObject &object = make(kind, lastId + 1);
  const std::string base = name.empty() ? nameOf(kind) : name;
  std::string free = base;
  for (int i = 2; find(free); i++)
    free = base + " " + std::to_string(i);
  object.model.name = free;
  place(object, 0);
  return object;
}

StageObject *Stage::find(const std::string &name) const {
  for (const auto &object : objects)
    if (object->model.name == name)
      return object.get();
  return nullptr;
}

StageObject *Stage::find(int id) const {
  for (const auto &object : objects)
    if (object->id == id)
      return object.get();
  return nullptr;
}

StageObject *Stage::ownerOf(const Model *model) const {
  for (const auto &object : objects) {
    if (&object->model == model)
      return object.get();
    if (object->figure)
      for (const Model &part : object->figure->getParts())
        if (&part == model)
          return object.get();
  }
  return nullptr;
}

void Stage::remove(int id) {
  StageObject *object = find(id);
  if (!object)
    return;
  const std::vector<Model *> children = object->model.getChildren();
  for (const Model *child : children)
    if (const StageObject *inner = ownerOf(child))
      remove(inner->id);
  std::erase_if(objects, [&](const auto &item) { return item->id == id; });
  touch();
}

void Stage::setFile(StageObject &object, const std::string &file) {
  object.file = file;
  object.figure = nullptr;
  if (file.empty())
    return;
  try {
    object.figure = std::make_unique<AnimatedModel>(assets.model(file));
    object.figure->addTo(render.getScene());
  } catch (const std::exception &error) {
    Log::error("Vật \"" + object.model.name + "\": " + error.what());
  }
}

void Stage::setStyle(StageObject &object, const std::string &style) {
  object.style = style;
  const Particles::Settings settings = style == "smoke"    ? Particles::smoke()
                                       : style == "sparks" ? Particles::sparks()
                                       : style == "dust"   ? Particles::dust()
                                                           : Particles::fire();
  if (!object.particles) {
    object.particles = std::make_unique<Particles>(settings, object.id);
    render.getScene().addParticles(object.particles.get());
  }
  object.particles->settings = settings;
}

void Stage::setEnvironment(const Environment &wanted) {
  environment = wanted;
  if (!open || !ownSky)
    return;
  setTimeOfDay(render, environment.hour);
  render.setFog(environment.fogStart, environment.fogEnd);
  render.setBounce(environment.bounce);
}

void Stage::place(StageObject &object, float seconds) {
  const Model &model = object.model;
  if (!object.figure && !object.light && !object.particles)
    return;
  const Mat4 world = model.getWorldMatrix();
  const auto column = [&](int i) { return Vec3(world.m[0][i], world.m[1][i], world.m[2][i]); };
  const auto length = [](const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); };
  const Vec3 position = column(3);
  if (object.light) {
    object.light->name = model.name;
    object.light->setPosition(position);
    if (auto *spot = dynamic_cast<SpotLight *>(object.light.get()))
      spot->setAim(column(2) * -1);
    if (model.visible)
      render.getScene().addLight(object.light.get());
    else
      render.getScene().removeLight(object.light.get());
  }
  if (object.particles) {
    object.particles->name = model.name;
    object.particles->position = position;
    object.particles->direction = column(1);
    object.particles->emitting = model.visible;
    object.particles->update(seconds);
  }
  if (object.figure) {
    AnimatedModel &figure = *object.figure;
    figure.position = position;
    figure.orientation = Quat::fromAxes(column(0).normalize(), column(1).normalize(), column(2).normalize());
    figure.scale = length(column(1));
    figure.setVisible(model.visible);
    figure.setMaterial(model.material);
    if (!object.clip.empty()) {
      if (figure.getFile().findClip(object.clip) >= 0) {
        figure.play(object.clip);
      } else {
        Log::warn("Mô hình " + object.file + " không có động tác \"" + object.clip + "\"");
        object.clip.clear();
      }
    }
    figure.update(seconds);
  }
}

void Stage::update(float seconds) {
  for (const auto &object : objects)
    place(*object, seconds);
}

// ---------------------------- file ----------------------------

static Data quatData(const Quat &q) { return Data::List{q.x, q.y, q.z, q.w}; }

static Data objectData(const StageObject &object) {
  const Model &m = object.model;
  Data item;
  item["id"] = object.id;
  item["name"] = m.name;
  item["kind"] = KIND_KEYS[static_cast<int>(object.kind)];
  item["position"] = m.position;
  if (!m.orientation.isIdentity())
    item["turn"] = quatData(m.orientation);
  if (m.scale != Vec3(1, 1, 1))
    item["scale"] = m.scale;
  if (!m.visible)
    item["visible"] = false;
  if (m.material) {
    item["material"] = m.material->name;
  } else if (m.mesh) {
    item["color"] = colorData(m.color);
    item["gloss"] = m.gloss;
    item["glow"] = m.glow;
    item["refraction"] = m.refraction;
  }
  if (object.body != StageBody::NONE) {
    item["body"] = BODY_KEYS[static_cast<int>(object.body)];
    item["mass"] = object.mass;
  }
  if (object.kind == StageKind::FIGURE) {
    item["file"] = object.file;
    item["clip"] = object.clip;
  }
  if (PointLight *light = object.light.get()) {
    item["lightColor"] = light->getColor();
    item["intensity"] = light->getIntensity();
    item["radius"] = light->getRadius();
    item["shadows"] = light->hasShadows();
    if (const auto *spot = dynamic_cast<const SpotLight *>(light)) {
      item["cone"] = spot->getConeAngle();
      item["softness"] = spot->getSoftness();
    }
  }
  if (object.particles) {
    const Particles::Settings &s = object.particles->settings;
    item["style"] = object.style;
    item["rate"] = s.rate;
    item["sizeStart"] = s.sizeStart;
    item["sizeEnd"] = s.sizeEnd;
    item["colorStart"] = colorData(s.colorStart);
    item["colorEnd"] = colorData(s.colorEnd);
    item["life"] = Data::List{s.life.min, s.life.max};
    item["speed"] = Data::List{s.speed.min, s.speed.max};
    item["spread"] = s.spread;
    item["area"] = s.area;
    item["gravity"] = s.gravity;
  }
  return item;
}

Data Stage::toData() const {
  Data data;
  data["ownSky"] = ownSky;
  data["hour"] = environment.hour;
  data["fogStart"] = environment.fogStart;
  data["fogEnd"] = environment.fogEnd;
  data["bounce"] = environment.bounce;
  data["objects"] = Data::List{};
  for (const auto &object : objects) {
    Data item = objectData(*object);
    if (const Model *parent = object->model.getParent())
      if (const StageObject *owner = ownerOf(parent))
        item["parent"] = owner->id;
    data["objects"].push(item);
  }
  return data;
}

static void readObject(Stage &stage, MaterialLibrary &materials, StageObject &object, const Data &item) {
  Model &m = object.model;
  m.name = item["name"].text();
  m.position = item["position"].vec3();
  if (item["turn"].size() == 4)
    m.orientation = Quat{item["turn"][size_t{0}].number(), item["turn"][1].number(), item["turn"][2].number(),
                         item["turn"][3].number(1)}.normalized();
  m.scale = item["scale"].vec3(Vec3(1, 1, 1));
  m.visible = item["visible"].flag(true);
  if (!item["material"].isEmpty())
    m.material = materials.get(item["material"].text());
  m.color = colorFrom(item["color"], m.color);
  m.gloss = item["gloss"].number();
  m.glow = item["glow"].number();
  m.refraction = item["refraction"].number();
  if (!item["body"].isEmpty())
    object.body = kindFrom(item["body"].text(), BODY_KEYS, StageBody::NONE);
  object.mass = item["mass"].number();
  if (object.kind == StageKind::FIGURE) {
    object.clip = item["clip"].text();
    stage.setFile(object, item["file"].text());
  }
  if (PointLight *light = object.light.get()) {
    light->setColor(item["lightColor"].vec3(light->getColor()));
    light->setIntensity(item["intensity"].number(light->getIntensity()));
    light->setRadius(item["radius"].number(light->getRadius()));
    light->setShadows(item["shadows"].flag(light->hasShadows()));
    if (auto *spot = dynamic_cast<SpotLight *>(light)) {
      spot->setConeAngle(item["cone"].number(spot->getConeAngle()));
      spot->setSoftness(item["softness"].number(spot->getSoftness()));
    }
  }
  if (object.particles) {
    stage.setStyle(object, item["style"].text("fire"));
    Particles::Settings &s = object.particles->settings;
    s.rate = item["rate"].number(s.rate);
    s.sizeStart = item["sizeStart"].number(s.sizeStart);
    s.sizeEnd = item["sizeEnd"].number(s.sizeEnd);
    s.colorStart = colorFrom(item["colorStart"], s.colorStart);
    s.colorEnd = colorFrom(item["colorEnd"], s.colorEnd);
    const auto range = [&](const char *key, Particles::Range &value) {
      if (item[key].size() == 2)
        value = {item[key][size_t{0}].number(value.min), item[key][1].number(value.max)};
    };
    range("life", s.life);
    range("speed", s.speed);
    s.spread = item["spread"].number(s.spread);
    s.area = item["area"].number(s.area);
    s.gravity = item["gravity"].vec3(s.gravity);
  }
}

void Stage::fromData(const Data &data) {
  objects.clear();
  touch();
  open = true;
  ownSky = data["ownSky"].flag(true);
  Environment read;
  read.hour = data["hour"].number(read.hour);
  read.fogStart = data["fogStart"].number(read.fogStart);
  read.fogEnd = data["fogEnd"].number(read.fogEnd);
  read.bounce = data["bounce"].number(read.bounce);
  setEnvironment(read);

  const Data &list = data["objects"];
  for (size_t i = 0; i < list.size(); i++) {
    const Data &item = list[i];
    int id = item["id"].whole();
    if (id <= 0 || find(id)) // file sửa tay có thể trùng số
      id = lastId + 1;
    readObject(*this, materials, make(kindFrom(item["kind"].text(), KIND_KEYS, StageKind::GROUP), id), item);
  }
  for (size_t i = 0; i < list.size(); i++) {
    const int wanted = list[i]["parent"].whole();
    if (wanted == 0)
      continue;
    StageObject *parent = find(wanted);
    if (!parent) {
      Log::warn("Vật \"" + objects[i]->model.name + "\" có cha số " + std::to_string(wanted) + " không tồn tại");
      continue;
    }
    try {
      objects[i]->model.attachTo(parent->model);
    } catch (const std::invalid_argument &) {
      Log::warn("Vật \"" + objects[i]->model.name + "\" gắn thành vòng tròn, đã bỏ");
    }
  }
  update(0);
}

StageObject &Stage::duplicate(int id) {
  const auto copy = [&](const auto &self, const StageObject &source, Model *parent) -> StageObject & {
    const Data item = objectData(source); // chép qua dạng lưu file thì chắc chắn không sót gì
    const std::vector<Model *> children = source.model.getChildren();
    StageObject &fresh = make(source.kind, lastId + 1);
    readObject(*this, materials, fresh, item);
    std::string free = source.model.name;
    for (int i = 2;; i++) {
      const auto same = std::count_if(objects.begin(), objects.end(),
                                      [&](const auto &object) { return object->model.name == free; });
      if (same <= (free == fresh.model.name ? 1 : 0))
        break;
      free = source.model.name + " " + std::to_string(i);
    }
    fresh.model.name = free;
    if (parent)
      fresh.model.attachTo(*parent);
    for (const Model *child : children)
      if (const StageObject *inner = ownerOf(child))
        self(self, *inner, &fresh.model);
    return fresh;
  };
  const StageObject *source = find(id);
  if (!source)
    throw std::invalid_argument("No stage object with this id");
  StageObject &result = copy(copy, *source, source->model.getParent());
  update(0);
  return result;
}

bool Stage::load(const std::string &name) {
  clear();
  path = assets.path(name);
  try {
    if (const auto data = loadData(path)) {
      fromData(*data);
      Log::info("Đã mở màn " + name + ", " + std::to_string(objects.size()) + " vật");
      return true;
    }
    Log::warn("Chưa có file " + name + ", mở màn trống");
  } catch (const std::exception &error) {
    Log::error(std::string("Không đọc được màn chơi: ") + error.what());
  }
  start();
  return false;
}

void Stage::save(const std::string &name) {
  path = assets.path(name);
  saveData(path, toData());
  Log::info("Đã lưu màn " + name + ", " + std::to_string(objects.size()) + " vật");
}
