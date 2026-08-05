#pragma once

struct GLFWwindow;

class windowHandler {
public:
  static bool glfw_init();
  static GLFWwindow *makeWindow(int screenWidth, int screenHeight, const char *title);
  static void glfw_shutdown();
  static bool startWindow();
};
