#include "engine/stage/Stage.h"
#include "engine/platform/Log.h"
#include "engine/render/DayCycle.h"
#include <algorithm>
#include <cmath>
#include <utility>

static const char *KIND_KEYS[] = {"group", "box", "ball", "cylinder", "quad", "figure", "lamp", "spot", "particles", "zone", "decal"};
static const char *BODY_KEYS[] = {"none", "fixed", "free"};

const char *nameOf(StageKind kind) {
  static const char *NAMES[] = {"nhóm", "hộp", "cầu", "trụ", "tấm", "mô hình", "đèn tròn", "đèn nón", "hạt", "vùng cảm ứng", "vết dán"};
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
  object.made = ++lastMade;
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
  if (kind == StageKind::DECAL) {
    object.model.scale = Vec3(1, 0.5f, 1);
    object.decal = std::make_unique<Decal>();
    scene.addDecal(object.decal.get());
  }
  objects.push_back(std::move(fresh));
  return object;
}

void Stage::clear() {
  objects.clear(); // vật tự rời khỏi cảnh
  restart();
  design = {};
  environment = {};
  apart.clear();
  if (open && ownSky)
    render.setMist(0); // sương của màn, không phải của game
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
  if (object.decal)
    object.decal->texture = nullptr;
  if (file.empty())
    return;
  try {
    if (object.decal) {
      object.decal->texture = assets.texture(file);
      return;
    }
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
  render.setMist(environment.mist);
}

void Stage::place(StageObject &object, float seconds) {
  const Model &model = object.model;
  if (!object.figure && !object.light && !object.particles && !object.decal)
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
  if (object.decal) {
    Model &box = object.decal->box;
    box.name = model.name;
    box.position = position;
    box.orientation = Quat::fromAxes(column(0).normalize(), column(1).normalize(), column(2).normalize());
    box.scale = Vec3(length(column(0)), length(column(1)), length(column(2)));
    box.visible = model.visible;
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
  if (!object.group.empty())
    item["group"] = object.group;
  if (object.notes.size() > 0)
    item["notes"] = object.notes;
  if (object.decal) {
    item["image"] = object.file;
    item["tint"] = colorData(object.decal->color);
    item["alpha"] = object.decal->alpha;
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

// Tăng khi đổi cách ghi mà engine cũ đọc vào sẽ mất dữ liệu
static const int FORMAT = 1;

Data Stage::toData() const {
  Data data;
  data["version"] = FORMAT;
  data["ownSky"] = ownSky;
  data["hour"] = environment.hour;
  data["fogStart"] = environment.fogStart;
  data["fogEnd"] = environment.fogEnd;
  data["bounce"] = environment.bounce;
  data["mist"] = environment.mist;
  if (!apart.empty()) {
    data["apart"] = Data::List{};
    for (const auto &[a, b] : apart)
      data["apart"].push(Data::List{a, b});
  }
  data["objects"] = Data::List{};
  for (const auto &object : objects) {
    const bool root = !object->prefab.empty();
    if (object->instance != 0 && !root)
      continue; // nằm trong phần của vật gốc rồi
    Data item = root ? instanceData(*object) : objectData(*object);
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
  object.group = item["group"].text();
  object.notes = item["notes"];
  if (object.decal) {
    stage.setFile(object, item["image"].text());
    object.decal->color = colorFrom(item["tint"], object.decal->color);
    object.decal->alpha = item["alpha"].number(1);
  }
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
  restart();
  open = true;
  ownSky = data["ownSky"].flag(true);
  Environment read;
  read.hour = data["hour"].number(read.hour);
  read.fogStart = data["fogStart"].number(read.fogStart);
  read.fogEnd = data["fogEnd"].number(read.fogEnd);
  read.bounce = data["bounce"].number(read.bounce);
  read.mist = data["mist"].number(read.mist);
  setEnvironment(read);
  apart.clear();
  for (size_t i = 0; i < data["apart"].size(); i++)
    apart.emplace_back(data["apart"][i][size_t{0}].text(), data["apart"][i][1].text());

  const Data &list = data["objects"];
  std::vector<std::pair<int, int>> wanted; // (số của vật, số của cha)
  for (size_t i = 0; i < list.size(); i++) // vật thêm trong lúc dựng phải tránh mọi số đã có trong file
    lastId = (std::max)(lastId, list[i]["id"].whole());
  for (size_t i = 0; i < list.size(); i++) {
    const Data &item = list[i];
    int id = item["id"].whole();
    if (!item["prefab"].isEmpty()) {
      id = build(item).id;
    } else {
      if (id <= 0 || find(id)) // file sửa tay có thể trùng số
        id = lastId + 1;
      readObject(*this, materials, make(kindFrom(item["kind"].text(), KIND_KEYS, StageKind::GROUP), id), item);
    }
    if (item["parent"].whole() != 0)
      wanted.emplace_back(id, item["parent"].whole());
  }
  for (const auto &[id, above] : wanted) {
    StageObject &object = *find(id);
    StageObject *parent = find(above);
    if (!parent) {
      Log::warn("Vật \"" + object.model.name + "\" có cha số " + std::to_string(above) + " không tồn tại");
      continue;
    }
    try {
      object.model.attachTo(parent->model);
    } catch (const std::invalid_argument &) {
      Log::warn("Vật \"" + object.model.name + "\" gắn thành vòng tròn, đã bỏ");
    }
  }
  update(0);
}

StageObject &Stage::duplicate(int id) {
  const auto freshName = [&](const StageObject &source, StageObject &fresh) {
    std::string free = source.model.name;
    for (int i = 2;; i++) {
      const auto same = std::count_if(objects.begin(), objects.end(),
                                      [&](const auto &object) { return object->model.name == free; });
      if (same <= (free == fresh.model.name ? 1 : 0))
        break;
      free = source.model.name + " " + std::to_string(i);
    }
    fresh.model.name = free;
  };
  const auto copy = [&](const auto &self, const StageObject &source, Model *parent) -> StageObject & {
    if (!source.prefab.empty()) { // bản sao của mẫu thì chép ra một bản sao nữa
      const int from = source.id;
      Data item = instanceData(source);
      item["id"] = 0;
      item["ids"] = Data();
      StageObject &fresh = build(item);
      freshName(source, fresh);
      if (parent)
        fresh.model.attachTo(*parent);
      std::vector<std::pair<const StageObject *, int>> guests; // vật khác đang gắn vào bản sao cũ
      for (const auto &object : objects)
        if (object->instance == from)
          for (const Model *child : object->model.getChildren())
            if (const StageObject *inner = ownerOf(child); inner && inner->instance != from)
              guests.emplace_back(inner, object->part);
      for (const auto &[guest, part] : guests)
        if (StageObject *host = member(fresh.id, part))
          self(self, *guest, &host->model);
      return fresh;
    }
    const Data item = objectData(source); // chép qua dạng lưu file thì chắc chắn không sót gì
    const std::vector<Model *> children = source.model.getChildren();
    StageObject &fresh = make(source.kind, lastId + 1);
    readObject(*this, materials, fresh, item);
    freshName(source, fresh);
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

// ---------------------------- vật mẫu ----------------------------

// Số đọc từ file rồi chuẩn hóa lại có thể lệch chút xíu ở cuối, chừng đó không tính là đã sửa
static bool sameData(const Data &a, const Data &b) {
  if (a.size() != b.size())
    return false;
  if (!a.entries().empty()) {
    for (const auto &[key, value] : a.entries())
      if (!sameData(value, b[key]))
        return false;
    return true;
  }
  if (a.size() > 0) {
    for (size_t i = 0; i < a.size(); i++)
      if (!sameData(a[i], b[i]))
        return false;
    return true;
  }
  const double x = a.precise(1e300), y = b.precise(1e300);
  if (x != 1e300 && y != 1e300)
    return std::abs(x - y) <= 1e-5 * (std::max)(1.0, std::abs(x));
  return a.toText() == b.toText();
}

// những mục này của riêng từng chỗ: số là của màn, cha tính riêng
static bool isPlacing(const std::string &key) { return key == "id" || key == "parent"; }

// vật gốc của bản sao đứng đâu, quay hướng nào là chuyện của bản đó, không tính là sửa mẫu
static bool isRootOwn(const std::string &key) {
  return key == "name" || key == "position" || key == "turn" || key == "scale" || key == "visible";
}

static Data withoutKeys(const Data &item, const auto &drop) {
  Data::Map map;
  for (const auto &entry : item.entries())
    if (!drop(entry.first))
      map.push_back(entry);
  return Data::fromMap(std::move(map));
}

// chỗ nào của now khác với base. Mục có trong base mà now không có thì ghi trống.
static Data difference(const Data &now, const Data &base) {
  Data::Map changes;
  for (const auto &[key, value] : now.entries())
    if (!isPlacing(key) && !sameData(value, base[key]))
      changes.emplace_back(key, value);
  for (const auto &[key, value] : base.entries())
    if (!isPlacing(key) && !value.isEmpty() && now[key].isEmpty())
      changes.emplace_back(key, Data());
  return Data::fromMap(std::move(changes));
}

static Data merged(const Data &base, const Data &changes) {
  Data result = base;
  for (const auto &[key, value] : changes.entries())
    result[key] = value;
  return withoutKeys(result, [&](const std::string &key) { return std::as_const(result)[key].isEmpty(); });
}

std::filesystem::path Stage::prefabPath(const std::string &name) const {
  const std::string file = "prefabs/" + name + ".json";
  return assets.path("") / std::filesystem::path(std::u8string(file.begin(), file.end()));
}

std::vector<StageObject *> Stage::familyOf(StageObject &object) const {
  std::vector<StageObject *> family{&object};
  for (size_t i = 0; i < family.size(); i++)
    for (const Model *child : family[i]->model.getChildren())
      if (StageObject *inner = ownerOf(child))
        family.push_back(inner);
  return family;
}

StageObject *Stage::member(int instance, int part) const {
  for (const auto &object : objects)
    if (object->instance == instance && object->part == part)
      return object.get();
  return nullptr;
}

StageObject *Stage::rootOf(const StageObject &object) const { return object.instance ? find(object.instance) : nullptr; }

StageObject *Stage::findIn(const StageObject &root, const std::string &name) const {
  for (const auto &object : objects)
    if (object->instance != 0 && object->instance == root.instance && object->model.name == name)
      return object.get();
  return nullptr;
}

Data Stage::instanceData(const StageObject &root) const {
  if (!root.missing.isEmpty())
    return root.missing;
  const Model &m = root.model;
  Data item;
  item["id"] = root.id;
  item["name"] = m.name;
  item["prefab"] = root.prefab;
  item["position"] = m.position;
  if (!m.orientation.isIdentity())
    item["turn"] = quatData(m.orientation);
  item["scale"] = m.scale;
  if (!m.visible)
    item["visible"] = false;
  Data::Map ids, changes;
  Data gone{Data::List{}};
  const Data &parts = prefabs.at(root.prefab)["objects"];
  for (size_t i = 0; i < parts.size(); i++) {
    const int part = parts[i]["id"].whole();
    const StageObject *object = member(root.id, part);
    if (!object) {
      gone.push(part);
      continue;
    }
    if (object != &root)
      ids.emplace_back(std::to_string(part), object->id);
    Data now = objectData(*object), base = parts[i];
    if (object == &root) {
      now = withoutKeys(now, isRootOwn);
      base = withoutKeys(base, isRootOwn);
    }
    if (Data own = difference(now, base); own.size() > 0)
      changes.emplace_back(std::to_string(part), std::move(own));
  }
  if (!ids.empty())
    item["ids"] = Data::fromMap(std::move(ids));
  if (!changes.empty())
    item["changes"] = Data::fromMap(std::move(changes));
  if (gone.size() > 0)
    item["gone"] = gone;
  return item;
}

StageObject &Stage::build(const Data &item) {
  const std::string name = item["prefab"].text();
  const auto idFor = [&](const Data &wanted) {
    const int id = wanted.whole();
    return id > 0 && !find(id) ? id : lastId + 1;
  };
  const auto found = prefabs.find(name);
  if (found == prefabs.end()) {
    Log::error("Không có vật mẫu tên \"" + name + "\"");
    StageObject &empty = make(StageKind::GROUP, idFor(item["id"]));
    empty.model.name = item["name"].text(name);
    empty.model.position = item["position"].vec3();
    empty.prefab = name;
    empty.instance = empty.id;
    empty.missing = item;
    empty.missing["id"] = empty.id;
    return empty;
  }
  for (const auto &[part, id] : item["ids"].entries()) // đừng lấy nhầm số để dành cho vật phía sau
    lastId = (std::max)(lastId, id.whole());
  const Data &parts = found->second["objects"];
  std::vector<int> gone;
  for (size_t i = 0; i < item["gone"].size(); i++)
    gone.push_back(item["gone"][i].whole());
  StageObject *root = nullptr;
  for (size_t i = 0; i < parts.size(); i++) {
    const int part = parts[i]["id"].whole();
    if (std::find(gone.begin(), gone.end(), part) != gone.end())
      continue;
    Data full = merged(parts[i], item["changes"][std::to_string(part)]);
    if (!root) // vật gốc: chỗ đứng là của bản sao này
      for (const char *own : {"name", "position", "turn", "scale", "visible"})
        if (!item[own].isEmpty())
          full[own] = item[own];
    StageObject &object = make(kindFrom(full["kind"].text(), KIND_KEYS, StageKind::GROUP),
                               idFor(root ? item["ids"][std::to_string(part)] : item["id"]));
    readObject(*this, materials, object, full);
    if (!root)
      root = &object;
    object.instance = root->id;
    object.part = part;
    if (&object == root) {
      object.prefab = name;
    } else {
      StageObject *parent = member(root->id, parts[i]["parent"].whole());
      object.model.attachTo((parent ? parent : root)->model); // cha đã bị xóa riêng thì gắn vào gốc
    }
  }
  if (!root)
    throw std::invalid_argument("Prefab " + name + " is empty");
  return *root;
}

void Stage::rebuild(int id, const Data &item) {
  StageObject &old = *find(id);
  const StageObject *above = old.model.getParent() ? ownerOf(old.model.getParent()) : nullptr;
  const int parent = above ? above->id : 0;
  std::vector<std::pair<int, int>> guests; // (vật khác gắn vào đây, vật nó gắn vào)
  for (const auto &object : objects)
    if (object->instance == id)
      for (const Model *child : object->model.getChildren())
        if (const StageObject *inner = ownerOf(child); inner && inner->instance != id)
          guests.emplace_back(inner->id, object->id);
  std::erase_if(objects, [&](const auto &object) { return object->instance == id; });
  StageObject &fresh = build(item);
  if (StageObject *owner = find(parent))
    fresh.model.attachTo(owner->model);
  for (const auto &[guest, host] : guests) {
    StageObject *place = find(host);
    find(guest)->model.attachTo((place ? place : &fresh)->model);
  }
}

Data Stage::capture(StageObject &root) const {
  const std::vector<StageObject *> family = familyOf(root);
  int last = 0;
  for (const StageObject *object : family)
    if (object->instance == root.id)
      last = (std::max)(last, object->part);
  for (StageObject *object : family) { // mẫu lồng trong mẫu thì trải phẳng ra
    if (object->instance != root.id)
      object->part = ++last;
    object->instance = root.id;
    if (object != &root)
      object->prefab.clear();
  }
  Data content;
  content["objects"] = Data::List{};
  for (const StageObject *object : family) {
    Data item = objectData(*object);
    item["id"] = object->part;
    if (object == &root) // đặt ở đâu là chuyện của từng bản sao
      item = withoutKeys(item, [](const std::string &key) { return key == "position" || key == "turn" || key == "visible"; });
    else
      item["parent"] = ownerOf(object->model.getParent())->part;
    content["objects"].push(item);
  }
  return content;
}

void Stage::setPrefab(const std::string &name, const Data &content) {
  std::vector<std::pair<int, Data>> copies; // bản sao nào khác mẫu cũ ra sao
  for (const auto &object : objects)
    if (object->prefab == name)
      copies.emplace_back(object->id, instanceData(*object));
  prefabs[name] = content;
  for (const auto &[id, item] : copies)
    if (find(id))
      rebuild(id, item);
  if (!copies.empty())
    update(0);
}

StageObject &Stage::addPrefab(const std::string &name, const Vec3 &position) {
  if (!prefabs.contains(name))
    throw std::invalid_argument("Không có vật mẫu tên \"" + name + "\"");
  Data item;
  item["prefab"] = name;
  item["position"] = position;
  std::string free = name;
  for (int i = 2; find(free); i++)
    free = name + " " + std::to_string(i);
  item["name"] = free;
  StageObject &root = build(item);
  update(0);
  return root;
}

void Stage::makePrefab(int id, const std::string &name) {
  StageObject *root = find(id);
  if (!root || name.empty())
    throw std::invalid_argument("A prefab needs an object and a name");
  if (prefabs.contains(name))
    throw std::invalid_argument("Đã có vật mẫu tên \"" + name + "\"");
  if (root->instance != 0 && root->prefab.empty())
    throw std::invalid_argument("Vật này đang là một phần của vật mẫu khác");
  root->prefab.clear();
  root->missing = Data();
  root->instance = 0;
  for (StageObject *object : familyOf(*root))
    object->part = object->instance = 0;
  const Data content = capture(*root);
  root->prefab = name;
  prefabs[name] = content;
  touch();
}

void Stage::applyToPrefab(int id) {
  StageObject *root = find(id);
  if (!root || root->prefab.empty() || !root->missing.isEmpty())
    return;
  const std::string name = root->prefab;
  // các bản khác phải so với mẫu cũ trước đã
  std::vector<std::pair<int, Data>> copies;
  for (const auto &object : objects)
    if (object->prefab == name && object->id != id)
      copies.emplace_back(object->id, instanceData(*object));
  prefabs[name] = capture(*root);
  for (const auto &[other, item] : copies)
    if (find(other))
      rebuild(other, item);
  update(0);
  touch();
}

void Stage::resetInstance(int id) {
  const StageObject *root = find(id);
  if (!root || root->prefab.empty() || !root->missing.isEmpty())
    return;
  rebuild(id, withoutKeys(instanceData(*root), [](const std::string &key) { return key == "changes" || key == "gone"; }));
  update(0);
}

bool Stage::isChanged(const StageObject &root) const {
  if (root.prefab.empty() || !root.missing.isEmpty())
    return false;
  const Data item = instanceData(root);
  return item["changes"].size() > 0 || item["gone"].size() > 0;
}

void Stage::unlink(int id) {
  for (const auto &object : objects)
    if (object->instance == id) {
      object->prefab.clear();
      object->missing = Data();
      object->instance = object->part = 0;
    }
}

Data Stage::prefabsData() const {
  Data all{Data::fromMap({})};
  for (const auto &[name, content] : prefabs)
    all[name] = content;
  return all;
}

void Stage::setPrefabs(const Data &data) {
  prefabs.clear();
  for (const auto &[name, content] : data.entries())
    prefabs[name] = content;
}

void Stage::loadPrefabs() {
  std::error_code missing;
  for (const auto &entry : std::filesystem::directory_iterator(assets.path("prefabs"), missing)) {
    if (entry.path().extension() != ".json")
      continue;
    const std::u8string stem = entry.path().stem().u8string();
    const std::string name(stem.begin(), stem.end());
    const auto read = [this, name, path = entry.path()] {
      if (const auto data = loadData(path)) {
        savedPrefabs[name] = data->toText();
        setPrefab(name, *data);
      }
    };
    try {
      read();
    } catch (const std::exception &error) {
      Log::error("Không đọc được vật mẫu " + name + ": " + error.what());
    }
    assets.watch(entry.path(), "vật mẫu", read, true);
  }
}

void Stage::savePrefabs() {
  for (const auto &[name, content] : prefabs) {
    const std::string text = content.toText();
    if (savedPrefabs[name] == text)
      continue;
    std::filesystem::create_directories(assets.path("prefabs"));
    saveData(prefabPath(name), content);
    assets.noteSaved(prefabPath(name));
    savedPrefabs[name] = text;
  }
}

bool Stage::load(const std::string &name) {
  clear();
  path = assets.path(name);
  try {
    if (auto data = loadData(path)) {
      if (std::as_const(*data)["version"].whole() > FORMAT) {
        keepBeforeSaving(path);
        throw std::runtime_error(name + " do engine mới hơn lưu, bản này không đọc được");
      }
      fromData(*data);
      (*data)["version"] = FORMAT; // file cũ chưa có số này
      design = std::move(*data);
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

void Stage::save(const std::string &name, const Data &content) {
  const std::filesystem::path target = assets.path(name);
  if (target != path)
    keepBeforeSaving(target); // file của màn khác, có thể ghi đè nhầm
  saveData(target, content);
  path = target;
  design = content;
  savePrefabs();
  Log::info("Đã lưu màn " + name + ", " + std::to_string(objects.size()) + " vật");
}
