#include "engine.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include "global.h"
#include "logger.h"
#include "systems/ecs/components.h"
#include "window/windowHandler.h"
#include "../utils/imgui/imguiLayer.h"

namespace Dengine {
Engine::~Engine() { shutdown(); }

bool Engine::initialize() {
  if (initialized)
    return true;

  if (!windowHandler::startWindow())
    return false;

  if (!imguiLayer::imguiSetup(global::window)) {
    logger(ERROR, "Failed to initialize ImGui");
    windowHandler::glfw_shutdown();
    return false;
  }

  initialized = true;

  global::ecsManager.createEntity();

  Entity entity = global::ecsManager.createEntity();

  global::ecsManager.addComponent<Position>(entity, Position{6.7f, 6.7f, 6.7f});

  logger(INFO, "Engine initialized successfully!\n");
  return true;
}

void Engine::run() {
  if (!initialized) {
    logger(ERROR, "Engine has not been initialized yet!");
    return;
  }

  while (!glfwWindowShouldClose(global::window)) {
    // Process input before building the frame so UI interaction is not delayed
    // by one render cycle.
    glfwPollEvents();
    if (glfwWindowShouldClose(global::window))
      break;

    // Render here (e.g., clear the background color)
    glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    imguiLayer::imguiRender();
    imguiLayer::customWindow1();
    // Apply entity destructions deferred during this frame.
    global::ecsManager.flush();

    // Swap front and back buffers (displays the rendered frame)
    glfwSwapBuffers(global::window);
  }
}

void Engine::shutdown() {
  if (!initialized)
    return;

  imguiLayer::Shutdown();
  windowHandler::glfw_shutdown();
  initialized = false;
  std::cout << "Engine shut down cleanly.\n";
}
} // namespace Dengine
