#include "engine.h" // Resolves automatically via CMake include paths

int main() {
  Dengine::Engine gameEngine;

  gameEngine.initialize();
  gameEngine.run();
  gameEngine.shutdown();

  return 0;
}
