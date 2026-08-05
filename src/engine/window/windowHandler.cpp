#include "windowHandler.h"
#include "../global.h"
#include <glad/glad.h> // GLAD must precede GLFW's optional OpenGL declarations.
#include <GLFW/glfw3.h>
#include <logger.h>

namespace {
bool glfwInitialized = false;
}

// glfw will autoatically fill in data
void framebuffer_size_callback(GLFWwindow *window, int width, int height) {
  (void)window;
  global::SCREEN_WIDTH = width;
  global::SCREEN_HEIGHT = height;
  // set viewport sie for opengl you can make this smaller than the window size
  // and render stuff behind it
  glViewport(0, 0, width, height);
}

bool windowHandler::glfw_init() {
  if (glfwInitialized)
    return true;

  logger(INFO, "Initializing GLFW");
  if (!glfwInit()) // Initiates glfw (returns GL_TRUE if successfull)
  {
    logger(ERROR, "Failed to initialize GLFW");
    return false;
  }

  // configure the next glfwCreateWindow() with glfwWindowHint();
  // tells glfw what OpenGL Version will be used Program will crash if client
  // does not have proper version
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  // glfwWindowHint(GLFW_RESIZABLE, GL_FALSE); // allow window to be resized by
  // user

#ifdef __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

  glfwInitialized = true;
  return true;
}

GLFWwindow *windowHandler::makeWindow(int screenWidth, int screenHeight,
                                      const char *title) {
  logger(INFO, "Creating GLFW window");
  // create window object
  // define how window should be set up and creates it
  GLFWwindow *window =
      glfwCreateWindow(screenWidth, screenHeight, title, nullptr, nullptr);
  if (window == nullptr) {
    logger(ERROR, "Failed to create GLFW window");
    return nullptr;
  }
  // makes a context for the window and assigns to it
  glfwMakeContextCurrent(window);
  // Avoid burning CPU/GPU rendering frames the display cannot present.
  glfwSwapInterval(1);
  // tell glfw to call function when window resize; glfw will autoatically fill
  // in data for framebuffer_size_callback
  glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
  std::string windowinfo = "GLFW Window created: '" + std::string(title) + "'";
  logger(INFO, windowinfo);

  return window;
}

void windowHandler::glfw_shutdown() {
  if (!glfwInitialized)
    return;

  logger(WARN, "Terminating GLFW");
  if (global::window) {
    glfwDestroyWindow(global::window);
    global::window = nullptr;
  }
  glfwTerminate();
  glfwInitialized = false;
}

bool windowHandler::startWindow() {
  if (global::window)
    return true;

  if (!windowHandler::glfw_init()) {
    logger(ERROR, "windowHandler::Failed to initialize GLFW");
    return false;
  }
  global::window = windowHandler::makeWindow(
      global::SCREEN_WIDTH, global::SCREEN_HEIGHT, "OpenGL Window");
  if (!global::window) {
    logger(ERROR, "windowHandler::Failed to create GLFW window");
    windowHandler::glfw_shutdown();
    return false;
  }

  if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
    logger(ERROR, "Failed to initialize GLAD");
    windowHandler::glfw_shutdown();
    return false;
  }

  glfwGetFramebufferSize(global::window, &global::SCREEN_WIDTH,
                         &global::SCREEN_HEIGHT);
  glViewport(0, 0, global::SCREEN_WIDTH, global::SCREEN_HEIGHT);
  return true;
}
