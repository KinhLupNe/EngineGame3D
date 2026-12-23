#include "engine/app/Actions.h"
#include <algorithm>
#include <stdexcept>

std::string nameOf(Key key) {
  static const std::map<Key, const char *> NAMES = {
      {Key::MouseLeft, "Chuột trái"}, {Key::MouseRight, "Chuột phải"}, {Key::Tab, "Tab"}, {Key::Enter, "Enter"},
      {Key::Shift, "Shift"}, {Key::Ctrl, "Ctrl"}, {Key::Escape, "Esc"}, {Key::Space, "Dấu cách"},
      {Key::Left, "Mũi tên trái"}, {Key::Up, "Mũi tên lên"}, {Key::Right, "Mũi tên phải"}, {Key::Down, "Mũi tên xuống"}};
  if (const auto found = NAMES.find(key); found != NAMES.end())
    return found->second;
  const int code = static_cast<int>(key);
  if ((code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z'))
    return std::string(1, static_cast<char>(code));
  if (key >= Key::F1 && key <= Key::F12)
    return "F" + std::to_string(code - static_cast<int>(Key::F1) + 1);
  return "";
}

bool canBind(Key key) { return !nameOf(key).empty() && key != Key::Escape && !(key >= Key::F1 && key <= Key::F12); }

const Actions::Action &Actions::get(const std::string &name) const {
  for (const Action &action : actions)
    if (action.name == name)
      return action;
  throw std::invalid_argument("Chưa khai hành động \"" + name + "\", gọi engine.actions.add trước");
}

void Actions::add(const std::string &name, const std::vector<Key> &keys) {
  std::erase_if(actions, [&](const Action &action) { return action.name == name; });
  const auto own = chosen.find(name);
  actions.push_back({name, own == chosen.end() ? keys : own->second, keys});
}

bool Actions::isDown(const std::string &name) const {
  const std::vector<Key> &keys = get(name).keys;
  return std::any_of(keys.begin(), keys.end(), [&](Key key) { return input.isDown(key); });
}

bool Actions::wasPressed(const std::string &name) const {
  const std::vector<Key> &keys = get(name).keys;
  return std::any_of(keys.begin(), keys.end(), [&](Key key) { return input.wasPressed(key); });
}

float Actions::axis(const std::string &positive, const std::string &negative) const {
  return static_cast<float>(isDown(positive) - isDown(negative));
}

void Actions::rebind(const std::string &name, const std::vector<Key> &keys) {
  Action &action = get(name);
  action.keys = keys;
  if (keys == action.defaults)
    chosen.erase(name);
  else
    chosen[name] = keys;
}

void Actions::reset(const std::string &name) { rebind(name, std::vector<Key>(get(name).defaults)); }

std::vector<std::string> Actions::sharing(const std::string &name, Key key) const {
  std::vector<std::string> others;
  for (const Action &action : actions)
    if (action.name != name && std::find(action.keys.begin(), action.keys.end(), key) != action.keys.end())
      others.push_back(action.name);
  return others;
}

Data Actions::toData() const {
  Data data{Data::fromMap({})};
  for (const auto &[name, keys] : chosen) {
    Data list{Data::List{}};
    for (const Key key : keys)
      list.push(nameOf(key));
    data[name] = list;
  }
  return data;
}

void Actions::fromData(const Data &data) {
  chosen.clear();
  for (const auto &[name, list] : data.entries()) {
    std::vector<Key> keys;
    for (size_t i = 0; i < list.size(); i++)
      for (int code = 1; code < 256; code++) // file ghi tên phím cho dễ đọc
        if (const Key key = static_cast<Key>(code); canBind(key) && nameOf(key) == list[i].text())
          keys.push_back(key);
    chosen[name] = keys;
  }
  for (Action &action : actions) {
    const auto own = chosen.find(action.name);
    action.keys = own == chosen.end() ? action.defaults : own->second;
  }
}
