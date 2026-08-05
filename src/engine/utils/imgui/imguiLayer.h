#pragma once

#include "../../systems/ecs/ecs.h"

struct GLFWwindow;

class imguiLayer {
public:
  static bool imguiSetup(GLFWwindow *window);
  static void imguiRender();
  static void customWindow1();
  static void Shutdown();
  static void showComponents(Entity entity);
};
