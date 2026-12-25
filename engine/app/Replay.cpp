#include "engine/app/Replay.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <iterator>
#include <sstream>
#include <stdexcept>

// ---------------------------- tên phím trong file ----------------------------

static const struct {
  Key key;
  const char *name;
} NAMES[] = {{Key::MouseLeft, "MouseLeft"}, {Key::MouseRight, "MouseRight"}, {Key::Tab, "Tab"}, {Key::Enter, "Enter"},
             {Key::Shift, "Shift"},         {Key::Ctrl, "Ctrl"},             {Key::Space, "Space"}, {Key::Left, "Left"},
             {Key::Up, "Up"},               {Key::Right, "Right"},           {Key::Down, "Down"}};

static std::string nameOfCode(uint8_t code) {
  if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9'))
    return std::string(1, static_cast<char>(code));
  for (const auto &[key, name] : NAMES)
    if (static_cast<uint8_t>(key) == code)
      return name;
  return "#" + std::to_string(code);
}

static uint8_t codeOf(const std::string &name) {
  if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9')))
    return static_cast<uint8_t>(name[0]);
  for (const auto &[key, known] : NAMES)
    if (name == known)
      return static_cast<uint8_t>(key);
  if (name.size() > 1 && name[0] == '#')
    if (const int code = std::atoi(name.c_str() + 1); code > 0 && code < 256)
      return static_cast<uint8_t>(code);
  throw std::runtime_error("không biết phím \"" + name + "\"");
}

// phím của engine, không thuộc về game nên không ghi
static bool isEngineKey(int code) {
  return code == static_cast<int>(Key::Escape) || (code >= static_cast<int>(Key::F1) && code <= static_cast<int>(Key::F12));
}

bool isReplayNeutral(const std::string &option) {
  static const char *const DISPLAY[] = {"--record", "--replay", "--every-step", "--window", "--terminal", "--color", "--path-tracing", "--size", "--mute",
                                        "--tools",  "--frames", "--headless",   "--cpu",    "--here",     "--gpu-console", "--editor", "--play", "--anh",
                                        "--from", "--lockstep", "--samples", "--fullscreen", "--capture-sound"};
  const std::string name = option.substr(0, option.find('='));
  return std::find(std::begin(DISPLAY), std::end(DISPLAY), name) != std::end(DISPLAY);
}

// ---------------------------- ReplayState ----------------------------

ReplayState ReplayState::of(const Scene &scene) {
  ReplayState state;
  uint64_t digest = 14695981039346656037ull; // FNV-1a, từng số một, đủ mọi bit
  const auto add = [&](float value) {
    digest = (digest ^ std::bit_cast<uint32_t>(value)) * 1099511628211ull;
  };
  const auto addAll = [&](const Vec3 &v) {
    add(v.x);
    add(v.y);
    add(v.z);
  };
  if (const Camera *camera = scene.get_camera()) {
    addAll(camera->pos);
    add(camera->yaw);
    add(camera->pitch);
    add(camera->roll);
    char text[160];
    std::snprintf(text, sizeof(text), "%.3f %.3f %.3f %.3f %.3f", camera->pos.x, camera->pos.y, camera->pos.z, camera->yaw, camera->pitch);
    state.camera = text;
  }
  for (const Model *model : scene.get_models()) {
    addAll(model->position);
    addAll(model->rotation);
    addAll(model->scale);
    add(model->orientation.x);
    add(model->orientation.y);
    add(model->orientation.z);
    add(model->orientation.w);
  }
  state.models = scene.get_models().size();
  state.digest = digest;
  return state;
}

// ---------------------------- ReplayRecorder ----------------------------

ReplayRecorder::ReplayRecorder(const std::filesystem::path &wanted, const std::string &game, float stepsPerSecond, const std::vector<std::string> &options) {
  if (wanted.has_parent_path())
    std::filesystem::create_directories(wanted.parent_path());
  // lượt chơi hay thì chỉ có một, đừng ghi đè lên: luot.txt có rồi thì ghi vào luot-2.txt
  std::filesystem::path path = wanted;
  for (int i = 2; std::filesystem::exists(path); i++) {
    path = wanted;
    path.replace_filename(wanted.stem().u8string() + std::filesystem::path("-" + std::to_string(i)).u8string() + wanted.extension().u8string());
  }
  file.open(path, std::ios::binary);
  if (!file)
    throw std::runtime_error("Không tạo được file ghi phím " + path.string());
  file << "# EngineGame3D, lượt chơi đã ghi, phát lại bằng --replay\n# game " << game << "\n# rate " << stepsPerSecond << '\n';
  for (const std::string &option : options)
    if (!isReplayNeutral(option))
      file << "# option " << option << '\n';
  file << "# nhịp, phím đang giữ, !phím vừa bấm, mouse dx dy, wheel n | camera x y z yaw pitch | số vật, số tóm tắt vị trí\n";
}

void ReplayRecorder::before(const Input &input) {
  keys.clear();
  for (int code = 1; code < 256; code++)
    if (!isEngineKey(code) && input.isHeld(static_cast<Key>(code)))
      keys += ' ' + nameOfCode(static_cast<uint8_t>(code));
  for (int code = 1; code < 256; code++)
    if (!isEngineKey(code) && input.wasPressed(static_cast<Key>(code)))
      keys += " !" + nameOfCode(static_cast<uint8_t>(code));
  if (input.getMouseX() || input.getMouseY())
    keys += " mouse " + std::to_string(input.getMouseX()) + ' ' + std::to_string(input.getMouseY());
  if (input.getWheel())
    keys += " wheel " + std::to_string(input.getWheel());
}

void ReplayRecorder::after(const Scene &scene) {
  const ReplayState state = ReplayState::of(scene);
  char digest[24];
  std::snprintf(digest, sizeof(digest), "%016llx", static_cast<unsigned long long>(state.digest));
  file << step++ << keys << " | " << state.camera << " | " << state.models << ' ' << digest << '\n';
  if (step % 30 == 0)
    file.flush(); // đóng ngang cửa sổ cũng chỉ mất nửa giây cuối
}

// ---------------------------- ReplayPlayer ----------------------------

ReplayPlayer::ReplayPlayer(const std::filesystem::path &path) : path(path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    throw std::runtime_error("Không mở được file ghi phím " + path.string());
  size_t number = 0;
  try {
    for (std::string line; std::getline(file, line);) {
      number++;
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      if (line.empty())
        continue;
      if (line[0] == '#') {
        if (line.starts_with("# game "))
          game = line.substr(7);
        else if (line.starts_with("# rate "))
          stepsPerSecond = std::strtof(line.c_str() + 7, nullptr);
        else if (line.starts_with("# option "))
          options.push_back(line.substr(9));
        continue;
      }
      if (file.eof() && std::count(line.begin(), line.end(), '|') == 1)
        break; // tắt ngang lúc đang ghi dở dòng cuối
      std::vector<std::string> parts(1);
      for (const char c : line)
        if (c == '|')
          parts.emplace_back();
        else
          parts.back() += c;
      std::istringstream words(parts[0]);
      Step step;
      size_t index = 0;
      if (!(words >> index) || index != steps.size())
        throw std::runtime_error("sai số nhịp, đáng lẽ là " + std::to_string(steps.size()));
      for (std::string word; words >> word;) {
        if (word == "mouse") {
          if (!(words >> step.mouseX >> step.mouseY))
            throw std::runtime_error("sau mouse phải là hai số");
        } else if (word == "wheel") {
          if (!(words >> step.wheel))
            throw std::runtime_error("sau wheel phải là một số");
        } else if (word[0] == '!') {
          step.pressed.push_back(codeOf(word.substr(1)));
        } else {
          step.held.push_back(codeOf(word));
        }
      }
      if (parts.size() == 3) {
        ReplayState state;
        std::istringstream camera(parts[1]), rest(parts[2]);
        for (std::string value; camera >> value;)
          state.camera += (state.camera.empty() ? "" : " ") + value;
        std::string digest;
        if (rest >> state.models >> digest && digest.size() == 16) {
          state.digest = std::strtoull(digest.c_str(), nullptr, 16);
          step.state = std::move(state);
        } else if (!file.eof()) {
          throw std::runtime_error("thiếu số tóm tắt");
        }
      }
      steps.push_back(std::move(step));
    }
  } catch (const std::exception &error) {
    throw std::runtime_error("File ghi phím " + path.string() + ", dòng " + std::to_string(number) + ": " + error.what());
  }
  if (steps.empty())
    throw std::runtime_error("File ghi phím trống: " + path.string());
}

bool ReplayPlayer::before(Input &target) {
  if (next >= steps.size())
    return false;
  const Step &step = steps[next];
  input.endStep();
  const auto has = [](const std::vector<uint8_t> &codes, int code) { return std::find(codes.begin(), codes.end(), code) != codes.end(); };
  for (int code = 1; code < 256; code++) {
    if (has(step.pressed, code)) { // nhả ra trước, để lần bấm này được tính là vừa bấm
      input.setKey(static_cast<uint8_t>(code), false);
      input.setKey(static_cast<uint8_t>(code), true);
    }
    input.setKey(static_cast<uint8_t>(code), has(step.held, code));
    if (!has(step.pressed, code))
      input.takePress(static_cast<Key>(code));
  }
  input.moveMouse(step.mouseX, step.mouseY);
  input.turnWheel(step.wheel * Input::NOTCH);
  target = input;
  return true;
}

void ReplayPlayer::after(const Scene &scene) {
  const size_t index = next++;
  if (index >= steps.size() || !steps[index].state)
    return;
  compared++;
  const ReplayState &wanted = *steps[index].state, now = ReplayState::of(scene);
  if (now == wanted)
    return;
  if (wrong++ == 0)
    firstWrong = "nhịp " + std::to_string(index) + ", lúc ghi camera ở " + wanted.camera + " với " + std::to_string(wanted.models) +
                 " vật, giờ ở " + now.camera + " với " + std::to_string(now.models) + " vật";
}

std::string ReplayPlayer::report() const {
  const std::string played = std::to_string(next) + "/" + std::to_string(steps.size()) + " nhịp";
  if (compared == 0)
    return "KHÔNG SO ĐƯỢC: đã phát " + played + ", nhưng file không ghi kèm vị trí";
  if (wrong)
    return "LỆCH " + std::to_string(wrong) + " trên " + std::to_string(compared) + " nhịp đã so, bắt đầu từ " + firstWrong;
  return (next < steps.size() ? "KHỚP tới chỗ dừng: đã phát " : "KHỚP: đã phát ") + played + ", vị trí mọi vật giống hệt lúc ghi";
}
