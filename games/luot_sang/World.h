/**
 * @file World.h
 * @brief Cảnh của bốn thế giới: mặt đường, nhà cửa, núi non, trời, đèn
 */
#ifndef LUOT_SANG_WORLD_H
#define LUOT_SANG_WORLD_H
#include "games/luot_sang/Ship.h"
#include <deque>

struct WorldInfo {
  const char *name, *mood;
  Color accent, second; // hai màu đèn chính
};

const WorldInfo &getWorld(int world);

class World {
private:
  Engine &engine;
  Scene &scene;
  const Track &track;
  int world;
  bool twilight; // đường thứ hai của thế giới thì khác giờ, khác màu
  std::deque<Model> fixed;
  struct Lamp {
    PointLight light;
    float power;
  };
  std::deque<Lamp> lamps;
  struct Drift { // vật chỉ để ngắm: trôi, xoay
    Model *model;
    Vec3 home, axis;
    float spin, sway, phase;
  };
  std::vector<Drift> drifts;
  struct Flyer { // xe bay trên trời thành phố
    Model body;
    Vec3 from, to;
    float phase, pace;
  };
  std::deque<Flyer> flyers;
  std::vector<Model *> followers; // trời, hành tinh: đi theo camera
  std::vector<Vec3> followOffsets;
  std::vector<Model *> curtains; // cực quang
  std::deque<SpotLight> beams;
  std::vector<Model *> shafts;
  Model *water = nullptr;
  float waterCell = 0;
  Particles air; // tuyết, bụi, đốm sáng
  std::vector<Model *> padModels; // khớp với track.pads
  std::vector<Model *> chevrons;
  float clock = 0;
  Vec3 low, high; // hộp bao quanh đường

  Model &put(std::shared_ptr<Mesh> mesh, const Vec3 &place = Vec3(), const Quat &turn = {}, const char *name = "");
  void lamp(const Vec3 &place, const Color &color, float radius, float power);
  void buildRoad();
  void buildPads();
  void buildArches();
  void buildSea(const Color &color, float level, float size);
  void buildCity();
  void buildLand(bool snow);
  void buildCanyonDress();
  void buildSpace();
  void buildSnowDress();
  void setSky();

public:
  World(Engine &engine, const Track &track, int world, bool twilight);

  World(const World &) = delete;
  World &operator=(const World &) = delete;

  void update(float seconds, const Vec3 &eye);
};
#endif
