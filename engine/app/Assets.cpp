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
  if (const auto found = kept.find(key); found != kept.end())
    return std::static_pointer_cast<const T>(found->second.item);
  const std::shared_ptr<T> fresh = load(); // không tạo bằng const, vì lúc nạp lại sẽ ghi đè lên nó
  Slot &slot = kept[key];
  slot.item = fresh;
  slot.reload = [this, load, key, place = fresh.get()] {
    const std::shared_ptr<T> next = load();
    if constexpr (std::is_same_v<T, ModelFile>) {
      next->version = place->version + 1;
      watchSources(key, *next);
    }
    if constexpr (std::is_same_v<T, Sound>) {
      if (audio) {
        audio->replace(*place, std::move(*next));
        return;
      }
    }
    *place = std::move(*next);
  };
  for (const auto &file : files)
    watch(file, key, slot.reload, true);
  if constexpr (std::is_same_v<T, ModelFile>)
    watchSources(key, *fresh);
  return fresh;
}

void Assets::watchSources(const std::string &key, const ModelFile &file) {
  for (const auto &source : file.sources)
    watch(source, key, kept.at(key).reload, true);
}

void Assets::forgetUser(const std::string &user) {
  for (auto &[path, item] : watched)
    item.users.erase(user);
  std::erase_if(watched, [](const auto &item) { return item.second.users.empty(); });
}

void Assets::releaseUnused() {
  std::vector<std::string> unused;
  for (const auto &[key, slot] : kept)
    if (slot.item.use_count() == 1)
      unused.push_back(key);
  for (const std::string &key : unused) {
    forgetUser(key);
    kept.erase(key);
  }
}

void Assets::forgetSceneWatches() {
  for (auto &[path, item] : watched)
    std::erase_if(item.users, [](const auto &user) { return !user.second.always; });
  std::erase_if(watched, [](const auto &item) { return item.second.users.empty(); });
}

void Assets::unwatch(const std::filesystem::path &path, const std::string &user) {
  const auto found = watched.find(keyOf(path));
  if (found == watched.end())
    return;
  found->second.users.erase(user);
  if (found->second.users.empty())
    watched.erase(found);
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

void Assets::watch(const std::filesystem::path &path, const std::string &user, std::function<void()> changed,
                   bool always) {
  const auto [found, added] = watched.try_emplace(keyOf(path));
  Watched &item = found->second;
  if (added) {
    item.path = path;
    item.known = item.last = timeOf(path);
  }
  item.users[user] = {std::move(changed), always};
}

void Assets::reload(const std::string &model) {
  const auto found = kept.find("model:" + model);
  if (found == kept.end())
    return;
  found->second.reload();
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
    const auto found = watched.find(key);
    if (found == watched.end())
      continue; // file vừa đọc lại trước đó không còn dùng nó
    Watched &item = found->second;
    item.known = item.last;
    const auto users = item.users; // chép ra, lỡ trong lúc nạp lại có ai thêm vào
    const std::u8string file = item.path.filename().u8string();
    const std::string name(file.begin(), file.end());
    try {
      for (const auto &[user, entry] : users)
        entry.changed();
      reloads++;
      Log::info("File " + name + " vừa đổi, đã nạp lại");
    } catch (const std::exception &error) {
      Log::error("File " + name + " vừa đổi nhưng không đọc được, giữ bản cũ: " + error.what());
    }
  }
}
