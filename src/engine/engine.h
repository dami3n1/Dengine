#pragma once

#include <memory>

class Shader;

namespace Dengine {
class Engine {
public:
  Engine();
  ~Engine();

  Engine(const Engine &) = delete;
  Engine &operator=(const Engine &) = delete;

  bool initialize();
  void run();
  void shutdown();

private:
  bool initialized = false;
  std::unique_ptr<Shader> defaultShader;
};
} // namespace Dengine
