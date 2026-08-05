#include "engine.h" // Resolves automatically via CMake include paths

int main() {
  Dengine::Engine gameEngine;

  if (!gameEngine.initialize())
    return 1;

  gameEngine.run();
  gameEngine.shutdown();

  return 0;
}
