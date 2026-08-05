//
// Created by user on 5/26/26.
//
#include "../camera/camera.h"
#include "inputHandler.h"
#include <imgui.h>
#include "global.h"
#include <algorithm>
#include "logger.h"

void inputHandler::setupMouse(GLFWwindow *window) {
  glfwSetScrollCallback(window, scroll_callback);

  glfwSetCursorPosCallback(window, mouse_callback);
}

void inputHandler::scroll_callback(GLFWwindow *window, double xoffset, double yoffset) { global::camera.ProcessMouseScroll(static_cast<float>(yoffset)); }

void inputHandler::mouse_callback(GLFWwindow *window, double xposIn, double yposIn) {
  if (global::input.imguitoggle)
    return;

  float xpos = static_cast<float>(xposIn);
  float ypos = static_cast<float>(yposIn);

  if (global::input.firstMouse) {
    global::input.lastX = xpos;
    global::input.lastY = ypos;
    global::input.firstMouse = false;
  }

  float xoffset = xpos - global::input.lastX;
  float yoffset = global::input.lastY - ypos; // reversed since y-coordinates go from bottom to top

  global::input.lastX = xpos;
  global::input.lastY = ypos;

  global::camera.ProcessMouseMovement(xoffset, yoffset);
}

void inputHandler::processInput(GLFWwindow *window) {
  if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
    glfwSetWindowShouldClose(window, true);

  int tabState = glfwGetKey(window, GLFW_KEY_R);

  if (tabState == GLFW_PRESS && !global::input.tabwasPressed) {
    global::input.tabwasPressed = true;

    global::input.imguitoggle = !global::input.imguitoggle;

    ImGuiIO &io = ImGui::GetIO();

    if (global::input.imguitoggle) {
      glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

      io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
      io.ConfigFlags &= ~ImGuiConfigFlags_NoKeyboard;
    } else {
      io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
      io.ConfigFlags |= ImGuiConfigFlags_NoKeyboard;

      glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

      global::input.firstMouse = true;
    }
  } else if (tabState == GLFW_RELEASE) {
    global::input.tabwasPressed = false;
  }

  if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
    global::camera.ProcessKeyboard(FORWARD, global::input.deltaTime, 0, 0);
  if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
    global::camera.ProcessKeyboard(BACKWARD, global::input.deltaTime, 0, 0);
  if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
    global::camera.ProcessKeyboard(LEFT, global::input.deltaTime, 0, 0);
  if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
    global::camera.ProcessKeyboard(RIGHT, global::input.deltaTime, 0, 0);
  if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)
    global::camera.ProcessKeyboard(UP, global::input.deltaTime, 0, 0);
  if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS)
    global::camera.ProcessKeyboard(DOWN, global::input.deltaTime, 0, 0);
}
