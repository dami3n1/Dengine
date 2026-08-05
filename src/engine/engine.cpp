#include "engine.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include "glm/ext/vector_float3.hpp"
#include "global.h"
#include "logger.h"
#include "systems/ecs/components.h"
#include "window/windowHandler.h"
#include "../utils/imgui/imguiLayer.h"
#include "systems/shader/shaderLoader.h"

float lastFrame = 0.0f;

namespace Dengine {
Engine::Engine() = default;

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

  // global::input.setupMouse(global::window);

  // glfwSetInputMode(global::window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

  Entity cuber = global::ecsManager.createEntity();
  global::ecsManager.addComponent<Position>(cuber, Position{glm::vec3(0.0f)});

  logger(INFO, "Engine initialized successfully!\n");
  return true;
}

void Engine::run() {
  if (!initialized) {
    logger(ERROR, "Engine has not been initialized yet!");
    return;
  }

  float vertices[] = {// positions
                      -0.5f, -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  0.5f,  -0.5f, 0.5f,  0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, -0.5f, -0.5f,

                      -0.5f, -0.5f, 0.5f,  0.5f,  -0.5f, 0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  -0.5f, 0.5f,  0.5f,  -0.5f, -0.5f, 0.5f,

                      -0.5f, 0.5f,  0.5f,  -0.5f, 0.5f,  -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f,  -0.5f, 0.5f,  0.5f,

                      0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  -0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, 0.5f,  0.5f,  0.5f,  0.5f,

                      -0.5f, -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, 0.5f,  0.5f,  -0.5f, 0.5f,  -0.5f, -0.5f, 0.5f,  -0.5f, -0.5f, -0.5f,

                      -0.5f, 0.5f,  -0.5f, 0.5f,  0.5f,  -0.5f, 0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  -0.5f, 0.5f,  0.5f,  -0.5f, 0.5f,  -0.5f};

  unsigned int VBO, lightCubeVAO;
  glGenVertexArrays(1, &lightCubeVAO);
  glGenBuffers(1, &VBO);

  glBindBuffer(GL_ARRAY_BUFFER, VBO);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

  glBindVertexArray(lightCubeVAO);
  glEnableVertexAttribArray(0);

  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void *)0);
  glBindVertexArray(0);

  glEnable(GL_DEPTH_TEST);

  defaultShader = std::make_unique<Shader>("../shaders/default.vert", "../shaders/default.frag");

  Entity cube = global::ecsManager.createEntity();

  global::ecsManager.addComponent<Name>(cube, Name{"cube"});
  global::ecsManager.addComponent<Position>(cube, Position{glm::vec3(0.0f)});

  while (!glfwWindowShouldClose(global::window)) {
    // Process input before building the frame so UI interaction is not delayed
    // by one render cycle.
    glfwPollEvents();
    if (glfwWindowShouldClose(global::window))
      break;

    inputHandler::processInput(global::window);

    float currentFrame = static_cast<float>(glfwGetTime());
    global::input.deltaTime = currentFrame - lastFrame;
    lastFrame = currentFrame;

    // Render here (e.g., clear the background color)
    glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 model = glm::mat4(1.0f);
    glm::mat4 view = global::camera.GetViewMatrix();
    const float aspectRatio = global::SCREEN_HEIGHT > 0 ? static_cast<float>(global::SCREEN_WIDTH) / static_cast<float>(global::SCREEN_HEIGHT) : 1.0f;
    glm::mat4 projection = glm::perspective(glm::radians(global::camera.Zoom), aspectRatio, 0.001f, 100.0f);

    defaultShader->use();
    defaultShader->setMat4("model", model);
    defaultShader->setMat4("view", view);
    defaultShader->setMat4("projection", projection);

    model = glm::mat4(1.0f);
    model = glm::translate(model, global::ecsManager.getComponent<Position>(global::ecsManager.findEntityByName("cube")).value().position);
    model = glm::scale(model, glm::vec3(0.2f)); // Make it a smaller cube
    defaultShader->setMat4("model", model);
    defaultShader->setVec3("color", glm::vec3(1.0f, 1.0f, 1.0f));
    glBindVertexArray(lightCubeVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);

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

  // Release OpenGL resources while the context is still alive.
  defaultShader.reset();
  imguiLayer::Shutdown();
  windowHandler::glfw_shutdown();
  initialized = false;
  std::cout << "Engine shut down cleanly.\n";
}
} // namespace Dengine
