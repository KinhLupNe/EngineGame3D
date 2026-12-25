/**
 * @file Race.h
 * @brief Một cuộc đua: đối thủ, vũ khí, đếm vòng, xếp hạng, camera
 */
#ifndef LUOT_SANG_RACE_H
#define LUOT_SANG_RACE_H
#include "games/luot_sang/World.h"
#include "modules/craft/Synth.h"
#include <functional>
#include <list>

enum class Item { NONE, ROCKET, MINES, QUAKE, GUARD, TURBO };

const char *nameOf(Item item);

struct Rival {
  const char *name;
  int ship;
  Color paint, glow;
  float skill;  // vào cua khéo và giữ tốc độ giỏi cỡ nào, từ 0 tới 1
  float anger;  // hay bắn cỡ nào
  float nerve;  // dám đốt khiên lấy tốc độ cỡ nào
};

const std::vector<Rival> &getRivals();

struct Sounds {
  std::shared_ptr<const Sound> engine, hit, scrape, boost, item, rocket, boom, quake, guard, beep, go, lap, win, lose, click, wind;
  Sounds();
};

// một vòng đã chạy, để làm bóng ma
struct GhostLap {
  float time = 0;
  std::vector<std::array<float, 4>> steps; // s, x, yaw, height mỗi 1/20 giây
};

struct RaceSetup {
  int plan = 0;
  int laps = 3;
  float pace = 1;       // hạng đua
  ShipSpec ship;        // của người chơi, đã nâng cấp
  Color paint, glow;
  int rivals = 7;       // 0 là chạy tính giờ
  float hardness = 0.5f; // đối thủ khó cỡ nào, từ 0 tới 1
  const GhostLap *ghost = nullptr;
  uint32_t seed = 1;
};

class Race {
public:
  struct Racer {
    std::string name;
    Ride ride;
    std::unique_ptr<ShipBody> body;
    Color glow;
    Item item = Item::NONE;
    bool player = false;
    // tay lái máy
    float skill = 0.5f, anger = 0.5f, nerve = 0.5f;
    float aside = 0, untilAside = 0, untilFire = 0, boostLeft = 0, slot = 0;
    // kết quả
    int place = 1;
    bool finished = false;
    float finishTime = 0;
    float lapStart = 0, bestLap = 0;
    int lastLaps = 0;
    int downs = 0; // hạ được mấy người
    float respawnFlash = 0;
  };

private:
  struct Rocket {
    float s, x, speed, life;
    size_t owner, target;
    Model model;
    PointLight light{Vec3(), 14, Vec3(1, 0.5f, 0.2f), 1.4f};
    Particles smoke{Particles::smoke()};
  };
  struct Mine {
    float s, x, arm, life;
    size_t owner;
    Model model;
  };
  struct Quake {
    float s, from, speed;
    size_t owner;
    std::vector<size_t> hit;
    Model ring;
  };
  struct Blast {
    Particles fire{Particles::fire()}, sparks{Particles::sparks()};
    PointLight light{Vec3(), 26, Vec3(1, 0.7f, 0.35f), 0};
    float left = 0;
  };

  Engine &engine;
  Scene &scene;
  RaceSetup setup;
  const Sounds &sounds;
  std::list<Rocket> rockets;
  std::list<Mine> mines;
  std::list<Quake> quakes;
  std::deque<Blast> blasts;
  std::unique_ptr<ShipBody> ghostBody;
  Ride ghostRide;
  GhostLap recording;
  float sinceRecord = 0;
  std::shared_ptr<Mesh> rocketMesh, mineMesh, ringMesh;
  Model gusts;                // tia gió lao ngược lại
  struct Shock {              // vòng xung kích nở ra lúc bật tăng tốc, lúc nổ
    Model ring;
    Vec3 center;
    float left = 0, size = 6;
  };
  std::deque<Shock> shocks;
  float lastTurbo = 0, rush = 0;
  void shock(const Vec3 &place, const Vec3 &way, const Color &color, float size);
  void updateRush(float seconds);
  uint32_t dice;
  VoiceId hum = NO_VOICE, windVoice = NO_VOICE, scrapeVoice = NO_VOICE;
  Vec3 cameraUp{0, 1, 0};
  float cameraX = 0, cameraLift = 0, shake = 0, shakeClock = 0, lens = 1.05f;
  float untilScrape = 0;

  float random(float low, float high);
  float progressOf(const Racer &racer) const { return racer.ride.laps * track.getLength() + racer.ride.s; }
  Control drive(size_t number, float seconds);
  void use(size_t number);
  void strike(size_t victim, size_t owner, float damage, float slow, float stun);
  void touchPads(Racer &racer, float before);
  void collide();
  void updateWeapons(float seconds);
  void rank();
  void blast(const Vec3 &place, const Color &color, float size);

public:
  Track track;
  World world;
  std::vector<Racer> racers; // số 0 là người chơi
  float clock = -4;          // âm là đang đếm ngược
  bool over = false;         // người chơi đã về đích
  float overTime = 0;
  std::string notice;
  float noticeLeft = 0;
  bool newLap = false;       // chạy tính giờ: vừa có vòng nhanh nhất
  GhostLap best;
  bool autopilot = false;    // máy lái hộ người chơi
  int cameraMode = 0;        // 0 sau lưng, 1 xa hơn, 2 ở mũi tàu

  Race(Engine &engine, const RaceSetup &setup, const Sounds &sounds);

  ~Race();

  Race(const Race &) = delete;
  Race &operator=(const Race &) = delete;

  void update(float seconds, const Control &player);

  void aimCamera(Camera &camera, float seconds);

  // bay quanh đường cho xem trước khi đua
  void flyBy(Camera &camera, float time);

  void say(const std::string &text, float seconds = 2.2f) {
    notice = text;
    noticeLeft = seconds;
  }

  const RaceSetup &getSetup() const { return setup; }

  // thứ tự về đích, ai chưa về thì xếp theo chỗ đang đứng
  std::vector<size_t> getOrder() const;

  int getLap() const { return std::clamp(racers[0].ride.laps, 1, setup.laps); }

  void silence();
};

// đặt camera nhìn theo hướng bất kỳ, kể cả lộn ngược
void aimAt(Camera &camera, const Vec3 &place, const Vec3 &forward, const Vec3 &up);
#endif
