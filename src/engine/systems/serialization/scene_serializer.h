#pragma once

#include <string>

class ECS;

class SceneSerializer {
public:
  static bool save(const ECS &ecs, const std::string &path);
  static bool load(ECS &ecs, const std::string &path);
};
