#pragma once

#include "systems/ecs/ecs.h"
#include "systems/input/inputHandler.h"
#include "systems/camera/camera.h"

struct GLFWwindow;

namespace global {
extern int SCREEN_HEIGHT;
extern int SCREEN_WIDTH;

extern GLFWwindow *window;
extern ECS ecsManager;
extern inputHandler input;
extern Camera camera;

} // namespace global
