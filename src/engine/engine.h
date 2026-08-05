#pragma once

namespace Dengine {
class Engine {
public:
  Engine() = default;
  ~Engine();

  Engine(const Engine &) = delete;
  Engine &operator=(const Engine &) = delete;

  bool initialize();
  void run();
  void shutdown();

private:
  bool initialized = false;
};
} // namespace Dengine
