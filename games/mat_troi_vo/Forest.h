/**
 * @file Forest.h
 * @brief Vùng 1, Rừng hoàng hôn: đất, cây, suối, tàn tích, bệ đá lưu ván, câu đố khối hổ phách, sân trùm
 */
#ifndef FOREST_H
#define FOREST_H
#include "games/mat_troi_vo/Hero.h"
#include "modules/craft/Plants.h"
#include "modules/craft/Terrain.h"
#include <deque>
#include <map>

class Forest {
public:
  struct Shrine { // bệ đá: ngồi nghỉ, lưu ván
    Vec3 place;
    float yaw;
    Model flame;
    PointLight light{Vec3(), 8, Vec3(1, 0.62f, 0.25f), 0};
    Particles fire{Particles::fire()};
    bool lit = false;
    float shown = 0;
  };

  struct Spawn {
    enum class Who { MINION, ROGUE, WARDEN } who;
    Vec3 place;
    float yaw;
    int pack; // thức dậy cùng nhau
  };

private:
  Realm &realm;
  std::deque<Model> fixed;
  std::map<std::string, std::shared_ptr<Mesh>> pieces; // mảnh tàn tích đã phóng to
  std::deque<PointLight> lamps;
  std::deque<Particles> torches;
  std::vector<size_t> torchLamps;
  struct Patch { // một mảng cỏ, ở xa thì khỏi vẽ
    Model *model;
    Vec3 center;
    float reach;
    std::shared_ptr<Mesh> still; // lúc lặng gió
  };
  std::vector<Patch> patches;
  float windClock = 0, lastWind = 0;
  std::shared_ptr<const CloudMap> clouds;
  std::shared_ptr<const RidgeMap> ridges;
  struct Firefly {
    Model body;
    PointLight light{Vec3(), 3.2f, Vec3(0.75f, 1, 0.35f), 0};
    Vec3 center;
    float phase;
  };
  std::deque<Firefly> flies;
  Particles leaves, motes, mistOverWater;
  std::vector<std::pair<Model *, float>> waters;
  std::shared_ptr<Mesh> ballMesh, gemMesh;

  // câu đố: đẩy khối hổ phách vào vệt nắng, nó hắt tia sáng mở cổng
  Model cube, core, plate, beam, eyeGem;
  BodyId cubeBody = NO_BODY, gateBody = NO_BODY;
  SpotLight sunbeam{Vec3(), Vec3(0, -1, 0), 0.14f, 26, Vec3(1, 0.72f, 0.36f), 2.4f, 0.6f};
  PointLight cubeLight{Vec3(), 7, Vec3(1, 0.6f, 0.2f), 0}, gemLight{Vec3(), 9, Vec3(1, 0.6f, 0.2f), 0};
  Model gate;
  Vec3 gateHome;
  float charged = 0, opened = 0, fired = 1;

  Model lid; // nắp rương
  float lidTurn = 0;

  Model shard, halo[2]; // mảnh mặt trời
  PointLight shardLight{Vec3(), 14, Vec3(1, 0.66f, 0.25f), 0};

  float pathGap(float x, float z) const;

  Color soilAt(const LandPoint &p) const;

  Model &put(std::shared_ptr<Mesh> mesh, const Vec3 &place, const Quat &turn = {}, const char *name = "");

  void solid(const Shape &shape, const Vec3 &place, const Quat &turn = {});

  // mảnh tàn tích của bộ KayKit Dungeon, tự có khung va chạm đúng hình
  Model &piece(const std::string &name, const Vec3 &place, float yaw, float size = 1, bool blocks = true);

  void buildGround();
  void buildTrees();
  void buildGrass();
  void buildStream();
  void buildRuins();
  void buildPuzzle();
  void buildArena();

  void addTorch(const Vec3 &place, float strength = 1);
  void addShrine(const Vec3 &place, float yaw);

  void updatePuzzle(float seconds);

public:
  std::deque<Shrine> shrines;
  std::vector<Spawn> spawns;
  Vec3 chestPlace, shardPlace, arenaCenter, cubeHome, platePlace, gatePlace;
  bool chestOpen = false, gateOpen = false, shardTaken = false, shardShown = false;
  float dawn = 0; // từ 0 tới 1: nhặt được mảnh thì trời bừng lên

  explicit Forest(Realm &realm);

  ~Forest();

  static float heightAt(float x, float z); // mặt đất cao bao nhiêu, chưa kể đường

  float groundAt(float x, float z) const;

  Vec3 onGround(float x, float z, float up = 0) const { return Vec3(x, groundAt(x, z) + up, z); }

  void update(float seconds, const Hero &hero);

  void setLight();

  void light(size_t shrine, bool quiet = false);

  void openChest();

  void skipPuzzle(); // ván đã lưu: cổng mở sẵn

  void resetCube();

  Vec3 getCube() const { return cube.position; }

  // con đường từ đầu tới cuối, cho máy tự chơi
  static const std::vector<Vec3> &getPath();
};
#endif
