/**
 * Mặt Trời Vỡ: hiệp sĩ đi tìm năm mảnh mặt trời. Vùng 1: Rừng hoàng hôn.
 * W A S D chạy, Space nhảy, Shift lăn né, chuột trái chém (bấm liền ba lần), chuột phải giơ khiên, Q khóa mục tiêu,
 * R uống thuốc, E dùng, P tạm dừng. Khiên giơ đúng lúc đòn tới thì quái mất đà.
 * --may: máy tự chơi, để thử xem có đi được từ đầu tới cuối không. --cho=x,z,hướng: đứng sẵn ở đâu đó.
 */
#include "engine/platform/ImageFile.h"
#include "engine/platform/Log.h"
#include "games/mat_troi_vo/Foe.h"
#include "games/mat_troi_vo/Forest.h"
#include <future>

static const Color WARM{255, 236, 204}, GOLD{255, 200, 96};

// Nhạc nền 32 giây, lặp được. Hai lớp cùng nhịp: lúc nào cũng có lớp êm, đánh nhau thì thêm trống và bè trầm.
static std::shared_ptr<const Sound> composeCalm() {
  static const int CHORDS[8][4] = {{45, 60, 64, 69}, {41, 60, 65, 69}, {48, 60, 64, 67}, {43, 59, 62, 67},
                                   {45, 60, 64, 72}, {41, 57, 65, 72}, {38, 57, 62, 65}, {40, 56, 59, 64}};
  static const int TUNE[32] = {76, 0, 0, 72, 0, 74, 76, 0, 79, 0, 76, 0, 74, 0, 0, 0, 72, 0, 76, 0, 81, 0, 79, 76, 77, 0, 74, 0, 71, 0, 0, 0};
  Synth song(36);
  for (int i = 0; i < 8; i++) {
    const float at = i * 4.0f;
    for (int k = 1; k < 4; k++)
      song.add(Synth::PAD, at, 4.6f, static_cast<float>(CHORDS[i][k] - 12), 0.13f, (k - 2) * 0.5f);
    song.add(Synth::BASS, at, 3.6f, static_cast<float>(CHORDS[i][0] - 12), 0.22f);
    for (int k = 0; k < 8; k++)
      song.add(Synth::PLUCK, at + k * 0.5f, 1.2f, static_cast<float>(CHORDS[i][1 + (k * 2 + k / 3) % 3]), k % 4 ? 0.06f : 0.1f, k % 2 ? 0.5f : -0.5f);
  }
  for (int i = 0; i < 32; i++)
    if (TUNE[i])
      song.add(Synth::CHOIR, i * 1.0f, 1.9f, static_cast<float>(TUNE[i] - 12), 0.1f, 0.1f);
  song.echo(0.3f, 2.4f);
  song.wrap(32);
  return song.finish(0.7f);
}

static std::shared_ptr<const Sound> composeFight() {
  static const int ROOTS[8] = {33, 29, 36, 31, 33, 29, 26, 28};
  Synth song(33);
  for (int i = 0; i < 8; i++)
    for (int k = 0; k < 16; k++) {
      const float at = i * 4.0f + k * 0.25f;
      if (k % 4 == 0 || k == 7 || k == 14)
        song.add(Synth::BOOM, at, 0.35f, 38, k % 8 == 0 ? 0.5f : 0.32f);
      song.add(Synth::HIT, at, 0.09f, k % 4 == 2 ? 70.0f : 82.0f, k % 4 == 2 ? 0.2f : 0.07f, k % 2 ? 0.3f : -0.3f);
      song.add(Synth::BASS, at, 0.22f, static_cast<float>(ROOTS[i] + (k % 8 == 6 ? 12 : k % 8 == 3 ? 7 : 0)), 0.26f);
      if (k % 8 == 0)
        song.add(Synth::PAD, at, 2.0f, static_cast<float>(ROOTS[i] + 24 + (k ? 3 : 0)), 0.12f);
    }
  song.press(1.4f);
  song.wrap(32);
  return song.finish(0.7f);
}

class SunQuest : public Game {
private:
  enum class State { TITLE, PLAY, SHARD };

  std::unique_ptr<Realm> realm; // khai trước để hủy sau cùng
  std::unique_ptr<Forest> forest;
  std::unique_ptr<Hero> hero;
  struct Member {
    std::unique_ptr<Foe> foe;
    int pack;
  };
  std::vector<Member> foes;
  std::vector<Foe *> near; // những con đang ở quanh đây
  Foe *target = nullptr;

  State state = State::TITLE;
  float time = 0; // của trạng thái
  size_t shrineNow = 0;
  bool wardenDown = false, hasSave = false, bossFight = false;
  float black = 1, deadShown = 0, quietMouse = 0, viewDistance = 4.9f;
  std::function<void()> whenBlack; // làm gì khi màn hình đã tối hẳn
  std::string notice, banner, bannerSmall;
  float noticeLeft = 0, bannerTime = 9;
  float healthShown = 1, bossShown = 1;
  std::string prompt;

  std::shared_ptr<const Font> small, middle, large, big;
  std::future<std::shared_ptr<const Sound>> calm, fight;
  std::shared_ptr<const Sound> calmSound, fightSound;
  VoiceId calmVoice = NO_VOICE, fightVoice = NO_VOICE;
  float tension = 0;

  // máy tự chơi
  bool robot = false;
  size_t robotStep = 0;
  float robotClock = 0, robotWait = 0, robotStuck = 0;
  Vec3 robotLast;
  int lastPicture = -1;

  void say(const std::string &text, float seconds = 4) {
    notice = text;
    noticeLeft = seconds;
  }

  void show(const std::string &large, const std::string &small) {
    banner = large;
    bannerSmall = small;
    bannerTime = 0;
  }

  void fadeThen(std::function<void()> act) {
    if (!whenBlack)
      whenBlack = std::move(act);
  }

  // ---------------------------- ván lưu ----------------------------

  void save() {
    if (robot)
      return;
    Data data;
    data["bệ đá"] = static_cast<int>(shrineNow);
    data["cổng"] = forest->gateOpen;
    data["trùm"] = wardenDown;
    data["mảnh"] = forest->shardTaken;
    data["rương"] = forest->chestOpen;
    data["ngã"] = hero->falls;
    try {
      saveData(savePath("van.json"), data);
      hasSave = true;
    } catch (const std::exception &error) {
      Log::warn(std::string("Không lưu được ván: ") + error.what());
    }
  }

  void load() {
    std::optional<Data> data;
    try {
      data = loadData(savePath("van.json"));
    } catch (const std::exception &error) {
      Log::warn(std::string("Không đọc được ván lưu: ") + error.what());
    }
    if (!data)
      return;
    hasSave = true;
    shrineNow = (std::min)(static_cast<size_t>((std::max)(0, (*data)["bệ đá"].whole())), forest->shrines.size() - 1);
    for (size_t i = 0; i <= shrineNow; i++)
      forest->light(i, true);
    if ((*data)["cổng"].flag() || shrineNow > 0)
      forest->skipPuzzle();
    wardenDown = (*data)["trùm"].flag();
    if ((*data)["mảnh"].flag()) {
      forest->shardTaken = true;
      hero->blazing = true;
    }
    if ((*data)["rương"].flag()) {
      forest->chestOpen = true;
      hero->mostFlasks = 4;
    }
    hero->falls = (*data)["ngã"].whole();
  }

  // ---------------------------- quái ----------------------------

  void raiseFoes() {
    target = nullptr;
    near.clear();
    foes.clear();
    bossFight = false;
    uint32_t seed = 1;
    for (const Forest::Spawn &spawn : forest->spawns) {
      seed++;
      if (spawn.who == Forest::Spawn::Who::WARDEN && wardenDown)
        continue;
      const FoeKind &kind = spawn.who == Forest::Spawn::Who::MINION ? FoeKind::minion() : spawn.who == Forest::Spawn::Who::ROGUE ? FoeKind::rogue() : FoeKind::warden();
      foes.push_back({std::make_unique<Foe>(*realm, kind, spawn.place, spawn.yaw, seed), spawn.pack});
    }
  }

  void summon(int count) {
    const Vec3 center = forest->arenaCenter;
    for (int i = 0; i < count; i++) {
      const float angle = realm->clock * 3 + i * PI;
      const Vec3 place = forest->onGround(center.x + std::sin(angle) * 7, center.z + std::cos(angle) * 7);
      foes.push_back({std::make_unique<Foe>(*realm, FoeKind::minion(), place, angle, static_cast<uint32_t>(realm->clock * 60) + i, true), 4});
    }
  }

  Foe *warden() const {
    for (const Member &one : foes)
      if (one.foe->getKind().boss)
        return one.foe.get();
    return nullptr;
  }

  void updateFoes(float seconds) {
    const Vec3 here = hero->getPosition();
    near.clear();
    for (const Member &one : foes) {
      const float far = flatLength(one.foe->getPosition() - here);
      const bool close = far < 42 || one.foe->isFighting();
      one.foe->setVisible(close && one.foe->getState() != Foe::State::GONE);
      if (close)
        near.push_back(one.foe.get());
      // tới gần thì cả nhóm tỉnh dậy
      if (one.foe->getState() == Foe::State::SLEEP && !hero->isDead() && state == State::PLAY && far < (one.foe->getKind().boss ? 10.5f : 6.5f)) {
        for (const Member &mate : foes)
          if (mate.pack == one.pack)
            mate.foe->rouse();
        if (one.foe->getKind().boss) {
          bossFight = true;
          bossShown = 1;
          realm->sound(realm->growl, one.foe->getChest(), 1.0f);
          say("Kẻ Canh Rừng", 3);
        }
      }
    }
    // Phát lượt đánh: thường chỉ một con, đông thì hai. Con đang đánh dở vẫn giữ lượt.
    int fighting = 0, turns = 0;
    for (Foe *foe : near) {
      fighting += foe->isFighting();
      turns += foe->isStriking() || (foe->canStrike && foe->wants());
    }
    const int limit = fighting > 3 || bossFight ? 2 : 1;
    std::vector<Foe *> waiting;
    for (Foe *foe : near) {
      if (foe->canStrike && !foe->wants() && !foe->isStriking())
        foe->canStrike = false;
      if (foe->wants() && !foe->canStrike)
        waiting.push_back(foe);
    }
    std::sort(waiting.begin(), waiting.end(), [&](const Foe *a, const Foe *b) { return flatLength(a->getPosition() - here) < flatLength(b->getPosition() - here); });
    for (Foe *foe : waiting)
      if (turns < limit) {
        foe->canStrike = true;
        turns++;
      }
    for (Foe *foe : near)
      foe->update(seconds, *hero, near);

    if (Foe *boss = warden()) {
      if (boss->takeSecondWind()) {
        say("Nó gọi thêm lính!", 3);
        summon(2);
      }
      if (!boss->isAlive() && !wardenDown) {
        wardenDown = true;
        bossFight = false;
        for (const Member &one : foes)
          if (one.foe->summoned)
            one.foe->takeHit(9999, boss->getPosition(), true);
        forest->shardShown = true;
        show("Kẻ Canh Rừng đã ngã", "Mảnh mặt trời ở trên bàn thờ");
        engine().audio.play(realm->shrine, {.volume = 0.9f});
      }
    }
    if (target && !target->isAlive()) { // con đang khóa vừa ngã: nhìn sang con kế
      target = nullptr;
      pickTarget(9, true);
    }
    if (target && flatLength(target->getPosition() - here) > 17)
      target = nullptr;
  }

  Engine &engine() { return realm->engine; }

  // ưu tiên con ở giữa hướng nhìn
  void pickTarget(float reach, bool fightingOnly) {
    float best = 1e9f;
    for (Foe *foe : near) {
      if (!foe->isAlive() || (fightingOnly && !foe->isFighting()))
        continue;
      const Vec3 d = foe->getPosition() - hero->getPosition();
      const float far = flatLength(d), aside = std::abs(turnBetween(realm->rig.yaw, yawOf(d)));
      if (far > reach || aside > 1.6f)
        continue;
      if (const float score = far * (0.4f + aside); score < best) {
        best = score;
        target = foe;
      }
    }
  }

  // ---------------------------- chơi ----------------------------

  void beginPlay() {
    state = State::PLAY;
    time = 0;
    hero->rise(standBy(shrineNow), forest->shrines[shrineNow].yaw);
    realm->rig.yaw = shrineNow == 0 ? 0.0f : -0.5f;
    realm->rig.pitch = -0.16f;
    realm->rig.cut();
    raiseFoes();
    forest->resetCube();
    if (shrineNow == 0 && !forest->shrines[0].lit)
      show("Rừng Hoàng Hôn", "Mảnh mặt trời đầu tiên ở cuối rừng.");
  }

  Vec3 standBy(size_t number) const {
    if (number == 0 && !forest->shrines[0].lit)
      return forest->onGround(0, 5, 0.1f);
    const Forest::Shrine &one = forest->shrines[number];
    return forest->onGround(one.place.x + 1.6f, one.place.z + 0.6f, 0.1f);
  }

  void restAt(size_t number) {
    const bool first = !forest->shrines[number].lit;
    forest->light(number);
    shrineNow = number;
    if (first) {
      hero->refill();
      save();
      show("Bệ đá đã thắp", "Ngã thì tỉnh lại ở đây");
      return;
    }
    fadeThen([this] {
      hero->rise(standBy(shrineNow), forest->shrines[shrineNow].yaw);
      raiseFoes();
      forest->resetCube();
      save();
      say("Đã nghỉ và lưu ván. Lũ xương cũng tỉnh lại.");
    });
  }

  // đứng gần thứ gì dùng được thì trả về việc của phím E
  std::function<void()> findUse() {
    const Vec3 here = hero->getPosition();
    if (!hero->isFree() || whenBlack)
      return nullptr;
    const bool danger = std::any_of(near.begin(), near.end(), [&](const Foe *foe) { return foe->isFighting() && flatLength(foe->getPosition() - here) < 14; });
    for (size_t i = 0; i < forest->shrines.size(); i++)
      if (flatLength(forest->shrines[i].place - here) < 2.3f) {
        if (danger)
          return nullptr;
        prompt = forest->shrines[i].lit ? "E  nghỉ, lưu ván" : "E  thắp bệ đá";
        return [this, i] { restAt(i); };
      }
    if (!forest->chestOpen && flatLength(forest->chestPlace - here) < 2.2f) {
      prompt = "E  mở rương";
      return [this] {
        forest->openChest();
        hero->mostFlasks = 4;
        hero->flasks++;
        say("Được thêm một bình thuốc");
        save();
      };
    }
    if (!forest->shardTaken && wardenDown && flatLength(forest->shardPlace - here) < 2.6f) {
      prompt = "E  cầm mảnh mặt trời";
      return [this] { takeShard(); };
    }
    return nullptr;
  }

  void takeShard() {
    state = State::SHARD;
    time = 0;
    target = nullptr;
    hero->setFacing(yawOf(forest->shardPlace - hero->getPosition()));
    hero->perform("Spellcast_Raise");
    engine().audio.play(realm->shrine, {.volume = 1.0f, .pitch = 0.8f, .priority = 1});
  }

  Intent readPlayer() {
    const Input &input = engine().input;
    const Actions &actions = engine().actions;
    Intent intent;
    const Vec3 ahead = forwardOf(realm->rig.yaw), right(-ahead.z, 0, ahead.x);
    intent.move = (ahead * actions.axis("tới trước", "lùi lại") + right * actions.axis("sang phải", "sang trái")).normalize();
    intent.attack = input.wasPressed(Key::MouseLeft) || actions.wasPressed("chém");
    intent.block = input.isDown(Key::MouseRight) || actions.isDown("giơ khiên");
    intent.dodge = actions.wasPressed("lăn né");
    intent.jump = actions.wasPressed("nhảy");
    intent.drink = actions.wasPressed("uống thuốc");
    if (actions.wasPressed("khóa mục tiêu")) {
      if (target)
        target = nullptr;
      else
        pickTarget(15, false);
    }
    return intent;
  }

  // ---------------------------- máy tự chơi ----------------------------

  Intent think(float seconds) {
    Intent intent;
    robotClock += seconds;
    robotWait -= seconds;
    const Vec3 here = hero->getPosition();
    Foe *enemy = nullptr;
    float nearest = 13;
    for (Foe *foe : near)
      if (foe->isFighting() && flatLength(foe->getPosition() - here) < nearest) {
        nearest = flatLength(foe->getPosition() - here);
        enemy = foe;
      }
    const auto go = [&](const Vec3 &place, float slow = 1) {
      const Vec3 d = flat(place - here);
      intent.move = d.normalize() * (std::min)(1.0f, flatLength(d) * slow);
    };
    if (enemy) {
      robotStuck = 0;
      target = enemy;
      const Vec3 way = flat(enemy->getPosition() - here).normalize();
      float soon = 9;
      for (const Foe *foe : near)
        if (const float left = foe->untilHit(); left > -0.05f && flatLength(foe->getPosition() - here) < 4.6f)
          soon = (std::min)(soon, left);
      if (soon < 0.2f && hero->stamina > 22) {
        intent.dodge = true;
        const float side = std::sin(robotClock) > 0 ? 1.0f : -1.0f;
        intent.move = (Vec3(-way.z, 0, way.x) * side - way * 0.3f).normalize();
      } else if (soon < 0.5f) {
        intent.block = true;
      } else if (hero->health < 45 && hero->flasks > 0 && (nearest > 3.2f || !enemy->isStriking())) {
        intent.drink = true;
        intent.move = way * -1;
      } else if (nearest - enemy->getRadius() < 1.9f) {
        intent.attack = hero->stamina > 24 && std::fmod(robotClock, 0.2f) < seconds * 1.5f;
      } else {
        go(enemy->getPosition());
      }
      return intent;
    }
    target = nullptr;
    // bệ đá nào chưa thắp mà ở gần thì ghé
    for (size_t i = 0; i < forest->shrines.size(); i++)
      if (!forest->shrines[i].lit && flatLength(forest->shrines[i].place - here) < 9) {
        go(forest->shrines[i].place);
        if (flatLength(forest->shrines[i].place - here) < 1.9f)
          restAt(i);
        return intent;
      }
    if (!forest->gateOpen && here.z < -63) { // đứng sau khối hổ phách rồi đẩy nó về phía đĩa nắng
      const Vec3 cube = forest->getCube(), push = flat(forest->platePlace - cube);
      if (flatLength(push) < 0.5f)
        return intent;
      const Vec3 way = push.normalize(), behind = cube - way * 1.35f, d = flat(here - cube);
      const float along = Vec3::multi(d, way), across = flatLength(d - way * along);
      if (along < -0.4f && across < 0.35f) {
        intent.move = (way + (d - way * along) * -1.2f).normalize() * 0.8f;
      } else if (along > -0.6f) { // còn ở phía trước nó: vòng ra xa rồi mới ra sau
        const Vec3 aside = Vec3(-way.z, 0, way.x) * (Vec3::multi(d, Vec3(-way.z, 0, way.x)) > 0 ? 1.0f : -1.0f);
        go(cube + aside * 2.0f - way * 1.4f, 2);
      } else {
        go(behind, 3);
      }
      return intent;
    }
    if (wardenDown && !forest->shardTaken) {
      const Vec3 altar = forest->shardPlace + Vec3(0, 0, 1.5f);
      go(altar, 3);
      if (flatLength(forest->shardPlace - here) < 2.3f)
        takeShard();
      return intent;
    }
    const std::vector<Vec3> &path = Forest::getPath();
    if (robotStep < path.size()) {
      go(path[robotStep], 4);
      if (flatLength(path[robotStep] - here) < 0.9f)
        robotStep++;
    }
    // vướng thì nhảy, rồi lách
    robotStuck = flatLength(here - robotLast) < seconds * 1.2f ? robotStuck + seconds : (std::max)(0.0f, robotStuck - seconds);
    robotLast = here;
    if (robotStuck > 0.7f)
      intent.jump = std::fmod(robotClock, 0.8f) < seconds * 1.5f;
    if (robotStuck > 1.6f)
      intent.move = (intent.move + Vec3(-intent.move.z, 0, intent.move.x) * (std::sin(robotClock * 1.3f) > 0 ? 1.2f : -1.2f)).normalize();
    return intent;
  }

  void moveCamera(float seconds) {
    CameraRig &rig = realm->rig;
    const Input &input = engine().input;
    const auto axis = [&](Key positive, Key negative) { return static_cast<float>(input.isDown(positive) - input.isDown(negative)); };
    if (state == State::PLAY) {
      const float mouse = std::abs(static_cast<float>(input.getMouseX())) + std::abs(axis(Key::Right, Key::Left));
      quietMouse = mouse > 0 ? 0 : quietMouse + seconds;
      rig.turn(-axis(Key::Right, Key::Left) * 0.035f - input.getMouseX() * 0.003f, axis(Key::Up, Key::Down) * 0.025f - input.getMouseY() * 0.003f);
      const Vec3 velocity = hero->getVelocity();
      if (target) {
        const Vec3 d = target->getPosition() - hero->getPosition();
        rig.turn(turnBetween(rig.yaw, yawOf(d)) * (std::min)(1.0f, seconds * 7), 0);
        const float wanted = target->getKind().boss ? -0.13f : -0.24f;
        rig.pitch += (wanted - rig.pitch) * (std::min)(1.0f, seconds * 3);
      } else if ((quietMouse > 1.5f || robot) && flatLength(velocity) > 1.5f) { // chạy thì camera tự theo dần
        const float turn = turnBetween(rig.yaw, yawOf(velocity));
        if (std::abs(turn) < 2.3f)
          rig.turn(turn * seconds * (robot ? 2.0f : 1.0f), 0);
      }
    }
    rig.pitch = std::clamp(rig.pitch, -1.1f, 0.45f);
    viewDistance = std::clamp(viewDistance - input.getWheel() * 0.6f, 2.6f, 9.0f);
    rig.distance = state == State::SHARD ? 3.6f : target && target->getKind().boss ? (std::max)(viewDistance, 6.4f) : viewDistance;
    // khóa mục tiêu thì đứng chếch hẳn sang bên và cao hơn, kẻo lưng mình che mất nó
    const Vec3 shoulder = target ? Vec3(target->getKind().boss ? 1.5f : 1.15f, 0.75f, 0) : Vec3(0.45f, 0.35f, 0);
    rig.shoulder = rig.shoulder + (shoulder - rig.shoulder) * (std::min)(1.0f, seconds * 5);
    const BodyId self = hero->getBody();
    rig.update(realm->camera, hero->getPosition() + Vec3(0, 1.35f, 0), seconds, [&](const Vec3 &from, const Vec3 &direction, float distance) {
      const auto wall = realm->physics.castSphere(from, direction, 0.18f, distance, self, true);
      return wall ? wall->distance : distance;
    });
    // đừng để camera chui xuống đất
    Vec3 &eye = realm->camera.pos;
    eye.y = (std::max)(eye.y, forest->groundAt(eye.x, eye.z) + 0.3f);
    realm->lens.setPosition(eye + Vec3(0, 0.8f, 0));
  }

  void updateMusic(float seconds) {
    Audio &audio = engine().audio;
    const auto ready = [](auto &work) { return work.valid() && work.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
    if (!calmSound && ready(calm))
      calmSound = calm.get();
    if (!fightSound && ready(fight))
      fightSound = fight.get();
    if (calmSound && fightSound && calmVoice == NO_VOICE) { // phát cùng lúc cho khớp nhịp
      calmVoice = audio.play(calmSound, {.volume = 0.3f, .loop = true, .priority = 1, .group = "nhạc"});
      fightVoice = audio.play(fightSound, {.volume = 0, .loop = true, .priority = 1, .group = "nhạc"});
    }
    const bool hot = state == State::PLAY && !hero->isDead() && std::any_of(near.begin(), near.end(), [](const Foe *foe) { return foe->isFighting(); });
    tension = std::clamp(tension + seconds * (hot ? 1.2f : -0.35f), 0.0f, 1.0f);
    audio.setVolume(calmVoice, 0.3f - 0.12f * tension);
    audio.setVolume(fightVoice, 0.34f * tension);
  }

  void advance(float seconds) {
    realm->physics.step(seconds);
    prompt.clear();
    if (state == State::PLAY) {
      Intent intent = whenBlack ? Intent() : robot ? think(seconds) : readPlayer();
      if (const auto use = findUse(); use && engine().actions.wasPressed("dùng") && !robot)
        use();
      if (state == State::PLAY)
        hero->update(seconds, intent, near, target);
      if (hero->isDead() && hero->getDeadTime() > 2.6f)
        fadeThen([this] {
          hero->rise(standBy(shrineNow), forest->shrines[shrineNow].yaw);
          realm->rig.yaw = 0;
          realm->rig.cut();
          raiseFoes();
          forest->resetCube();
          robotStep = shrineNow == 0 ? 0 : 10;
          save();
        });
      if (hero->getPosition().y < -9 && !hero->isDead())
        hero->takeHit(999, hero->getPosition(), 0);
    } else {
      hero->idle(seconds);
    }
    updateFoes(seconds);
    forest->update(seconds, *hero);
    realm->update(seconds);

    if (state == State::SHARD) {
      if (time < 2.2f && std::fmod(time, 0.06f) < seconds)
        realm->burst(realm->glitter, forest->shardPlace, 5);
      if (time > 2.2f && !forest->shardTaken) {
        forest->shardTaken = true;
        hero->blazing = true;
        realm->burst(realm->glitter, hero->getChest(), 120);
        realm->rig.shake(0.5f);
        realm->sound(realm->shatter, hero->getChest(), 1.0f, 0.6f);
        hero->perform("Cheer");
        show("Mảnh Hổ Phách", "Lưỡi kiếm bắt lửa. Hết vùng 1.");
        hero->refill();
        save();
      }
      if (time > 7.5f) {
        state = State::PLAY;
        time = 0;
      }
    }
    time += seconds;
    noticeLeft -= seconds;
    bannerTime += seconds;
    healthShown += (hero->health / Hero::FULL - healthShown) * (std::min)(1.0f, seconds * 3.5f);
    if (const Foe *boss = warden())
      bossShown += (boss->getHealthShare() - bossShown) * (std::min)(1.0f, seconds * 2.5f);
    if (whenBlack) {
      black = (std::min)(1.0f, black + seconds * 2.4f);
      if (black >= 1)
        std::exchange(whenBlack, nullptr)();
    } else {
      black = (std::max)(0.0f, black - seconds * 1.4f);
    }
  }

public:
  void start(Engine &engine) override {
    calm = std::async(std::launch::async, composeCalm);
    fight = std::async(std::launch::async, composeFight);
    robot = engine.option("--may").has_value();
    Actions &actions = engine.actions;
    actions.add("tới trước", {Key::W});
    actions.add("lùi lại", {Key::S});
    actions.add("sang trái", {Key::A});
    actions.add("sang phải", {Key::D});
    actions.add("nhảy", {Key::Space});
    actions.add("lăn né", {Key::Shift});
    actions.add("chém", {Key::J});
    actions.add("giơ khiên", {Key::K});
    actions.add("khóa mục tiêu", {Key::Q});
    actions.add("uống thuốc", {Key::R});
    actions.add("dùng", {Key::E});
    actions.add("tạm dừng", {Key::P});
    engine.shortcuts = {{"Chuột trái", "chém, bấm liền ba lần"}, {"Chuột phải", "giơ khiên"}, {"Chuột, mũi tên", "nhìn quanh"}, {"Lăn chuột", "lùi xa, lại gần"}};
    small = engine.assets.font("tahoma.ttf", 10);
    middle = engine.assets.font("tahomabd.ttf", 12);
    large = engine.assets.font("tahomabd.ttf", 20);
    big = engine.assets.font("tahomabd.ttf", 30);

    Render &render = engine.render;
    render.setBounce(0.7f);
    render.setShadows(1024, 25);
    render.setBloom(0.55f, 0.85f);
    render.setGrade(1.16f, 1.14f);
    render.setEyeAdaptation(0.8f, 1.45f);
    render.setLetterClarity(0.8f, 0.9f); // sương làm mọi thứ cùng một màu, vẽ bằng ký tự thì phải tách ra

    realm = std::make_unique<Realm>(engine);
    realm->camera.aspect = engine.getAspect();
    realm->camera.zFar = 200;
    realm->scene.set_camera(&realm->camera);
    forest = std::make_unique<Forest>(*realm);
    hero = std::make_unique<Hero>(*realm, forest->onGround(0, 5, 0.1f));
    if (!robot && !fresh)
      load();
    raiseFoes();
    if (robot)
      beginPlay();
    if (const auto place = engine.option("--cho")) {
      float x = 0, z = 0, yaw = 0;
      sscanf_s(place->c_str(), "%f,%f,%f", &x, &z, &yaw);
      beginPlay();
      bannerTime = 9;
      if (z < -87)
        forest->skipPuzzle();
      hero->rise(forest->onGround(x, z, 0.3f), yaw);
      realm->rig.yaw = yaw;
      for (size_t i = 0; i + 1 < Forest::getPath().size(); i++)
        if (Forest::getPath()[i].z > z)
          robotStep = i + 1;
    }
  }

  void update(Engine &engine) override {
    const float seconds = engine.step;
    updateMusic(seconds);
    // nắng xiên qua tán lá thành từng luồng. Vẽ bằng ký tự thì sương chỉ làm bệt hình, nên cho mỏng đi.
    const bool letters = engine.render.drawsLetters();
    engine.render.setMist(letters ? 0.045f : 0.09f);
    engine.render.setFog(letters ? 60.0f : 45.0f, letters ? 170.0f : 150.0f);
    engine.render.setLowFog(-0.3f, 2.4f, letters ? 0 : 0.006f); // sương đọng dưới lòng suối, chỗ trũng
    engine.render.setSunHaze(letters ? 0.2f : 0.5f);
    if (state == State::TITLE) {
      if (engine.input.wasPressed(Key::Enter) || engine.actions.wasPressed("nhảy"))
        fadeThen([this] { beginPlay(); });
      if (hasSave && engine.input.wasPressed(Key::N))
        fadeThen([&engine] { engine.change(std::make_unique<SunQuest>(true)); }); // dựng lại cả vùng từ đầu
    } else if (engine.actions.wasPressed("tạm dừng")) {
      engine.paused = true;
      engine.audio.setPaused(true);
      return;
    }
    const int speed = robot ? std::clamp(std::atoi(engine.option("--may")->c_str()), 1, 30) : 1;
    for (int i = 0; i < speed; i++)
      advance(seconds);

    if (state == State::TITLE) { // lướt chậm trên lối vào rừng
      const float t = time * 0.05f;
      Camera &camera = realm->camera;
      camera.pos = forest->onGround(1.2f + 1.6f * std::sin(t * 1.7f), 1 - 5 * std::sin(t), 1.9f);
      camera.yaw = -0.1f + 0.1f * std::sin(t * 1.3f);
      camera.pitch = 0.06f;
      realm->rig.cut();
    } else {
      moveCamera(seconds);
    }
    engine.audio.setListener(realm->camera.pos, realm->camera.getForward());
    engine.stats.set("đứng ở", hero->getPosition());
    engine.stats.set("quái quanh đây", static_cast<int>(near.size()));
    engine.stats.set("máu", hero->health);
    if (robot && (forest->shardTaken && state == State::PLAY)) {
      Log::info("Máy chơi xong vùng 1: " + std::to_string(static_cast<int>(robotClock)) + " giây, ngã " + std::to_string(hero->falls) + " lần");
      engine.running = false;
    }
    if (robot && (robotClock > 1200 || hero->falls > 12)) {
      const Vec3 at = hero->getPosition();
      throw std::runtime_error("Máy không qua được vùng 1, đứng ở " + std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z) + ", chặng " +
                               std::to_string(robotStep) + ", ngã " + std::to_string(hero->falls) + " lần");
    }
  }

  void updatePaused(Engine &engine) override {
    if (engine.actions.wasPressed("tạm dừng")) {
      engine.paused = false;
      engine.audio.setPaused(false);
    }
  }

  void draw(Engine &engine, Canvas &canvas) override {
    drawScreen(engine, canvas);
    if (const auto folder = engine.option("--anh")) { // chụp mỗi giây một tấm để xem lại
      const int now = static_cast<int>(realm->clock);
      if (now != lastPicture) {
        lastPicture = now;
        char name[32];
        snprintf(name, sizeof(name), "%04d.png", now);
        savePicture(std::filesystem::path(*folder) / name, engine.render.getFrameBuffer(), 1);
      }
    }
  }

  // fresh: bỏ qua ván đã lưu
  explicit SunQuest(bool fresh = false) : fresh(fresh) {}

private:
  bool fresh;

  // chỗ này nằm đâu trên màn hình
  std::optional<Vec2> onScreen(const Vec3 &place, const Canvas &canvas) const {
    const Camera &camera = realm->camera;
    const Vec3 d = place - camera.pos;
    const float ahead = Vec3::multi(d, camera.getForward());
    if (ahead < 0.2f)
      return std::nullopt;
    const float tall = std::tan(camera.fovY / 2) * ahead;
    return Vec2((Vec3::multi(d, camera.getRight()) / (tall * camera.aspect) + 1) * canvas.getWidth() / 2, (1 - Vec3::multi(d, camera.getUp()) / tall) * canvas.getHeight() / 2);
  }

  static void drawBar(Canvas &canvas, const Rect &area, float share, float trailing, const Color &color) {
    canvas.fillRect({area.x - 1, area.y - 1, area.width + 2, area.height + 2}, {4, 4, 8}, 0.92f);
    canvas.fillRect({area.x, area.y, static_cast<int>(area.width * std::clamp(trailing, 0.0f, 1.0f) + 0.5f), area.height}, {240, 214, 150}, 0.75f);
    canvas.fillRect({area.x, area.y, static_cast<int>(area.width * std::clamp(share, 0.0f, 1.0f) + 0.5f), area.height}, color, 0.95f);
  }

  void drawScreen(Engine &engine, Canvas &canvas) {
    const int width = canvas.getWidth(), height = canvas.getHeight(), half = width / 2;
    const auto centre = [&](const Font &font, const std::string &text, int y, const Color &color, float alpha = 1) {
      canvas.drawText(font, text, half, y, {color, alpha, true, Align::CENTER});
    };
    const auto fitting = [&](const std::string &text) -> const Font & { // chữ to nhất mà còn nằm gọn trong hình
      for (const auto &font : {big, large})
        if (font->measure(text) < width * 9 / 10)
          return *font;
      return *middle;
    };
    if (state == State::TITLE) {
      canvas.fillRect({0, 0, width, height}, {10, 8, 16}, black);
      centre(fitting("Mặt Trời Vỡ"), "Mặt Trời Vỡ", height / 5, WARM);
      if (std::fmod(time, 1.3f) < 0.95f)
        centre(*middle, hasSave ? "Phím cách: chơi tiếp" : "Bấm phím cách để chơi", height * 3 / 4, {255, 255, 255});
      if (hasSave)
        centre(*small, "N: chơi lại từ đầu", height * 3 / 4 + middle->getLineHeight() + 2, GOLD);
      return;
    }
    // máu, sức, bình thuốc ở góc dưới bên trái
    const int unit = (std::max)(1, height / 130), wide = width * 3 / 10, left = 3 * unit + 1;
    const int low = height - 5 * unit - 2;
    drawBar(canvas, {left, low - 4 * unit, wide, 3 * unit}, hero->health / Hero::FULL, healthShown, {214, 62, 48});
    drawBar(canvas, {left, low + unit, wide * 4 / 5, 2 * unit}, hero->stamina / Hero::FULL, 0, {112, 190, 92});
    for (int i = 0; i < hero->mostFlasks; i++) {
      const Rect flask{left + i * 5 * unit, low - 10 * unit, 3 * unit, 4 * unit};
      canvas.fillRect({flask.x - 1, flask.y - 1, flask.width + 2, flask.height + 2}, {4, 4, 8}, 0.92f);
      if (i < hero->flasks)
        canvas.fillRect(flask, {255, 176, 60}, 0.95f);
    }
    if (const Foe *boss = warden(); boss && bossFight) {
      const int bar = width / 2;
      drawBar(canvas, {half - bar / 2, height * 9 / 100 + 2, bar, 3 * unit}, boss->getHealthShare(), bossShown, {190, 60, 40});
      centre(*small, "Kẻ Canh Rừng", height * 9 / 100 + 3 * unit + 3, WARM);
    }
    for (const Foe *foe : near) // máu của lính, chỉ hiện khi đã bị thương
      if (!foe->getKind().boss && foe->isAlive() && foe->getHealthShare() < 1)
        if (const auto at = onScreen(foe->getPosition() + Vec3(0, 2.15f, 0), canvas)) {
          const int bar = width / 14;
          drawBar(canvas, {static_cast<int>(at->x) - bar / 2, static_cast<int>(at->y), bar, unit}, foe->getHealthShare(), 0, {214, 62, 48});
        }
    if (target)
      if (const auto at = onScreen(target->getChest(), canvas)) {
        const int x = static_cast<int>(at->x), y = static_cast<int>(at->y);
        canvas.fillRect({x - unit, y - unit, 2 * unit, 2 * unit}, {255, 255, 255}, 0.95f);
      }
    if (!prompt.empty())
      centre(*middle, prompt, height * 7 / 10, {255, 255, 255});
    if (noticeLeft > 0)
      centre(*middle, notice, height / 4, WARM, smoothStep(noticeLeft / 0.6f));
    if (bannerTime < 6) {
      const float shown = smoothStep(bannerTime / 0.7f) * smoothStep((6 - bannerTime) / 1.0f);
      const int top = height * 3 / 10;
      canvas.fillRect({0, top - 4, width, large->getLineHeight() + small->getLineHeight() + 10}, {10, 8, 16}, 0.5f * shown);
      const Font &font = large->measure(banner) < width * 9 / 10 ? *large : *middle;
      centre(font, banner, top, GOLD, shown);
      centre(*small, small->wrap(bannerSmall, width - 8), top + large->getLineHeight() + 2, WARM, shown);
    }
    if (shrineNow == 0 && !forest->shrines[0].lit && bannerTime > 6 && time < 26) {
      static const char *HINTS[] = {"Chuột trái chém, chuột phải giơ khiên", "Shift lăn né, Q khóa mục tiêu", "R uống thuốc, E thắp bệ đá phía trước"};
      centre(*small, HINTS[std::clamp(static_cast<int>((time - 6) / 6.6f), 0, 2)], height * 4 / 5, WARM);
    }
    if (hero->isDead()) {
      const float shown = smoothStep((hero->getDeadTime() - 0.6f) / 1.0f);
      canvas.fillRect({0, 0, width, height}, {20, 6, 8}, 0.45f * shown);
      centre(fitting("Ngã rồi"), "Ngã rồi", height * 2 / 5, {226, 92, 70}, shown);
    }
    if (black > 0)
      canvas.fillRect({0, 0, width, height}, {10, 8, 16}, smoothStep(black));
    if (engine.paused) {
      canvas.fillRect({0, 0, width, height}, {10, 8, 16}, 0.55f);
      centre(fitting("Tạm dừng"), "Tạm dừng", height / 3, WARM);
      centre(*small, "P chơi tiếp", height / 3 + 44, {255, 255, 255});
    }
  }
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"Mặt Trời Vỡ";
  config.saveName = "mat_troi_vo";
  return runGame(argc, argv, config, std::make_unique<SunQuest>());
}
