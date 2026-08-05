#pragma once

#include "systems/ecs/ecs.h"

struct GLFWwindow;

namespace global {
extern int SCREEN_HEIGHT;
extern int SCREEN_WIDTH;

extern GLFWwindow *window;
extern ECS ecsManager;
} // namespace global
