#include "games/hust/HustGame.h"

int main(int argc, char **argv) {
  HustGame game;
  GameConfig config;
  config.title = L"HUST";
  config.saveName = "hust";
  return runGame(argc, argv, config, game);
}
