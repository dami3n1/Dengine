cmake_minimum_required(VERSION 3.14)

project(
  Dengine
  VERSION 0.1.0
  LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# export sympbols for windows
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE
      Debug
      CACHE STRING "Choose the type of build." FORCE)
endif()

# Configure GLFW (Bake it into the core library statically)
set(GLFW_BUILD_DOCS
    OFF
    CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS
    OFF
    CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES
    OFF
    CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS
    OFF
    CACHE BOOL "" FORCE)

include(FetchContent)

FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 3.4
  GIT_SHALLOW TRUE)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.92.7
  GIT_SHALLOW TRUE)

FetchContent_Declare(
  glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG 1.0.3
  GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(glfw)
FetchContent_MakeAvailable(imgui)
FetchContent_MakeAvailable(glm)

# add glad
add_library(glad STATIC "${CMAKE_CURRENT_SOURCE_DIR}/ext/glad/src/glad.c")
set_target_properties(glad PROPERTIES LINKER_LANGUAGE C
                                      POSITION_INDEPENDENT_CODE ON)
target_include_directories(
  glad PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ext/glad/include")

# add imgui
add_library(
  imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
set_target_properties(imgui PROPERTIES LINKER_LANGUAGE CXX
                                       POSITION_INDEPENDENT_CODE ON)
target_include_directories(imgui PUBLIC "${imgui_SOURCE_DIR}"
                                        "${imgui_SOURCE_DIR}/backends")

# Add the source files for engine
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/*.cpp")
add_library(DengineCore SHARED ${ENGINE_SOURCES})

# suppress GLFW's header to make include order harmless.
target_compile_definitions(DengineCore PRIVATE GLFW_INCLUDE_NONE)

# include directory
target_include_directories(
  DengineCore
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/engine"
         "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/utils"
         "${CMAKE_CURRENT_SOURCE_DIR}/ext/glad/include"
         "${imgui_SOURCE_DIR}"
         "${imgui_SOURCE_DIR}/backends")

# link libraries
target_link_libraries(DengineCore PUBLIC glfw glad imgui glm)

# source files for launcher
file(GLOB_RECURSE LAUNCHER_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/*.cpp")
add_executable(DengineLauncher ${LAUNCHER_SOURCES})

# link game launcher ot engine
target_link_libraries(DengineLauncher PRIVATE DengineCore)

if(WIN32)
  # WINDOWS: Automatically copy the engine .dll next to the launcher .exe after
  # building
  add_custom_command(
    TARGET DengineLauncher
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:DengineCore>
            $<TARGET_FILE_DIR:DengineLauncher>)
else()
  # LINUX: Tell the OS to look in the local folder ($ORIGIN) for the .so file
  set_target_properties(
    DengineLauncher
    PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE
               BUILD_RPATH "$ORIGIN"
               INSTALL_RPATH "$ORIGIN")
endif()
