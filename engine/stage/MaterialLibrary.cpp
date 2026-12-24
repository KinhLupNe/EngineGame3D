#include "engine/stage/MaterialLibrary.h"
#include "engine/platform/Log.h"
#include <algorithm>
#include <cstdio>

Data colorData(const Color &color) {
  char text[8];
  std::snprintf(text, sizeof(text), "#%02x%02x%02x", color.r, color.g, color.b);
  return Data(text);
}

Color colorFrom(const Data &data, const Color &fallback) {
  unsigned r, g, b;
  if (std::sscanf(data.text().c_str(), "#%2x%2x%2x", &r, &g, &b) != 3)
    return fallback;
  return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b)};
}

Matter matterFrom(const Data &data) {
  const std::string key = data.text();
  for (const MatterName &one : MATTERS)
    if (key == one.key)
      return one.matter;
  return Matter::AUTO;
}

const char *matterKey(Matter matter) {
  for (const MatterName &one : MATTERS)
    if (matter == one.matter)
      return one.key;
  return "";
}

std::shared_ptr<Material> MaterialLibrary::find(const std::string &name) const {
  for (const auto &material : materials)
    if (material->name == name)
      return material;
  return nullptr;
}

std::string MaterialLibrary::freeName(const std::string &wanted, const Material *self) const {
  const std::string base = wanted.empty() ? "vật liệu" : wanted;
  std::string name = base;
  for (int i = 2;; i++) {
    const auto found = find(name);
    if (!found || found.get() == self)
      return name;
    name = base + " " + std::to_string(i);
  }
}

std::shared_ptr<Material> MaterialLibrary::makeNamed(const std::string &name) {
  auto material = std::make_shared<Material>();
  if (const auto found = wanted.find(name); found != wanted.end()) {
    material = found->second; // vật đang chờ nó thấy ngay
    wanted.erase(found);
  }
  material->name = name;
  return material;
}

std::shared_ptr<Material> MaterialLibrary::create(const std::string &name, const Look &look) {
  const auto material = makeNamed(freeName(name));
  static_cast<Look &>(*material) = look;
  materials.push_back(material);
  return material;
}

std::shared_ptr<Material> MaterialLibrary::get(const std::string &name) {
  if (const auto found = find(name))
    return found;
  Log::error("Không có vật liệu tên \"" + name + "\"");
  auto &material = wanted[name];
  if (!material) {
    material = std::make_shared<Material>();
    material->name = name;
    material->color = {255, 0, 200};
    material->glow = 0.5f;
  }
  return material;
}

void MaterialLibrary::remove(const std::shared_ptr<Material> &material) {
  std::erase(materials, material);
}

void MaterialLibrary::setImage(Material &material, const std::string &image) {
  material.image = image;
  material.texture = nullptr;
  if (image.empty())
    return;
  try {
    material.texture = assets.texture(image);
  } catch (const std::exception &error) {
    Log::error("Vật liệu \"" + material.name + "\": " + error.what());
  }
}

Data MaterialLibrary::toData() const {
  Data data{Data::List{}};
  for (const auto &material : materials) {
    Data item;
    item["name"] = material->name;
    item["color"] = colorData(material->color);
    item["gloss"] = material->gloss;
    item["glow"] = material->glow;
    item["refraction"] = material->refraction;
    if (material->matter != Matter::AUTO)
      item["matter"] = matterKey(material->matter);
    if (!material->image.empty()) {
      item["image"] = material->image;
      item["repeat"] = material->repeat;
    }
    data.push(item);
  }
  return data;
}

void MaterialLibrary::fromData(const Data &data) {
  std::vector<std::shared_ptr<Material>> before = std::move(materials);
  materials.clear();
  for (size_t i = 0; i < data.size(); i++) {
    const Data &item = data[i];
    const std::string name = freeName(item["name"].text());
    const auto old = std::find_if(before.begin(), before.end(),
                                  [&](const auto &material) { return material->name == name; });
    const auto material = old != before.end() ? *old : makeNamed(name);
    material->name = name;
    material->color = colorFrom(item["color"], {});
    material->gloss = item["gloss"].number();
    material->glow = item["glow"].number();
    material->refraction = item["refraction"].number();
    material->matter = matterFrom(item["matter"]);
    material->repeat = item["repeat"].number(1);
    materials.push_back(material);
    setImage(*material, item["image"].text());
  }
}

void MaterialLibrary::save(const std::filesystem::path &path) {
  const Data data = toData();
  std::string now = data.toText();
  std::error_code ignored;
  if (now == saved && (materials.empty() || std::filesystem::exists(path, ignored)))
    return;
  saveData(path, data);
  assets.noteSaved(path);
  saved = std::move(now);
}

void MaterialLibrary::load(const std::filesystem::path &path) {
  if (const auto data = loadData(path))
    fromData(*data);
  else
    return;
  saved = toData().toText();
}
