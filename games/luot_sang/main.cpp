/**
 * Lướt Sáng: đua tàu lơ lửng qua bốn thế giới, tám đường đua.
 * W ga, S phanh, A D lái, Q E cánh lái gió, Shift đốt khiên lấy tốc độ, Space bắn, F đổi vũ khí lấy khiên,
 * C đổi góc nhìn, P tạm dừng.
 * --may: máy tự đua hết cả bốn giải. --duong=3: vào thẳng đường số 3 (0 tới 7), --vong=2: mấy vòng.
 */
#include "engine/platform/ImageFile.h"
#include "engine/platform/Log.h"
#include "games/luot_sang/Race.h"
#include "games/luot_sang/Songs.h"
#include <future>

static const Color WHITE{255, 255, 255}, PALE{206, 220, 236}, GOLD{255, 210, 90}, DIM{140, 152, 176}, NIGHT{8, 10, 22};

struct Cup {
  const char *name;
  std::vector<int> plans;
  float pace, hardness;
  int prize;
};

static const std::vector<Cup> &getCups() {
  static const std::vector<Cup> cups = {{"Cúp Neon", {0, 2, 6, 4}, 1.0f, 0.15f, 800},
                                        {"Cúp Pha Lê", {1, 3, 7, 5}, 1.09f, 0.42f, 1500},
                                        {"Cúp Quỹ Đạo", {4, 0, 3, 7}, 1.18f, 0.68f, 2600},
                                        {"Cúp Ánh Sáng", {5, 2, 1, 6, 3}, 1.28f, 0.95f, 5000}};
  return cups;
}

struct PaintJob {
  const char *name;
  Color paint, glow;
};
static const PaintJob PAINTS[] = {{"Xanh biển", {40, 120, 220}, {70, 210, 255}},  {"Đỏ lửa", {214, 48, 48}, {255, 120, 60}},  {"Vàng chanh", {232, 200, 50}, {255, 240, 120}},
                                  {"Lục bảo", {30, 160, 110}, {100, 255, 170}}, {"Tím đêm", {110, 60, 200}, {210, 120, 255}}, {"Hồng đào", {240, 110, 160}, {255, 150, 210}},
                                  {"Trắng tuyết", {232, 236, 244}, {180, 240, 255}}, {"Đen mun", {40, 42, 52}, {255, 70, 70}}};
static const int PAINT_COUNT = static_cast<int>(std::size(PAINTS));
static const char *const PARTS[] = {"Tốc độ", "Sức đẩy", "Lái", "Khiên"};

static std::string clockText(float seconds) {
  if (seconds <= 0)
    return "--:--,--";
  char text[32];
  const int hundredths = static_cast<int>(seconds * 100 + 0.5f);
  snprintf(text, sizeof(text), "%d:%02d,%02d", hundredths / 6000, hundredths / 100 % 60, hundredths % 100);
  return text;
}

// những gì người chơi đã gom được
struct Profile {
  int money = 400;
  std::array<bool, 4> owned{true, false, false, false};
  std::array<Upgrades, 4> upgrades;
  int ship = 0, paint = 0;
  std::array<int, 4> cupPlace{}; // hạng tốt nhất ở mỗi giải, 0 là chưa có
  // giải đang đua dở
  int cup = -1, round = 0;
  std::array<int, 8> points{};
  std::array<float, 8> bestLap{}; // theo đường
  std::array<int, 8> bestPlace{};

  bool isCupOpen(int number) const { return number == 0 || (cupPlace[number - 1] > 0 && cupPlace[number - 1] <= 3); }

  // đường nào đã qua trong giải thì mới chọn được khi đua lẻ
  bool isPlanOpen(int plan) const { return plan % 2 == 0 || isCupOpen(1); }

  ShipSpec getShip() const { return upgraded(getShips()[ship], upgrades[ship]); }

  Data toData() const {
    Data data;
    data["tiền"] = money;
    data["tàu"] = ship;
    data["sơn"] = paint;
    data["giải"] = cup;
    data["chặng"] = round;
    for (int i = 0; i < 4; i++) {
      Data &own = data["gara"][std::to_string(i)];
      own["có"] = owned[i];
      for (int k = 0; k < 4; k++)
        own[PARTS[k]] = upgrades[i].levels[k];
      data["hạng giải"][std::to_string(i)] = cupPlace[i];
    }
    for (int i = 0; i < 8; i++) {
      data["điểm"][std::to_string(i)] = points[i];
      data["vòng nhanh"][std::to_string(i)] = bestLap[i];
      data["hạng"][std::to_string(i)] = bestPlace[i];
    }
    return data;
  }

  static Profile fromData(const Data &data) {
    Profile out;
    const auto within = [](int value, int low, int high) { return std::clamp(value, low, high); };
    out.money = (std::max)(0, data["tiền"].whole(400));
    out.ship = within(data["tàu"].whole(), 0, 3);
    out.paint = within(data["sơn"].whole(), 0, PAINT_COUNT - 1);
    out.cup = within(data["giải"].whole(-1), -1, 3);
    out.round = out.cup < 0 ? 0 : within(data["chặng"].whole(), 0, static_cast<int>(getCups()[out.cup].plans.size()) - 1);
    for (int i = 0; i < 4; i++) {
      const Data &own = data["gara"][std::to_string(i)];
      out.owned[i] = i == 0 || own["có"].flag();
      for (int k = 0; k < 4; k++)
        out.upgrades[i].levels[k] = within(own[PARTS[k]].whole(), 0, 5);
      out.cupPlace[i] = within(data["hạng giải"][std::to_string(i)].whole(), 0, 8);
    }
    for (int i = 0; i < 8; i++) {
      out.points[i] = (std::max)(0, data["điểm"][std::to_string(i)].whole());
      out.bestLap[i] = (std::max)(0.0f, data["vòng nhanh"][std::to_string(i)].number());
      out.bestPlace[i] = within(data["hạng"][std::to_string(i)].whole(), 0, 8);
    }
    if (!out.owned[out.ship])
      out.ship = 0;
    return out;
  }
};

// phòng trưng bày cho gara
class Showroom {
private:
  Engine &engine;
  std::deque<Model> fixed;
  std::deque<PointLight> lamps;
  std::unique_ptr<ShipBody> body;
  float clock = 0;

public:
  explicit Showroom(Engine &engine) : engine(engine) {
    Scene &scene = engine.render.getScene();
    const auto add = [&](std::shared_ptr<Mesh> mesh, const Vec3 &place, const Color &color, float gloss, float glow, const char *name) -> Model & {
      Model &one = fixed.emplace_back(place, std::move(mesh));
      one.color = color;
      one.gloss = gloss;
      one.glow = glow;
      one.name = name;
      scene.addModel(&one);
      return one;
    };
    Texture tiles = paintTexture(64, [](int x, int y) { return x % 32 < 1 || y % 32 < 1 ? Color{120, 126, 140} : Color{236, 240, 246}; });
    tiles.setReliefFromImage(2);
    Builder floor, disc, ring, wall, bars;
    floor.tile = 4;
    floor.box(Vec3(0, -0.5f, 0), Vec3(60, 1, 60));
    add(floor.build(onePicture(std::move(tiles))), Vec3(), {52, 58, 78}, 0.72f, 0, "sàn");
    disc.tube(Vec3(), 4.6f, 4.4f, 0.35f, 40);
    add(disc.build(), Vec3(), {150, 158, 176}, 0.6f, 0, "bệ xoay");
    Model &halo = add(makeRing(4.62f, 0.05f, 60, 5), Vec3(0, 0.3f, 0), {70, 210, 255}, 0, 1.8f, "viền bệ");
    halo.orientation = Quat::around(Vec3(1, 0, 0), PI / 2);
    halo.castsShadow = false;
    for (int i = 0; i < 14; i++) {
      const float angle = i * 2 * PI / 14;
      const Vec3 out(std::sin(angle), 0, std::cos(angle));
      wall.color = i % 2 ? Color{60, 66, 90} : Color{76, 84, 112};
      wall.box(out * 17 + Vec3(0, 5, 0), Vec3(7.4f, 12, 0.8f), Quat::around(Vec3(0, 1, 0), angle));
      bars.color = i % 2 ? Color{70, 210, 255} : Color{255, 80, 180};
      bars.box(out * 16.4f + Vec3(0, 5, 0), Vec3(0.22f, 10, 0.2f), Quat::around(Vec3(0, 1, 0), angle));
    }
    add(wall.build(), Vec3(), WHITE, 0.4f, 0, "vách");
    add(bars.build(), Vec3(), WHITE, 0, 1.7f, "đèn vách").castsShadow = false;
    for (const auto &[place, color] : {std::pair{Vec3(5, 7, 5), Vec3(1, 0.95f, 0.9f)}, std::pair{Vec3(-7, 5, 3), Vec3(0.3f, 0.75f, 1)}, std::pair{Vec3(2, 4, -8), Vec3(1, 0.35f, 0.7f)}}) {
      lamps.emplace_back(place, 24.0f, color, 1.25f);
      scene.addLight(&lamps.back());
    }
    lamps.front().setShadows(true);
    Render &render = engine.render;
    render.setBackground({10, 12, 26});
    render.getShader().getDistantLight().setIntensity(0);
    render.getShader().setAmbientLight(AmbientLight(Vec3(0.22f, 0.24f, 0.34f), Vec3(0.14f, 0.13f, 0.2f)));
    render.setFog(0, 0);
    render.setMist(0);
  }

  ~Showroom() {
    body.reset();
    Scene &scene = engine.render.getScene();
    for (Model &one : fixed)
      scene.removeModel(&one);
    for (PointLight &one : lamps)
      scene.removeLight(&one);
  }

  void show(int ship, const PaintJob &paint) { body = std::make_unique<ShipBody>(engine, getShips()[ship].body, paint.paint, paint.glow); }

  void update(Camera &camera, float seconds) {
    clock += seconds;
    body->pose(Vec3(0, 1.5f + 0.08f * std::sin(clock * 1.6f), 0), Quat::around(Vec3(0, 1, 0), clock * 0.5f), seconds, 0.12f);
    body->setVisible(true);
    const Vec3 eye(4.3f, 3.6f, 9.6f); // tàu nằm bên trái, bên phải để bảng
    aimAt(camera, eye, (Vec3(4.3f, 0.7f, 0) - eye).normalize(), Vec3(0, 1, 0));
    camera.fovY = 0.95f;
  }
};

class LuotSang : public Game {
private:
  enum class Page { TITLE, MAIN, CUPS, SINGLE, TRIAL, GARAGE, HELP, RACE, RESULT, STANDINGS, TROPHY };
  enum class Mode { CUP, SINGLE, TRIAL, DEMO };

  Engine *engine = nullptr;
  Camera camera;
  Profile profile;
  std::unique_ptr<Sounds> sounds;
  std::unique_ptr<Race> race;
  std::unique_ptr<Showroom> room;
  Page page = Page::TITLE;
  Mode mode = Mode::DEMO;
  int cursor = 0;
  float time = 0; // ở trang này được bao lâu
  float black = 1;
  std::function<void()> whenBlack;
  bool loading = false;
  std::string message;
  float messageLeft = 0;

  // kết quả vừa đua
  std::vector<size_t> order;
  int earned = 0;
  int singlePace = 0;
  GhostLap ghost;

  std::array<std::future<std::shared_ptr<const Sound>>, 5> composing;
  std::array<std::shared_ptr<const Sound>, 5> songs;
  int songWanted = 4, songPlaying = -1;
  VoiceId songVoice = NO_VOICE;

  std::shared_ptr<const Font> small, middle, large, big;
  int cameraMode = 0;

  bool robot = false;
  int robotCup = 0, lastPicture = -1;
  float worldClock = 0;

  // ---------------------------- ván lưu ----------------------------

  void save() {
    try {
      saveData(savePath("ho-so.json"), profile.toData());
    } catch (const std::exception &error) {
      Log::warn(std::string("Không lưu được hồ sơ: ") + error.what());
    }
  }

  void loadProfile() {
    try {
      if (const auto data = loadData(savePath("ho-so.json")))
        profile = Profile::fromData(*data);
    } catch (const std::exception &error) {
      Log::warn(std::string("Không đọc được hồ sơ: ") + error.what());
    }
  }

  static std::string ghostFile(int plan) { return "bong-ma-" + std::to_string(plan) + ".json"; }

  void saveGhost(int plan, const GhostLap &lap) {
    if (robot)
      return;
    std::string line; // gói thành một chuỗi số cho gọn
    char text[48];
    for (const auto &step : lap.steps) {
      snprintf(text, sizeof(text), "%.1f %.2f %.2f %.1f ", step[0], step[1], step[2], step[3]);
      line += text;
    }
    Data data;
    data["giây"] = lap.time;
    data["đường"] = line;
    try {
      saveData(savePath(ghostFile(plan)), data);
    } catch (const std::exception &error) {
      Log::warn(std::string("Không lưu được bóng ma: ") + error.what());
    }
  }

  static GhostLap loadGhost(int plan) {
    GhostLap lap;
    try {
      if (const auto data = loadData(savePath(ghostFile(plan)))) {
        lap.time = (*data)["giây"].number();
        const std::string line = (*data)["đường"].text();
        const char *at = line.c_str();
        char *end = nullptr;
        while (true) {
          std::array<float, 4> step;
          bool good = true;
          for (float &v : step) {
            v = std::strtof(at, &end);
            good = good && end != at && std::isfinite(v);
            at = end;
          }
          if (!good)
            break;
          lap.steps.push_back(step);
        }
      }
    } catch (const std::exception &error) {
      Log::warn(std::string("Không đọc được bóng ma: ") + error.what());
      lap = {};
    }
    return lap;
  }

  // ---------------------------- chuyển trang ----------------------------

  void fadeThen(std::function<void()> act, bool heavy = false) {
    if (whenBlack)
      return;
    whenBlack = std::move(act);
    loading = heavy;
  }

  void go(Page next, int at = 0) {
    page = next;
    cursor = at;
    time = 0;
  }

  void click(float pitch = 1) { engine->audio.play(sounds->click, {.volume = 0.5f, .pitch = pitch}); }

  void clearStage() {
    race.reset();
    room.reset();
    engine->render.setBounce(0);
    engine->render.setRush(0);
    engine->render.setLowFog(0, 1, 0);
    engine->render.setSunHaze(0);
  }

  void startRace(Mode next, int plan, int laps, float pace, int rivals, float hardness) {
    clearStage();
    mode = next;
    RaceSetup setup;
    setup.plan = plan;
    setup.laps = laps;
    setup.pace = pace;
    setup.ship = profile.getShip();
    setup.paint = PAINTS[profile.paint].paint;
    setup.glow = PAINTS[profile.paint].glow;
    setup.rivals = rivals;
    setup.hardness = hardness;
    setup.seed = static_cast<uint32_t>(plan * 31 + laps * 7 + profile.round * 13 + profile.cup * 101 + 5);
    if (next == Mode::TRIAL) {
      ghost = loadGhost(plan);
      setup.ghost = &ghost;
    }
    race = std::make_unique<Race>(*engine, setup, *sounds);
    race->cameraMode = cameraMode;
    race->autopilot = robot || next == Mode::DEMO;
    songWanted = next == Mode::DEMO ? 4 : getPlans()[plan].world;
    if (next == Mode::DEMO)
      race->clock = 0; // khỏi đếm ngược
    else
      go(Page::RACE);
    if (next == Mode::TRIAL)
      race->clock = -1.5f;
  }

  void startDemo() {
    startRace(Mode::DEMO, static_cast<int>(worldClock * 7) % 8, 50, 1.05f, 7, 0.6f);
  }

  void startCupRace() {
    const Cup &cup = getCups()[profile.cup];
    startRace(Mode::CUP, cup.plans[profile.round], 3, cup.pace, 7, cup.hardness);
  }

  void enterCup(int number) {
    if (profile.cup != number) {
      profile.cup = number;
      profile.round = 0;
      profile.points = {};
      save();
    }
    fadeThen([this] { startCupRace(); }, true);
  }

  void openGarage() {
    fadeThen([this] {
      clearStage();
      room = std::make_unique<Showroom>(*engine);
      room->show(profile.ship, PAINTS[profile.paint]);
      songWanted = 4;
      go(Page::GARAGE);
    });
  }

  void backToMenu(int at = 0) {
    fadeThen([this, at] {
      startDemo();
      go(Page::MAIN, at);
    }, true);
  }

  // cuộc đua xong: tính tiền, tính điểm
  void settle() {
    static const int MONEY[] = {500, 380, 300, 240, 190, 150, 120, 100}, POINTS[] = {10, 8, 6, 5, 4, 3, 2, 1};
    order = race->getOrder();
    const int plan = race->getSetup().plan, place = race->racers[0].place;
    earned = 0;
    if (mode == Mode::CUP || mode == Mode::SINGLE) {
      const float rich = mode == Mode::CUP ? 1 + profile.cup * 0.45f : 0.5f + singlePace * 0.2f;
      earned = static_cast<int>(MONEY[place - 1] * rich) / 10 * 10 + race->racers[0].downs * 40;
      profile.money += earned;
      if (profile.bestPlace[plan] == 0 || place < profile.bestPlace[plan])
        profile.bestPlace[plan] = place;
      if (mode == Mode::CUP)
        for (size_t i = 0; i < order.size(); i++)
          profile.points[order[i]] += POINTS[i];
    }
    if (const float lap = race->racers[0].bestLap; lap > 0 && (profile.bestLap[plan] <= 0 || lap < profile.bestLap[plan]))
      profile.bestLap[plan] = lap;
    save();
    engine->audio.play(place <= 3 ? sounds->win : sounds->lose, {.volume = 0.8f, .priority = 1});
    if (robot || engine->option("--duong"))
      Log::info(std::string(getPlans()[plan].name) + ": hạng " + std::to_string(place) + ", " + clockText(race->racers[0].finishTime) + ", vòng nhanh " +
                clockText(race->racers[0].bestLap) + ", khiên còn " + std::to_string(static_cast<int>(race->racers[0].ride.shield)));
  }

  std::vector<size_t> getStandings() const {
    std::vector<size_t> table(8);
    for (size_t i = 0; i < 8; i++)
      table[i] = i;
    std::stable_sort(table.begin(), table.end(), [&](size_t a, size_t b) { return profile.points[a] > profile.points[b]; });
    return table;
  }

  static std::string racerName(size_t number) { return number == 0 ? "Bạn" : getRivals()[number - 1].name; }

  int cupPlaceNow() const {
    const auto table = getStandings();
    return static_cast<int>(std::find(table.begin(), table.end(), size_t{0}) - table.begin()) + 1;
  }

  void nextRound() {
    const Cup &cup = getCups()[profile.cup];
    if (profile.round + 1 < static_cast<int>(cup.plans.size())) {
      profile.round++;
      save();
      fadeThen([this] { startCupRace(); }, true);
      return;
    }
    const int place = cupPlaceNow();
    if (place <= 3)
      profile.money += cup.prize * (4 - place) / 3;
    int &best = profile.cupPlace[profile.cup];
    if (best == 0 || place < best)
      best = place;
    if (robot)
      Log::info(std::string(cup.name) + ": hạng " + std::to_string(place) + ", " + std::to_string(profile.points[0]) + " điểm");
    engine->audio.play(place <= 3 ? sounds->win : sounds->lose, {.volume = 0.9f, .priority = 1});
    go(Page::TROPHY);
  }

  void leaveCup() {
    fadeThen([this] { // chờ tối hẳn mới xóa, vì bảng điểm còn đang hiện
      profile.cup = -1;
      profile.round = 0;
      profile.points = {};
      save();
      startDemo();
      go(Page::MAIN);
    }, true);
  }

  // ---------------------------- phím ----------------------------

  bool pressed(std::initializer_list<Key> keys) const {
    return std::any_of(keys.begin(), keys.end(), [&](Key key) { return engine->input.wasPressed(key); });
  }
  bool up() const { return pressed({Key::Up, Key::W}); }
  bool down() const { return pressed({Key::Down, Key::S}); }
  bool left() const { return pressed({Key::Left, Key::A}); }
  bool right() const { return pressed({Key::Right, Key::D}); }
  bool yes() const { return pressed({Key::Enter, Key::Space}); }
  bool back() const { return pressed({Key::Q, Key::X}); }

  void moveCursor(int count) {
    if (up()) {
      cursor = (cursor + count - 1) % count;
      click();
    } else if (down()) {
      cursor = (cursor + 1) % count;
      click();
    }
  }

  void updateMenu() {
    switch (page) {
    case Page::TITLE:
      if (yes()) {
        click(1.3f);
        go(Page::MAIN);
      }
      break;
    case Page::MAIN:
      moveCursor(5);
      if (yes()) {
        click(1.3f);
        if (cursor == 0)
          go(Page::CUPS, (std::max)(0, profile.cup));
        else if (cursor == 1)
          go(Page::SINGLE);
        else if (cursor == 2)
          go(Page::TRIAL);
        else if (cursor == 3)
          openGarage();
        else
          go(Page::HELP);
      } else if (back()) {
        go(Page::TITLE);
      }
      break;
    case Page::CUPS:
      moveCursor(4);
      if (yes()) {
        if (profile.isCupOpen(cursor)) {
          click(1.3f);
          enterCup(cursor);
        } else {
          tell("Phải vào top 3 giải trước");
        }
      } else if (back()) {
        go(Page::MAIN, 0);
      }
      break;
    case Page::SINGLE:
    case Page::TRIAL:
      moveCursor(8);
      if (page == Page::SINGLE && (left() || right())) {
        singlePace = (singlePace + (right() ? 1 : 3)) % 4;
        click();
      }
      if (yes()) {
        if (!profile.isPlanOpen(cursor)) {
          tell("Vào top 3 Cúp Neon để mở");
        } else {
          click(1.3f);
          const int plan = cursor;
          if (page == Page::SINGLE)
            fadeThen([this, plan] { startRace(Mode::SINGLE, plan, 3, getCups()[singlePace].pace, 7, getCups()[singlePace].hardness); }, true);
          else
            fadeThen([this, plan] { startRace(Mode::TRIAL, plan, 99, 1.09f, 0, 0); }, true);
        }
      } else if (back()) {
        go(Page::MAIN, page == Page::SINGLE ? 1 : 2);
      }
      break;
    case Page::GARAGE:
      updateGarage();
      break;
    case Page::HELP:
      if (yes() || back())
        go(Page::MAIN, 4);
      break;
    default:
      break;
    }
  }

  void tell(const std::string &text) {
    message = text;
    messageLeft = 2.5f;
    click(0.6f);
  }

  int upgradePrice(int ship, int level) const { return (180 + 190 * level) * (4 + ship) / 4 / 10 * 10; }

  void updateGarage() {
    // dòng 0: tàu, dòng 1: sơn, dòng 2 tới 5: nâng cấp
    moveCursor(6);
    const int step = static_cast<int>(right()) - static_cast<int>(left());
    if (cursor == 0 && step) {
      profile.ship = (profile.ship + step + 4) % 4;
      room->show(profile.ship, PAINTS[profile.paint]);
      click();
    } else if (cursor == 1 && step) {
      profile.paint = (profile.paint + step + PAINT_COUNT) % PAINT_COUNT;
      room->show(profile.ship, PAINTS[profile.paint]);
      click();
    }
    const auto spend = [&](int price) {
      if (profile.money < price) {
        tell("Chưa đủ tiền");
        return false;
      }
      profile.money -= price;
      engine->audio.play(sounds->guard, {.volume = 0.6f});
      return true;
    };
    if (yes()) {
      if (!profile.owned[profile.ship]) {
        if (spend(getShips()[profile.ship].price))
          profile.owned[profile.ship] = true;
      } else if (cursor >= 2) {
        int &level = profile.upgrades[profile.ship].levels[cursor - 2];
        if (level >= 5)
          tell("Đã nâng hết cỡ");
        else if (spend(upgradePrice(profile.ship, level)))
          level++;
      }
      save();
    }
    if (back()) {
      if (!profile.owned[profile.ship]) // xem thôi chứ chưa mua: về lại tàu mình có
        profile.ship = static_cast<int>(std::find(profile.owned.rbegin(), profile.owned.rend(), true).base() - profile.owned.begin()) - 1;
      save();
      backToMenu(3);
    }
  }

  Control readPilot() const {
    const Actions &actions = engine->actions;
    Control control;
    control.steer = actions.axis("sang phải", "sang trái");
    if (control.steer == 0)
      control.steer = static_cast<float>(engine->input.isDown(Key::Right) - engine->input.isDown(Key::Left));
    control.gas = actions.isDown("ga") || engine->input.isDown(Key::Up);
    control.brake = actions.isDown("phanh") || engine->input.isDown(Key::Down);
    control.airLeft = actions.isDown("cánh trái");
    control.airRight = actions.isDown("cánh phải");
    control.boost = actions.isDown("đốt khiên");
    control.fire = actions.wasPressed("bắn");
    control.absorb = actions.wasPressed("đổi lấy khiên");
    return control;
  }
  float steerShown = 0;

  void updateRace(float seconds) {
    Control control;
    if (!robot) {
      control = readPilot();
      // bàn phím chỉ có bấm hay không, nên cho tay lái đi dần tới chứ đừng bẻ cái rụp
      steerShown += (control.steer - steerShown) * (std::min)(1.0f, seconds * (control.steer == 0 ? 12 : 8));
      control.steer = steerShown;
    }
    race->update(seconds, control);
    if (race->newLap) {
      race->newLap = false;
      profile.bestLap[race->getSetup().plan] = race->best.time;
      saveGhost(race->getSetup().plan, race->best);
      save();
    }
    if (engine->actions.wasPressed("góc nhìn")) {
      cameraMode = (cameraMode + 1) % 3;
      race->cameraMode = cameraMode;
    }
    if (race->over && race->overTime > 3.2f && page == Page::RACE) {
      settle();
      go(Page::RESULT);
    }
  }

  void updateSongs() {
    for (size_t i = 0; i < composing.size(); i++)
      if (composing[i].valid() && composing[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        songs[i] = composing[i].get();
    if (songWanted != songPlaying && songs[songWanted]) {
      engine->audio.stop(songVoice, 0.8f);
      songVoice = engine->audio.play(songs[songWanted], {.volume = songWanted == 4 ? 0.3f : 0.36f, .loop = true, .priority = 1, .group = "nhạc"});
      songPlaying = songWanted;
    }
  }

  void robotStep() { // máy bấm tiếp hộ
    if (whenBlack || (engine->option("--anh") && time < 1.2f && page != Page::RACE))
      return;
    if (page == Page::TITLE || page == Page::MAIN) {
      if (const auto plan = engine->option("--duong")) {
        const int number = std::clamp(std::atoi(plan->c_str()), 0, 7), laps = std::atoi(engine->option("--vong").value_or("1").c_str());
        singlePace = std::clamp(std::atoi(engine->option("--hang").value_or("0").c_str()), 0, 3);
        fadeThen([this, number, laps] { startRace(Mode::SINGLE, number, (std::max)(1, laps), getCups()[singlePace].pace, 7, getCups()[singlePace].hardness); }, true);
      } else {
        enterCup(robotCup);
      }
    } else if (page == Page::RESULT) {
      if (engine->option("--duong"))
        engine->running = false;
      else
        nextRound();
    } else if (page == Page::TROPHY) {
      const int place = cupPlaceNow();
      if (place > 3 && ++robotTries > 6)
        throw std::runtime_error("Máy không lọt top 3 giải " + std::string(getCups()[robotCup].name));
      if (place <= 3) {
        robotCup++;
        robotTries = 0;
      }
      // có tiền thì nâng cấp, như người chơi thật
      for (bool bought = true; bought;) {
        bought = false;
        int cheapest = 0;
        for (int k = 1; k < 4; k++)
          if (profile.upgrades[profile.ship].levels[k] < profile.upgrades[profile.ship].levels[cheapest])
            cheapest = k;
        int &level = profile.upgrades[profile.ship].levels[cheapest];
        if (level < 5 && profile.money >= upgradePrice(profile.ship, level)) {
          profile.money -= upgradePrice(profile.ship, level);
          level++;
          bought = true;
        }
      }
      if (robotCup >= 4) {
        Log::info("Máy đã qua cả bốn giải");
        engine->running = false;
      } else {
        fadeThen([this] {
          profile.cup = -1;
          go(Page::MAIN);
        });
      }
    }
  }
  int robotTries = 0;

public:
  void start(Engine &engine) override {
    this->engine = &engine;
    robot = engine.option("--may").has_value();
    for (int i = 0; i < 5; i++)
      composing[i] = std::async(std::launch::async, composeSong, i);
    Actions &actions = engine.actions;
    actions.add("ga", {Key::W});
    actions.add("phanh", {Key::S});
    actions.add("sang trái", {Key::A});
    actions.add("sang phải", {Key::D});
    actions.add("cánh trái", {Key::Q});
    actions.add("cánh phải", {Key::E});
    actions.add("đốt khiên", {Key::Shift});
    actions.add("bắn", {Key::Space});
    actions.add("đổi lấy khiên", {Key::F});
    actions.add("góc nhìn", {Key::C});
    actions.add("tạm dừng", {Key::P});
    engine.shortcuts = {{"Mũi tên", "lái, ga, phanh"}, {"Enter, X", "chọn, quay lại trong menu"}};
    small = engine.assets.font("tahoma.ttf", 10);
    middle = engine.assets.font("tahomabd.ttf", 12);
    large = engine.assets.font("tahomabd.ttf", 20);
    big = engine.assets.font("tahomabd.ttf", 32);

    Render &render = engine.render;
    render.setShadows(1024, 34);
    render.setBloom(0.7f, 0.85f);
    render.setStreaks(0.55f);
    render.setGrade(1.18f, 1.08f);
    render.setLetterClarity(0.6f, 0.8f);
    render.setSkyOcclusion(false); // đường bay giữa trời, chỗ nào cũng thoáng
    camera.aspect = engine.getAspect();
    camera.zNear = 0.2f;
    camera.zFar = 1100;
    render.getScene().set_camera(&camera);
    sounds = std::make_unique<Sounds>();
    if (!robot)
      loadProfile();
    startDemo();
    go(Page::TITLE);
  }

  void update(Engine &engine) override {
    const float seconds = engine.step;
    worldClock += seconds;
    time += seconds;
    messageLeft -= seconds;
    updateSongs();
    if (page == Page::RACE && engine.actions.wasPressed("tạm dừng")) {
      engine.paused = true;
      engine.audio.setPaused(true);
      cursor = 0;
      return;
    }
    if (whenBlack) {
      black = (std::min)(1.0f, black + seconds * 4);
      if (black >= 1 && (!loading || blackShown)) {
        blackShown = false;
        std::exchange(whenBlack, nullptr)();
      }
    } else {
      black = (std::max)(0.0f, black - seconds * 2);
      if (robot)
        robotStep();
      else if (page == Page::RESULT || page == Page::STANDINGS || page == Page::TROPHY)
        updateAfterRace();
      else if (page != Page::RACE)
        updateMenu();
    }
    const int speed = robot && page == Page::RACE ? std::clamp(std::atoi(engine.option("--may")->c_str()), 1, 40) : 1;
    for (int i = 0; i < speed && race; i++) {
      if (page == Page::RACE)
        updateRace(seconds);
      else
        race->update(seconds, Control());
    }
    if (room)
      room->update(camera, seconds);
    else if (race && mode == Mode::DEMO)
      std::fmod(worldClock, 24.0f) < 12 ? race->flyBy(camera, worldClock) : race->aimCamera(camera, seconds);
    else if (race && page == Page::RACE && race->clock < -2.6f && !robot && mode != Mode::TRIAL)
      race->flyBy(camera, race->clock + 8);
    else if (race)
      race->aimCamera(camera, seconds * speed);
    engine.audio.setListener(camera.pos, camera.getForward(), camera.getUp());
    if (race) {
      engine.stats.set("tốc độ", race->racers[0].ride.getSpeed() * 3.6f);
      engine.stats.set("quãng", race->racers[0].ride.s);
      engine.stats.set("khiên", race->racers[0].ride.shield);
    }
  }
  bool blackShown = false; // đã vẽ được một khung tối có chữ "đang dựng đường"

  void updateAfterRace() {
    if (time < 0.8f || !yes())
      return;
    click(1.2f);
    if (page == Page::RESULT) {
      if (mode == Mode::CUP)
        go(Page::STANDINGS);
      else
        backToMenu(1);
    } else if (page == Page::STANDINGS) {
      nextRound();
    } else {
      leaveCup();
    }
  }

  void updatePaused(Engine &engine) override {
    if (engine.actions.wasPressed("tạm dừng") || pressed({Key::Enter})) {
      engine.paused = false;
      engine.audio.setPaused(false);
    } else if (pressed({Key::X})) { // bỏ cuộc: giải vẫn giữ nguyên chặng đang đua dở
      engine.paused = false;
      engine.audio.setPaused(false);
      backToMenu();
    } else if (pressed({Key::R}) && race) {
      engine.paused = false;
      engine.audio.setPaused(false);
      const RaceSetup again = race->getSetup();
      const Mode same = mode;
      fadeThen([this, again, same] { startRace(same, again.plan, again.laps, again.pace, again.rivals, again.hardness); }, true);
    }
  }

  void draw(Engine &engine, Canvas &canvas) override {
    drawScreen(engine, canvas);
    if (const auto folder = engine.option("--anh")) {
      const int now = static_cast<int>(race && page == Page::RACE ? (race->clock + 5) * 1 : worldClock);
      if (now != lastPicture) {
        lastPicture = now;
        char name[48];
        snprintf(name, sizeof(name), "%04d-%d.png", ++pictures, race ? race->getSetup().plan : 9);
        savePicture(std::filesystem::path(*folder) / name, engine.render.getFrameBuffer(), 1);
      }
    }
  }
  int pictures = 0;

private:
  // ---------------------------- vẽ chữ và thanh ----------------------------

  const Font &fitting(const std::string &text, int width) const {
    for (const auto &font : {big, large})
      if (font->measure(text) < width)
        return *font;
    return *middle;
  }

  static void bar(Canvas &canvas, const Rect &area, float share, const Color &color) {
    canvas.fillRect({area.x - 1, area.y - 1, area.width + 2, area.height + 2}, {4, 5, 12}, 0.9f);
    canvas.fillRect({area.x, area.y, static_cast<int>(area.width * std::clamp(share, 0.0f, 1.0f) + 0.5f), area.height}, color, 0.95f);
  }

  void drawHud(Canvas &canvas) {
    const int width = canvas.getWidth(), height = canvas.getHeight(), half = width / 2, unit = (std::max)(1, height / 130);
    const Race::Racer &me = race->racers[0];
    const Ride &ride = me.ride;
    const int row = small->getLineHeight();
    // tốc độ và khiên, góc dưới bên trái
    const int wide = width * 28 / 100, left = 3 * unit + 1, low = height - 5 * unit - 2;
    const float share = ride.shield / ride.spec.shield;
    bar(canvas, {left, low, wide, 3 * unit}, share, share < 0.3f ? Color{255, 70, 60} : ride.boosting ? Color{255, 190, 70} : Color{70, 210, 255});
    const std::string speed = std::to_string(static_cast<int>(ride.getSpeed() * 3.6f));
    const Font &digits = height >= 180 ? *big : *large;
    if (engine->render.drawsLetters()) { // vẽ bằng ký tự thì số to phải có nền tối mới đọc được
      canvas.fillRect({left - 2, low - digits.getLineHeight() - unit, digits.measure(speed) + 32, digits.getLineHeight()}, {3, 4, 10}, 0.85f);
      const int box = digits.measure("8") + middle->measure("/8") + 10;
      canvas.fillRect({width - box - 3, 2, box, digits.getLineHeight()}, {3, 4, 10}, 0.85f);
    }
    canvas.drawText(digits, speed, left, low - digits.getLineHeight() - unit, {ride.turbo > 0 ? GOLD : WHITE, 1, true, Align::LEFT});
    canvas.drawText(*small, "km/h", left + digits.measure(speed) + 3, low - row - unit * 2, {PALE, 0.9f, true, Align::LEFT});
    // hạng và vòng, góc trên bên phải
    if (mode == Mode::TRIAL) {
      canvas.drawText(*middle, "Vòng " + clockText(ride.laps > 0 ? race->clock - me.lapStart : 0), width - 5, 3, {WHITE, 1, true, Align::RIGHT});
      canvas.drawText(*small, "Nhanh nhất " + clockText(race->best.time > 0 ? race->best.time : 0), width - 5, 4 + middle->getLineHeight(), {GOLD, 1, true, Align::RIGHT});
    } else {
      const std::string place = std::to_string(me.place), rest = "/" + std::to_string(race->racers.size());
      canvas.drawText(*middle, rest, width - 5, 3 + digits.getLineHeight() - middle->getLineHeight(), {PALE, 1, true, Align::RIGHT});
      canvas.drawText(digits, place, width - 7 - middle->measure(rest), 2, {me.place <= 3 ? GOLD : WHITE, 1, true, Align::RIGHT});
      canvas.drawText(*small, "Vòng " + std::to_string(race->getLap()) + "/" + std::to_string(race->getSetup().laps), width - 5, 3 + digits.getLineHeight(), {WHITE, 1, true, Align::RIGHT});
      canvas.drawText(*small, clockText((std::max)(0.01f, me.finished ? me.finishTime : race->clock)), width - 5, 3 + digits.getLineHeight() + row, {PALE, 1, true, Align::RIGHT});
    }
    // vũ khí đang cầm
    if (me.item != Item::NONE) {
      static const Color HUES[] = {WHITE, {255, 120, 60}, {255, 80, 110}, {210, 140, 255}, {110, 220, 255}, {255, 220, 90}};
      const Color hue = HUES[static_cast<int>(me.item)];
      const std::string text = nameOf(me.item);
      const int box = middle->measure(text) + 14;
      canvas.fillRect({half - box / 2, height - middle->getLineHeight() - 6 * unit, box, middle->getLineHeight() + 4}, {6, 8, 18}, 0.8f);
      canvas.drawRect({half - box / 2, height - middle->getLineHeight() - 6 * unit, box, middle->getLineHeight() + 4}, hue);
      canvas.drawText(*middle, text, half, height - middle->getLineHeight() - 6 * unit + 2, {hue, 1, true, Align::CENTER});
    }
    drawMap(canvas);
    if (race->clock < 0 && race->clock > -3.05f && mode != Mode::DEMO) {
      const std::string count = std::to_string(static_cast<int>(std::ceil(-race->clock)));
      canvas.drawText(*big, count, half, height / 3, {GOLD, 1, true, Align::CENTER});
    }
    if (race->noticeLeft > 0) {
      const Font &font = large->measure(race->notice) < width * 9 / 10 ? *large : *middle;
      canvas.drawText(font, race->notice, half, height * 27 / 100, {WHITE, smoothStep(race->noticeLeft / 0.4f), true, Align::CENTER});
    }
    if (ride.shield < ride.spec.shield * 0.25f && ride.broken <= 0 && std::fmod(worldClock, 0.5f) < 0.3f)
      canvas.drawText(*small, "KHIÊN YẾU", left, low - digits.getLineHeight() - unit - row, {{255, 90, 70}, 1, true, Align::LEFT});
  }

  void drawMap(Canvas &canvas) {
    const Track &track = race->track;
    const int size = canvas.getHeight() * 24 / 100, right = canvas.getWidth() - 6, bottom = canvas.getHeight() - 5;
    Vec3 low = track.getSample(0).place, high = low;
    for (size_t i = 0; i < track.getSampleCount(); i += 8) {
      const Vec3 &p = track.getSample(i).place;
      low = Vec3((std::min)(low.x, p.x), 0, (std::min)(low.z, p.z));
      high = Vec3((std::max)(high.x, p.x), 0, (std::max)(high.z, p.z));
    }
    const float scale = size / (std::max)(high.x - low.x, high.z - low.z);
    const auto spot = [&](const Vec3 &p) { return std::pair{right - static_cast<int>((high.x - p.x) * scale), bottom - static_cast<int>((high.z - p.z) * scale)}; };
    for (size_t i = 0; i < track.getSampleCount(); i += 5) {
      const auto [x, y] = spot(track.getSample(i).place);
      canvas.fillRect({x, y, 1, 1}, {150, 170, 200}, 0.8f);
    }
    const int dot = (std::max)(1, canvas.getHeight() / 130);
    for (size_t i = race->racers.size(); i-- > 0;) {
      const auto [x, y] = spot(track.at(race->racers[i].ride.s).place);
      const int r = i == 0 ? dot + 1 : dot;
      canvas.fillRect({x - r / 2, y - r / 2, r + 1, r + 1}, i == 0 ? WHITE : race->racers[i].glow, 1);
    }
  }

  // bảng chữ căn giữa, dòng đang chọn thì sáng
  void drawList(Canvas &canvas, const std::string &title, const std::vector<std::pair<std::string, std::string>> &rows, const std::string &foot, int limit = 0) {
    const int width = canvas.getWidth(), height = canvas.getHeight(), row = small->getLineHeight() + (height >= 180 && rows.size() < 8 ? 4 : 1);
    const int wide = (std::min)(width - 8, limit ? limit : 230), left = (width - wide) / 2, head = middle->getLineHeight() + 4;
    // màn hình thấp thì chỉ hiện vài dòng quanh dòng đang chọn
    const int room = (std::max)(3, (height - head - row - 14) / row), count = static_cast<int>(rows.size());
    const int shown = (std::min)(count, room), first = std::clamp(cursor - shown / 2, 0, count - shown);
    const int tall = head + shown * row + row + 8, top = (std::max)(1, (height - tall) / 2);
    canvas.fillRect({left, top, wide, tall}, NIGHT, 0.82f);
    canvas.drawRect({left, top, wide, tall}, {70, 210, 255}, 0.7f);
    canvas.drawText(*middle, title, width / 2, top + 3, {GOLD, 1, true, Align::CENTER});
    for (int i = 0; i < shown; i++) {
      const int number = first + i, y = top + head + i * row;
      const bool chosen = number == cursor;
      if (chosen)
        canvas.fillRect({left + 2, y - 1, wide - 4, row}, {40, 110, 170}, 0.85f);
      canvas.drawText(*small, rows[number].first, left + 7, y, {chosen ? WHITE : PALE, 1, true, Align::LEFT});
      canvas.drawText(*small, rows[number].second, left + wide - 7, y, {chosen ? GOLD : DIM, 1, true, Align::RIGHT});
    }
    canvas.drawText(*small, messageLeft > 0 ? message : foot, width / 2, top + tall - row - 1, {messageLeft > 0 ? Color{255, 130, 100} : DIM, 1, true, Align::CENTER});
  }

  void drawGarage(Canvas &canvas) {
    const ShipSpec &spec = getShips()[profile.ship];
    const Upgrades &own = profile.upgrades[profile.ship];
    const bool mine = profile.owned[profile.ship];
    std::vector<std::pair<std::string, std::string>> rows = {{std::string("< ") + spec.name + " >", mine ? spec.maker : "giá " + std::to_string(spec.price)}, {std::string("< Sơn ") + PAINTS[profile.paint].name + " >", ""}};
    for (int k = 0; k < 4; k++) {
      std::string level;
      for (int i = 0; i < 5; i++)
        level += i < own.levels[k] ? "#" : "-";
      rows.emplace_back(std::string(PARTS[k]) + "  " + level, !mine ? "" : own.levels[k] >= 5 ? "hết cỡ" : std::to_string(upgradePrice(profile.ship, own.levels[k])));
    }
    const int width = canvas.getWidth(), height = canvas.getHeight(), row = small->getLineHeight() + (height >= 180 ? 3 : 0);
    const int wide = (std::min)(width * 56 / 100, 200), left = width - wide - 3, top = (std::max)(1, (height - row * 8 - 8) / 2), tall = row * 8 + 6;
    canvas.fillRect({left, top, wide, tall}, NIGHT, 0.8f);
    canvas.drawRect({left, top, wide, tall}, PAINTS[profile.paint].glow, 0.7f);
    canvas.drawText(*small, "GARA", left + 5, top + 2, {GOLD, 1, true, Align::LEFT});
    canvas.drawText(*small, std::to_string(profile.money) + " xu", left + wide - 5, top + 2, {GOLD, 1, true, Align::RIGHT});
    for (size_t i = 0; i < rows.size(); i++) {
      const int y = top + 3 + static_cast<int>(i + 1) * row;
      const bool chosen = static_cast<int>(i) == cursor;
      if (chosen)
        canvas.fillRect({left + 2, y - 1, wide - 4, row}, {40, 110, 170}, 0.85f);
      canvas.drawText(*small, rows[i].first, left + 5, y, {chosen ? WHITE : PALE, 1, true, Align::LEFT});
      canvas.drawText(*small, rows[i].second, left + wide - 5, y, {chosen ? GOLD : DIM, 1, true, Align::RIGHT});
    }
    canvas.drawText(*small, messageLeft > 0 ? message : mine ? "Enter nâng cấp, X quay lại" : "Enter mua tàu này, X quay lại", left + wide / 2, top + tall - row - 1,
                    {messageLeft > 0 ? Color{255, 130, 100} : DIM, 1, true, Align::CENTER});
  }

  void drawResult(Canvas &canvas) {
    const auto placeText = [](int i) { return std::to_string(i + 1) + ". "; };
    std::vector<std::pair<std::string, std::string>> rows;
    if (page == Page::RESULT) {
      for (size_t i = 0; i < order.size(); i++) {
        const Race::Racer &one = race->racers[order[i]];
        rows.emplace_back(placeText(static_cast<int>(i)) + one.name, one.finished ? clockText(one.finishTime) : "đang chạy");
        if (order[i] == 0)
          cursor = static_cast<int>(i);
      }
      drawList(canvas, std::string(getPlans()[race->getSetup().plan].name) + ": hạng " + std::to_string(cursor + 1), rows, "Được " + std::to_string(earned) + " xu. Enter đi tiếp", 210);
    } else {
      const std::vector<size_t> table = getStandings();
      for (size_t i = 0; i < table.size(); i++) {
        rows.emplace_back(placeText(static_cast<int>(i)) + racerName(table[i]), std::to_string(profile.points[table[i]]) + " điểm");
        if (table[i] == 0)
          cursor = static_cast<int>(i);
      }
      const Cup &cup = getCups()[profile.cup];
      if (page == Page::STANDINGS)
        drawList(canvas, std::string(cup.name) + " " + std::to_string(profile.round + 1) + "/" + std::to_string(cup.plans.size()), rows, "Enter đi tiếp", 210);
      else
        drawList(canvas, cursor == 0 ? std::string("VÔ ĐỊCH ") + cup.name + "!" : cursor < 3 ? std::string("Hạng ") + std::to_string(cursor + 1) + " " + cup.name : "Chưa qua, thử lại nhé",
                 rows, cursor < 3 ? "Thưởng " + std::to_string(cup.prize * (4 - cursor - 1) / 3) + " xu. Enter" : "Vào top 3 mới mở giải sau. Enter", 210);
    }
  }

  void drawScreen(Engine &engine, Canvas &canvas) {
    const int width = canvas.getWidth(), height = canvas.getHeight(), half = width / 2;
    const auto centre = [&](const Font &font, const std::string &text, int y, const Color &color, float alpha = 1) {
      canvas.drawText(font, text, half, y, {color, alpha, true, Align::CENTER});
    };
    const auto lapOf = [&](int plan) { return profile.bestLap[plan] > 0 ? clockText(profile.bestLap[plan]) : std::string(); };
    switch (page) {
    case Page::TITLE:
      centre(fitting("LƯỚT SÁNG", width * 9 / 10), "LƯỚT SÁNG", height / 4, WHITE);
      if (std::fmod(time, 1.2f) < 0.85f)
        centre(*middle, "Bấm Enter", height * 7 / 10, GOLD);
      break;
    case Page::MAIN:
      drawList(canvas, "LƯỚT SÁNG", {{"Giải đấu", profile.cup >= 0 ? "đang dở" : ""}, {"Đua lẻ", ""}, {"Chạy tính giờ", ""}, {"Gara", std::to_string(profile.money) + " xu"}, {"Cách chơi", ""}}, "W S chọn, Enter vào", 190);
      break;
    case Page::CUPS: {
      std::vector<std::pair<std::string, std::string>> rows;
      for (int i = 0; i < 4; i++) {
        const Cup &cup = getCups()[i];
        rows.emplace_back(cup.name, !profile.isCupOpen(i) ? "khóa" : profile.cup == i ? "chặng " + std::to_string(profile.round + 1) + "/" + std::to_string(cup.plans.size()) : profile.cupPlace[i] ? "hạng " + std::to_string(profile.cupPlace[i]) : std::to_string(cup.plans.size()) + " chặng");
      }
      drawList(canvas, "GIẢI ĐẤU", rows, "Enter vào đua, X quay lại", 200);
      break;
    }
    case Page::SINGLE:
    case Page::TRIAL: {
      std::vector<std::pair<std::string, std::string>> rows;
      for (int i = 0; i < 8; i++)
        rows.emplace_back(getPlans()[i].name, !profile.isPlanOpen(i) ? "khóa" : page == Page::TRIAL ? lapOf(i) : getWorld(getPlans()[i].world).name);
      static const char *PACES[] = {"Tập sự", "Tay đua", "Cao thủ", "Ánh sáng"};
      drawList(canvas, page == Page::SINGLE ? std::string("ĐUA LẺ  < ") + PACES[singlePace] + " >" : "CHẠY TÍNH GIỜ", rows, page == Page::SINGLE ? "A D đổi hạng, X quay lại" : "Đua với bóng ma, X quay lại", 220);
      break;
    }
    case Page::GARAGE:
      drawGarage(canvas);
      break;
    case Page::HELP:
      cursor = -1;
      drawList(canvas, "CÁCH CHƠI", {{"W, S", "ga, phanh"}, {"A, D", "lái"}, {"Q, E", "bẻ gắt ở khúc cua"}, {"Shift", "đốt khiên để chạy nhanh"}, {"Space", "dùng vũ khí"}, {"F", "đổi vũ khí lấy khiên"}, {"C", "đổi góc nhìn"}, {"Làn xanh lá", "hồi khiên"}}, "Enter quay lại", 230);
      cursor = 0;
      break;
    case Page::RACE:
      if (mode != Mode::TRIAL && race->clock < -2.6f && !robot) {
        const TrackPlan &plan = getPlans()[race->getSetup().plan];
        centre(fitting(plan.name, width * 9 / 10), plan.name, height / 4, WHITE);
        centre(*small, std::string(getWorld(plan.world).name) + ". " + getWorld(plan.world).mood, height / 4 + big->getLineHeight(), GOLD);
      } else {
        drawHud(canvas);
      }
      break;
    default:
      drawResult(canvas);
    }
    if (black > 0) {
      canvas.fillRect({0, 0, width, height}, {6, 7, 16}, smoothStep(black));
      if (whenBlack && loading && black >= 1) {
        centre(*middle, "Đang dựng đường đua...", half > 0 ? height / 2 - 6 : 0, PALE);
        blackShown = true;
      }
    }
    if (engine.paused) {
      canvas.fillRect({0, 0, width, height}, {6, 7, 16}, 0.6f);
      centre(fitting("Tạm dừng", width * 9 / 10), "Tạm dừng", height / 4, WHITE);
      const int row = small->getLineHeight() + 3;
      centre(*small, "P  chạy tiếp", height / 2, PALE);
      centre(*small, "R  đua lại từ đầu", height / 2 + row, PALE);
      centre(*small, "X  về menu", height / 2 + row * 2, PALE);
    }
  }
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"Lướt Sáng";
  config.saveName = "luot_sang";
  return runGame(argc, argv, config, std::make_unique<LuotSang>());
}
