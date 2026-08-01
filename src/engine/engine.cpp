#include "engine.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include "global.h"
#include "logger.h"
#include "window/windowHandler.h"

namespace Dengine {
void Engine::initialize() {
  windowHandler::startWindow();

  logger(INFO, "Engine initialized successfully!\n");
}

void Engine::run() {
  while (!glfwWindowShouldClose(global::window)) {
    // Render here (e.g., clear the background color)
    glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Swap front and back buffers (displays the rendered frame)
    glfwSwapBuffers(global::window);

    // Poll for and process events (keyboard/mouse inputs, window resizing)
    glfwPollEvents();
  }
}

void Engine::shutdown() {
  glfwTerminate();
  std::cout << "Engine shut down cleanly.\n";
}
} // namespace Dengine
