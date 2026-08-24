// clang-format off: GLAD must be included before GLFW or any OpenGL header.
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "imguiLayer.h"
#include "../../global.h"
#include "../../systems/serialization/scene_serializer.h"
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#ifdef __linux__
#include <unistd.h>
#endif
// clang-format on

namespace {
struct ComponentEditor {
  std::string name;
  std::function<bool(Entity)> has;
  std::function<bool(Entity)> add;
  std::function<bool(Entity)> remove;
  std::function<void(Entity)> draw;
};

std::vector<ComponentEditor> componentEditors;
char scenePath[256] = "scene.deng";
std::string sceneStatus;
bool sceneOperationSucceeded = true;
std::optional<Entity> selectedEntity;
constexpr char entityPayloadType[] = "DENGINE_ENTITY";

std::optional<Entity> acceptEntityDrop() {
  std::optional<Entity> dropped;
  if (!ImGui::BeginDragDropTarget())
    return dropped;

  if (const ImGuiPayload *payload =
          ImGui::AcceptDragDropPayload(entityPayloadType);
      payload && payload->IsDelivery() && payload->DataSize == sizeof(Entity)) {
    Entity entity;
    std::memcpy(&entity, payload->Data, sizeof(entity));
    dropped = entity;
  }
  ImGui::EndDragDropTarget();
  return dropped;
}

int resizeStringInput(ImGuiInputTextCallbackData *data) {
  if (data->EventFlag != ImGuiInputTextFlags_CallbackResize)
    return 0;
  auto &value = *static_cast<std::string *>(data->UserData);
  value.resize(static_cast<size_t>(data->BufTextLen));
  data->Buf = value.data();
  return 0;
}

bool inputString(const char *label, std::string &value) {
  return ImGui::InputText(label, value.data(), value.capacity() + 1,
                          ImGuiInputTextFlags_CallbackResize,
                          resizeStringInput, &value);
}

bool dragMatrix(const char *label, float *values, int dimension) {
  bool changed = false;
  ImGui::TextUnformatted(label);
  for (int column = 0; column < dimension; ++column) {
    ImGui::PushID(column);
    const std::string columnLabel = "column " + std::to_string(column);
    changed = ImGui::DragScalarN(columnLabel.c_str(), ImGuiDataType_Float,
                                 values + column * dimension, dimension, 0.1f) ||
              changed;
    ImGui::PopID();
  }
  return changed;
}

std::string formatBytes(size_t bytes) {
  constexpr double kibibyte = 1024.0;
  constexpr double mebibyte = kibibyte * 1024.0;
  char text[32];
  if (bytes >= static_cast<size_t>(mebibyte))
    std::snprintf(text, sizeof(text), "%.2f MiB",
                  static_cast<double>(bytes) / mebibyte);
  else if (bytes >= static_cast<size_t>(kibibyte))
    std::snprintf(text, sizeof(text), "%.2f KiB",
                  static_cast<double>(bytes) / kibibyte);
  else
    std::snprintf(text, sizeof(text), "%zu B", bytes);
  return text;
}

std::optional<size_t> readProcessResidentBytes() {
#ifdef __linux__
  std::ifstream memory("/proc/self/statm");
  size_t totalPages = 0;
  size_t residentPages = 0;
  if (!(memory >> totalPages >> residentPages))
    return std::nullopt;
  (void)totalPages;
  const long pageSize = sysconf(_SC_PAGESIZE);
  if (pageSize <= 0)
    return std::nullopt;
  return residentPages * static_cast<size_t>(pageSize);
#else
  return std::nullopt;
#endif
}

std::optional<size_t> processResidentBytes() {
  static std::optional<size_t> cached;
  static double nextRefresh = 0.0;
  const double now = ImGui::GetTime();
  if (now >= nextRefresh) {
    cached = readProcessResidentBytes();
    nextRefresh = now + 0.5;
  }
  return cached;
}

template <typename T, typename Draw>
void registerComponentUI(const char *name, T defaultValue, Draw drawFields) {
  componentEditors.push_back(
      {name,
       [](Entity entity) { return global::ecsManager.hasComponent<T>(entity); },
       [defaultValue](Entity entity) {
         return global::ecsManager.addComponent<T>(entity, defaultValue);
       },
       [](Entity entity) {
         return global::ecsManager.removeComponent<T>(entity);
       },
       [drawFields](Entity entity) {
         auto value = global::ecsManager.getComponent<T>(entity);
         if (!value)
           return;
         if (drawFields(*value)) {
           global::ecsManager.setComponent<T>(entity, *value);
         }
       }});
}

template <typename T> bool drawReflectedFields(T &value) {
  const ComponentInfo &info = reflect<T>();
  char *base = reinterpret_cast<char *>(&value);
  bool changed = false;

  ImGui::PushID(info.name.data(), info.name.data() + info.name.size());
  for (size_t i = 0; i < info.fieldCount; ++i) {
    const FieldInfo &field = info.fields[i];
    ImGui::PushID(static_cast<int>(i));

    if (field.type == FieldType::Float) {
      auto *fieldValue = reinterpret_cast<float *>(base + field.offset);
      changed = ImGui::DragFloat(field.name, fieldValue, 0.1f) || changed;
    } else if (field.type == FieldType::Int) {
      auto *fieldValue = reinterpret_cast<int *>(base + field.offset);
      changed = ImGui::InputInt(field.name, fieldValue) || changed;
    } else if (field.type == FieldType::Bool) {
      auto *fieldValue = reinterpret_cast<bool *>(base + field.offset);
      changed = ImGui::Checkbox(field.name, fieldValue) || changed;
    } else if (field.type == FieldType::String) {
      auto *fieldValue =
          reinterpret_cast<std::string *>(base + field.offset);
      changed = inputString(field.name, *fieldValue) || changed;
    } else if (field.type == FieldType::Vec2) {
      auto *fieldValue = reinterpret_cast<glm::vec2 *>(base + field.offset);
      changed = ImGui::DragFloat2(field.name, glm::value_ptr(*fieldValue), 0.1f) ||
                changed;
    } else if (field.type == FieldType::Vec3) {
      auto *fieldValue = reinterpret_cast<glm::vec3 *>(base + field.offset);
      changed = ImGui::DragFloat3(field.name, glm::value_ptr(*fieldValue), 0.1f) ||
                changed;
    } else if (field.type == FieldType::Vec4) {
      auto *fieldValue = reinterpret_cast<glm::vec4 *>(base + field.offset);
      changed = ImGui::DragFloat4(field.name, glm::value_ptr(*fieldValue), 0.1f) ||
                changed;
    } else if (field.type == FieldType::Mat2) {
      auto *fieldValue = reinterpret_cast<glm::mat2 *>(base + field.offset);
      changed = dragMatrix(field.name, glm::value_ptr(*fieldValue), 2) || changed;
    } else if (field.type == FieldType::Mat3) {
      auto *fieldValue = reinterpret_cast<glm::mat3 *>(base + field.offset);
      changed = dragMatrix(field.name, glm::value_ptr(*fieldValue), 3) || changed;
    } else if (field.type == FieldType::Mat4) {
      auto *fieldValue = reinterpret_cast<glm::mat4 *>(base + field.offset);
      changed = dragMatrix(field.name, glm::value_ptr(*fieldValue), 4) || changed;
    } else if (field.type == FieldType::Quaternion) {
      auto *fieldValue = reinterpret_cast<glm::quat *>(base + field.offset);
      changed = ImGui::DragFloat4(field.name, glm::value_ptr(*fieldValue), 0.01f) ||
                changed;
    } else if (field.type == FieldType::Entity) {
      auto *fieldValue = reinterpret_cast<Entity *>(base + field.offset);
      ImGui::Text("%s: Entity %u (gen %u)", field.name, fieldValue->id,
                  fieldValue->generation);
      if (const std::optional<Entity> dropped = acceptEntityDrop()) {
        *fieldValue = *dropped;
        changed = true;
      }
    }

    ImGui::PopID();
  }
  ImGui::PopID();
  return changed;
}

void initializeComponentEditors() {
  if (!componentEditors.empty())
    return;

#define ECS_REGISTER_EDITOR(Type)                                              \
  registerComponentUI<Type>(#Type, Type{}, drawReflectedFields<Type>);
  ECS_COMPONENTS(ECS_REGISTER_EDITOR)
#undef ECS_REGISTER_EDITOR
}

std::string entityLabel(Entity entity) {
  const std::optional<Name> name =
      global::ecsManager.getComponent<Name>(entity);
  const std::string details =
      "Entity " + std::to_string(entity.id) + ", gen " +
      std::to_string(entity.generation);
  return name ? name->value + " (" + details + ")"
              : "Entity " + std::to_string(entity.id) + " (gen " +
                    std::to_string(entity.generation) + ")";
}

void drawEntityDragSource(Entity entity) {
  if (!ImGui::BeginDragDropSource())
    return;
  ImGui::SetDragDropPayload(entityPayloadType, &entity, sizeof(entity));
  const std::string label = entityLabel(entity);
  ImGui::TextUnformatted(label.c_str());
  ImGui::TextDisabled("Drop onto an entity to make this its child");
  ImGui::EndDragDropSource();
}

void drawWorldPosition(Entity entity) {
  if (const std::optional<glm::vec3> world =
          global::ecsManager.getWorldPosition(entity))
    ImGui::TextDisabled("World position: %.2f, %.2f, %.2f", world->x, world->y,
                        world->z);
}
} // namespace

bool imguiLayer::imguiSetup(GLFWwindow *window) {
  if (!window)
    return false;

  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |=
      ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
  io.ConfigFlags |=
      ImGuiConfigFlags_NavEnableGamepad; // Enable Gamepad Controls

  // Setup Platform/Renderer backends
  if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
    ImGui::DestroyContext();
    return false;
  }
  if (!ImGui_ImplOpenGL3_Init()) {
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    return false;
  }

  // UI state outlives the ImGui context, so explicitly reset handles and
  // messages when the engine is initialized again in the same process.
  selectedEntity.reset();
  sceneStatus.clear();
  sceneOperationSucceeded = true;
  return true;
}

void imguiLayer::imguiRender() {
  // Start the Dear ImGui frame
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
}

void imguiLayer::customWindow1() {
  initializeComponentEditors();
  ImGui::NewFrame();
  ImGui::Begin("ECS Editor");

  ImGui::InputText("Scene file", scenePath, sizeof(scenePath));
  if (ImGui::Button("Save Scene")) {
    sceneOperationSucceeded =
        SceneSerializer::save(global::ecsManager, scenePath);
    sceneStatus = sceneOperationSucceeded ? "Scene saved" : "Save failed";
  }
  ImGui::SameLine();
  if (ImGui::Button("Load Scene")) {
    sceneOperationSucceeded =
        SceneSerializer::load(global::ecsManager, scenePath);
    sceneStatus = sceneOperationSucceeded ? "Scene loaded" : "Load failed";
    if (sceneOperationSucceeded)
      selectedEntity.reset();
  }
  if (!sceneStatus.empty()) {
    const ImVec4 color = sceneOperationSucceeded
                             ? ImVec4(0.35f, 0.85f, 0.35f, 1.0f)
                             : ImVec4(0.95f, 0.35f, 0.35f, 1.0f);
    ImGui::TextColored(color, "%s: %s", sceneStatus.c_str(), scenePath);
  }

  ImGui::Separator();
  if (ImGui::Button("Add Entity")) {
    global::ecsManager.createEntity();
  }

  const std::vector<Entity> entities = global::ecsManager.getEntities();
  ImGui::SeparatorText("Entities");
  if (entities.empty())
    ImGui::TextDisabled("No entities");

  std::unordered_map<Entity, std::vector<Entity>, EntityHash> children;
  std::vector<Entity> roots;
  children.reserve(entities.size());
  roots.reserve(entities.size());
  for (Entity entity : entities) {
    if (const std::optional<Entity> parent =
            global::ecsManager.getParent(entity))
      children[*parent].push_back(entity);
    else
      roots.push_back(entity);
  }

  std::function<void(Entity)> drawEntityRow = [&](Entity entity) {
    ImGui::PushID(static_cast<int>(entity.id));
    const std::string label = entityLabel(entity);
    const bool selected = selectedEntity && *selectedEntity == entity;
    const auto childList = children.find(entity);
    const bool hasChildren =
        childList != children.end() && !childList->second.empty();
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                               ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen;
    if (selected)
      flags |= ImGuiTreeNodeFlags_Selected;
    if (!hasChildren)
      flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

    const bool open =
        ImGui::TreeNodeEx("##Entity", flags, "%s", label.c_str());
    if (ImGui::IsItemClicked())
      selectedEntity = entity;
    drawEntityDragSource(entity);
    if (const std::optional<Entity> dropped = acceptEntityDrop())
      global::ecsManager.setParent(*dropped, entity);

    if (hasChildren && open) {
      for (Entity child : childList->second)
        drawEntityRow(child);
      ImGui::TreePop();
    }
    ImGui::PopID();
  };
  for (Entity root : roots)
    drawEntityRow(root);

  ImGui::End();

  ImGui::Begin("Entity Inspector");
  if (selectedEntity && !global::ecsManager.isAlive(*selectedEntity))
    selectedEntity.reset();

  if (!selectedEntity) {
    ImGui::TextDisabled("Select an entity from the list");
  } else {
    const Entity entity = *selectedEntity;
    ImGui::PushID(static_cast<int>(entity.id));
    ImGui::Text("Entity %u (gen %u)", entity.id, entity.generation);
    if (ImGui::Button("Remove Entity")) {
      global::ecsManager.destroyLater(entity);
      selectedEntity.reset();
    } else {
      ImGui::SameLine();
      if (ImGui::Button("Add Component"))
        ImGui::OpenPopup("Add Component Popup");

      if (ImGui::BeginPopup("Add Component Popup")) {
        ImGui::TextDisabled("Components");
        ImGui::Separator();
        for (const ComponentEditor &editor : componentEditors) {
          if (editor.name == "Parent")
            continue;
          if (editor.has(entity)) {
            ImGui::TextDisabled("%s (already added)", editor.name.c_str());
            continue;
          }
          if (ImGui::Selectable(editor.name.c_str())) {
            editor.add(entity);
            ImGui::CloseCurrentPopup();
          }
        }
        ImGui::EndPopup();
      }
      drawWorldPosition(entity);
      showComponents(entity);
    }
    ImGui::PopID();
  }

  ImGui::End();

  ImGui::Begin("ECS Statistics");
  const ECS::Statistics stats = global::ecsManager.statistics();
  ImGui::Text("Entities: %zu", stats.entityCount);
  ImGui::Text("Components: %zu", stats.componentCount);
  ImGui::Text("Pending destruction: %zu", stats.pendingDestroyCount);
  ImGui::Text("Persistent groups: %zu", stats.activeGroupCount);
  ImGui::Text("Estimated ECS RAM used: %s",
              formatBytes(stats.estimatedUsedBytes).c_str());
  ImGui::Text("Estimated ECS RAM reserved: %s",
              formatBytes(stats.estimatedReservedBytes).c_str());
  if (const std::optional<size_t> resident = processResidentBytes()) {
    ImGui::Text("Process resident RAM: %s", formatBytes(*resident).c_str());
  }
  ImGui::TextDisabled("ECS estimates include container payloads only");
  ImGui::TextDisabled(
      "Process RAM also includes the editor, libraries, stacks, and allocator");
  ImGui::Separator();

  for (const ECS::ComponentStatistics &component : stats.components) {
    ImGui::Text("%s: %zu / %zu (%zu B each)", component.name.c_str(),
                component.count, component.capacity, component.elementSize);
    ImGui::TextDisabled("  RAM: %s used / %s reserved",
                        formatBytes(component.usedBytes).c_str(),
                        formatBytes(component.reservedBytes).c_str());
  }

  ImGui::End();

  // Rendering
  ImGui::Render();
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void imguiLayer::Shutdown() {
  if (!ImGui::GetCurrentContext())
    return;

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
}

void imguiLayer::showComponents(Entity entity) {
  bool hasComponents = false;

  global::ecsManager.forEachComponentName(
      entity, [&](const std::string &) { hasComponents = true; });

  if (!hasComponents) {
    ImGui::TextDisabled("No components");
    return;
  }

  if (ImGui::TreeNode("Components")) {
    for (const ComponentEditor &editor : componentEditors) {
      if (!editor.has(entity))
        continue;

      ImGui::PushID(editor.name.c_str());
      if (ImGui::TreeNode(editor.name.c_str())) {
        editor.draw(entity);
        const std::string label = "Remove " + editor.name;
        if (ImGui::Button(label.c_str()))
          editor.remove(entity);
        ImGui::TreePop();
      }
      ImGui::PopID();
    }
    ImGui::TreePop();
  }
}
