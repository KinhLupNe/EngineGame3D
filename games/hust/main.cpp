#include "games/hust/HustGame.h"

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"HUST";
  config.saveName = "hust";
  return runGame(argc, argv, config, std::make_unique<HustGame>());
}
