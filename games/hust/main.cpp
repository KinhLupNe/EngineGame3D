#include "games/hust/HustGame.h"

int main(int argc, char **argv) {
  HustGame game;
  GameConfig config;
  config.title = L"HUST";
  return runGame(argc, argv, config, game);
}
