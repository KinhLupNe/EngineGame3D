#include "engine/app/Assets.h"
#include "engine/platform/AssetPath.h"
#include "engine/platform/ImageFile.h"

Assets::Assets() : folder(assetPath("")) {}

Assets::Assets(std::filesystem::path folder) : folder(std::move(folder)) {}

template <typename T, typename Load>
std::shared_ptr<const T> Assets::find(const std::string &key, Load load) {
  std::weak_ptr<const void> &slot = kept[key];
  if (const auto found = slot.lock())
    return std::static_pointer_cast<const T>(found);
  std::shared_ptr<const T> fresh = load();
  slot = fresh;
  return fresh;
}

std::shared_ptr<const ModelFile> Assets::model(const std::string &name) {
  return find<ModelFile>("model:" + name, [&] { return loadModelFile(folder / name); });
}

std::shared_ptr<const std::vector<Texture>> Assets::texture(const std::string &name) {
  return find<std::vector<Texture>>("texture:" + name, [&] {
    return std::make_shared<const std::vector<Texture>>(1, loadTexture(folder / name));
  });
}

std::shared_ptr<const Image> Assets::image(const std::string &name) {
  return find<Image>("image:" + name,
                     [&] { return std::make_shared<const Image>(loadImage(folder / name)); });
}

std::shared_ptr<const Sound> Assets::sound(const std::string &name) {
  return find<Sound>("sound:" + name, [&] { return loadSound(folder / name); });
}

std::shared_ptr<const Font> Assets::font(const std::string &name, float size) {
  return find<Font>("font:" + name + ":" + std::to_string(size), [&] {
    return std::make_shared<const Font>(std::filesystem::exists(folder / name)
                                            ? Font(folder / name, size)
                                            : Font::system(name, size));
  });
}
