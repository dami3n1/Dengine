#include "global.h"

namespace global {
int SCREEN_HEIGHT = 600;
int SCREEN_WIDTH = 800;

GLFWwindow *window = nullptr;
ECS ecsManager;
inputHandler input;
Camera camera(glm::vec3(0.0f, 0.0f, 3.0f));

} // namespace global
