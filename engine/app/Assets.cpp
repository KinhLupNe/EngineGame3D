#include "engine/app/Assets.h"
#include "engine/platform/AssetPath.h"
#include "engine/platform/ImageFile.h"
#include "engine/platform/Log.h"
#include <type_traits>

Assets::Assets() : folder(assetPath("")) {}

Assets::Assets(std::filesystem::path folder) : folder(std::move(folder)) {}

static std::string keyOf(const std::filesystem::path &path) {
  const std::u8string text = path.lexically_normal().generic_u8string();
  return {text.begin(), text.end()};
}

static std::filesystem::file_time_type timeOf(const std::filesystem::path &path) {
  std::error_code missing;
  const auto time = std::filesystem::last_write_time(path, missing);
  return missing ? std::filesystem::file_time_type{} : time;
}

template <typename T, typename Load>
std::shared_ptr<const T> Assets::find(const std::string &key, const std::vector<std::filesystem::path> &files, Load load) {
  Slot &slot = kept[key];
  if (const auto found = slot.item.lock())
    return std::static_pointer_cast<const T>(found);
  const std::shared_ptr<T> fresh = load(); // không tạo bằng const, vì lúc nạp lại sẽ ghi đè lên nó
  slot.item = fresh;
  slot.reload = [this, load](const void *old) {
    const std::shared_ptr<T> next = load();
    T &place = *static_cast<T *>(const_cast<void *>(old));
    if constexpr (std::is_same_v<T, ModelFile>)
      next->version = place.version + 1;
    if constexpr (std::is_same_v<T, Sound>) {
      if (audio) {
        audio->replace(place, std::move(*next));
        return;
      }
    }
    place = std::move(*next);
  };
  for (const auto &file : files)
    watch(file, key, [this, key] {
      const Slot &now = kept.at(key);
      if (const auto item = now.item.lock())
        now.reload(item.get());
    });
  return fresh;
}

std::shared_ptr<const ModelFile> Assets::model(const std::string &name) {
  const auto path = folder / name;
  return find<ModelFile>("model:" + name, {path, marksPath(path)}, [path] { return loadModelFile(path); });
}

std::shared_ptr<const std::vector<Texture>> Assets::texture(const std::string &name) {
  const auto path = folder / name;
  return find<std::vector<Texture>>("texture:" + name, {path},
                                    [path] { return std::make_shared<std::vector<Texture>>(1, loadTexture(path)); });
}

std::shared_ptr<const Image> Assets::image(const std::string &name) {
  const auto path = folder / name;
  return find<Image>("image:" + name, {path}, [path] { return std::make_shared<Image>(loadImage(path)); });
}

std::shared_ptr<const Sound> Assets::sound(const std::string &name) {
  const auto path = folder / name;
  return find<Sound>("sound:" + name, {path}, [path] { return std::make_shared<Sound>(*loadSound(path)); });
}

std::shared_ptr<const Font> Assets::font(const std::string &name, float size) {
  const auto path = folder / name;
  return find<Font>("font:" + name + ":" + std::to_string(size), {}, [path, name, size] {
    return std::make_shared<Font>(std::filesystem::exists(path) ? Font(path, size) : Font::system(name, size));
  });
}

void Assets::watch(const std::filesystem::path &path, const std::string &user, std::function<void()> changed) {
  const auto [found, added] = watched.try_emplace(keyOf(path));
  Watched &item = found->second;
  if (added) {
    item.path = path;
    item.known = item.last = timeOf(path);
  }
  item.users[user] = std::move(changed);
}

void Assets::reload(const std::string &model) {
  const auto found = kept.find("model:" + model);
  if (found == kept.end())
    return;
  if (const auto item = found->second.item.lock())
    found->second.reload(item.get());
  noteSaved(folder / model);
  noteSaved(marksPath(folder / model));
}

void Assets::noteSaved(const std::filesystem::path &path) {
  if (const auto found = watched.find(keyOf(path)); found != watched.end())
    found->second.known = found->second.last = timeOf(path);
}

void Assets::refresh() {
  std::vector<std::string> due; // nạp lại có thể thêm file vào danh sách, nên gom trước
  for (auto &[key, item] : watched) {
    const auto time = timeOf(item.path);
    if (time != item.known && time == item.last && time != Time{})
      due.push_back(key);
    item.last = time;
  }
  for (const std::string &key : due) {
    Watched &item = watched.at(key);
    item.known = item.last;
    const auto users = item.users; // chép ra, lỡ trong lúc nạp lại có ai thêm vào
    const std::u8string file = item.path.filename().u8string();
    const std::string name(file.begin(), file.end());
    try {
      for (const auto &[user, changed] : users)
        changed();
      reloads++;
      Log::info("File " + name + " vừa đổi, đã nạp lại");
    } catch (const std::exception &error) {
      Log::error("File " + name + " vừa đổi nhưng không đọc được, giữ bản cũ: " + error.what());
    }
  }
}
