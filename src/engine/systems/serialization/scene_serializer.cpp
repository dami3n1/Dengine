#include "scene_serializer.h"

#include "../ecs/ecs.h"

#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <limits>

namespace {

constexpr uint32_t sceneMagic = 0x44454E47; // "DENG"
constexpr uint32_t sceneVersion = 4;
constexpr uint32_t oldestSupportedSceneVersion = 2;

template <typename T>
bool writeValue(std::ofstream &file, const T &value) {
  file.write(reinterpret_cast<const char *>(&value), sizeof(value));
  return static_cast<bool>(file);
}

bool writeFloats(std::ofstream &file, const float *values, size_t count) {
  file.write(reinterpret_cast<const char *>(values),
             static_cast<std::streamsize>(count * sizeof(float)));
  return static_cast<bool>(file);
}

bool writeField(std::ofstream &file, const char *address, FieldType type) {
  switch (type) {
  case FieldType::Float:
    return writeValue(file, *reinterpret_cast<const float *>(address));
  case FieldType::Int:
    return writeValue(file, *reinterpret_cast<const int *>(address));
  case FieldType::Bool:
    return writeValue(file, *reinterpret_cast<const bool *>(address));
  case FieldType::String: {
    const auto &value = *reinterpret_cast<const std::string *>(address);
    if (value.size() >
        static_cast<size_t>(std::numeric_limits<std::streamsize>::max()))
      return false;
    const uint64_t length = static_cast<uint64_t>(value.size());
    if (!writeValue(file, length))
      return false;
    file.write(value.data(), static_cast<std::streamsize>(value.size()));
    return static_cast<bool>(file);
  }
  case FieldType::Vec2:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::vec2 *>(address)), 2);
  case FieldType::Vec3:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::vec3 *>(address)), 3);
  case FieldType::Vec4:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::vec4 *>(address)), 4);
  case FieldType::Mat2:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::mat2 *>(address)), 4);
  case FieldType::Mat3:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::mat3 *>(address)), 9);
  case FieldType::Mat4:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::mat4 *>(address)), 16);
  case FieldType::Quaternion:
    return writeFloats(
        file, glm::value_ptr(*reinterpret_cast<const glm::quat *>(address)), 4);
  case FieldType::Entity:
    return writeValue(file, *reinterpret_cast<const Entity *>(address));
  }
  return false;
}

template <typename T> bool readValue(std::ifstream &file, T &value) {
  file.read(reinterpret_cast<char *>(&value), sizeof(value));
  return static_cast<bool>(file);
}

bool readFloats(std::ifstream &file, float *values, size_t count) {
  file.read(reinterpret_cast<char *>(values),
            static_cast<std::streamsize>(count * sizeof(float)));
  return static_cast<bool>(file);
}

bool readField(std::ifstream &file, char *address, FieldType type,
               std::streampos sceneEnd) {
  switch (type) {
  case FieldType::Float:
    return readValue(file, *reinterpret_cast<float *>(address));
  case FieldType::Int:
    return readValue(file, *reinterpret_cast<int *>(address));
  case FieldType::Bool:
    return readValue(file, *reinterpret_cast<bool *>(address));
  case FieldType::String: {
    uint64_t length = 0;
    if (!readValue(file, length) ||
        length > static_cast<uint64_t>(std::numeric_limits<size_t>::max()) ||
        length >
            static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()))
      return false;
    const std::streampos position = file.tellg();
    if (position < 0 || sceneEnd < position ||
        length > static_cast<uint64_t>(sceneEnd - position))
      return false;
    auto &value = *reinterpret_cast<std::string *>(address);
    value.resize(static_cast<size_t>(length));
    file.read(value.data(), static_cast<std::streamsize>(value.size()));
    return static_cast<bool>(file);
  }
  case FieldType::Vec2:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::vec2 *>(address)), 2);
  case FieldType::Vec3:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::vec3 *>(address)), 3);
  case FieldType::Vec4:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::vec4 *>(address)), 4);
  case FieldType::Mat2:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::mat2 *>(address)), 4);
  case FieldType::Mat3:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::mat3 *>(address)), 9);
  case FieldType::Mat4:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::mat4 *>(address)), 16);
  case FieldType::Quaternion:
    return readFloats(
        file, glm::value_ptr(*reinterpret_cast<glm::quat *>(address)), 4);
  case FieldType::Entity:
    return readValue(file, *reinterpret_cast<Entity *>(address));
  }
  return false;
}

#define ECS_SCENE_VARIANT_TYPE(Type) Type,
using SceneComponent =
    std::variant<ECS_COMPONENTS(ECS_SCENE_VARIANT_TYPE) std::monostate>;
#undef ECS_SCENE_VARIANT_TYPE

struct SceneEntity {
  std::vector<SceneComponent> components;
};

#define ECS_COUNT_REGISTERED_TYPE(Type) +1
constexpr uint32_t registeredComponentCount =
    0 ECS_COMPONENTS(ECS_COUNT_REGISTERED_TYPE);
#undef ECS_COUNT_REGISTERED_TYPE

} // namespace

bool SceneSerializer::save(const ECS &ecs, const std::string &path) {
  std::vector<SceneEntity> scene;
  {
    std::lock_guard<std::mutex> lock(ecs.mutex);
    if (ecs.entityManager.entities().size() >
        static_cast<size_t>(std::numeric_limits<uint32_t>::max()))
      return false;
    scene.reserve(ecs.entityManager.entities().size());
    std::unordered_map<Entity, uint32_t, EntityHash> entityIndices;
    entityIndices.reserve(ecs.entityManager.entities().size());
    for (size_t index = 0; index < ecs.entityManager.entities().size(); ++index)
      entityIndices.emplace(ecs.entityManager.entities()[index],
                            static_cast<uint32_t>(index));

    for (Entity entity : ecs.entityManager.entities()) {
      SceneEntity &sceneEntity = scene.emplace_back();
      auto copyComponent = [&]<typename T>() {
        if (const T *value = ecs.componentStorage<T>().get(entity)) {
          if constexpr (std::is_same_v<T, Parent>) {
            const auto parent = entityIndices.find(value->entity);
            if (parent != entityIndices.end())
              sceneEntity.components.emplace_back(
                  Parent{Entity{parent->second, 0}});
          } else {
            sceneEntity.components.emplace_back(*value);
          }
        }
      };
#define ECS_COPY_COMPONENT(Type) copyComponent.template operator()<Type>();
      ECS_COMPONENTS(ECS_COPY_COMPONENT)
#undef ECS_COPY_COMPONENT
    }
  }

  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  if (!file)
    return false;
  file.write(reinterpret_cast<const char *>(&sceneMagic), sizeof(sceneMagic));
  file.write(reinterpret_cast<const char *>(&sceneVersion),
             sizeof(sceneVersion));
  const uint64_t entityCount = scene.size();
  file.write(reinterpret_cast<const char *>(&entityCount), sizeof(entityCount));

  for (const SceneEntity &sceneEntity : scene) {
    const uint32_t componentCount =
        static_cast<uint32_t>(sceneEntity.components.size());
    file.write(reinterpret_cast<const char *>(&componentCount),
               sizeof(componentCount));

    auto writeFields = [&]<typename T>(const T &value) {
      if constexpr (std::is_same_v<T, std::monostate>) {
        return;
      } else {
        const ComponentInfo &info = reflect<T>();
        const uint16_t nameLength = static_cast<uint16_t>(info.name.size());
        file.write(reinterpret_cast<const char *>(&nameLength),
                   sizeof(nameLength));
        file.write(info.name.data(),
                   static_cast<std::streamsize>(info.name.size()));
        const uint32_t fieldCount = static_cast<uint32_t>(info.fieldCount);
        file.write(reinterpret_cast<const char *>(&fieldCount),
                   sizeof(fieldCount));
        const char *base = reinterpret_cast<const char *>(&value);
        for (size_t i = 0; i < info.fieldCount; ++i) {
          const FieldInfo &field = info.fields[i];
          const uint8_t type = static_cast<uint8_t>(field.type);
          file.write(reinterpret_cast<const char *>(&type), sizeof(type));
          if (!writeField(file, base + field.offset, field.type))
            return;
        }
      }
    };
    for (const SceneComponent &component : sceneEntity.components)
      std::visit(writeFields, component);
  }
  return static_cast<bool>(file);
}

bool SceneSerializer::load(ECS &ecs, const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return false;

  uint32_t fileMagic = 0;
  uint32_t fileVersion = 0;
  uint64_t entityCount = 0;
  file.read(reinterpret_cast<char *>(&fileMagic), sizeof(fileMagic));
  file.read(reinterpret_cast<char *>(&fileVersion), sizeof(fileVersion));
  file.read(reinterpret_cast<char *>(&entityCount), sizeof(entityCount));
  if (!file || fileMagic != sceneMagic ||
      fileVersion < oldestSupportedSceneVersion || fileVersion > sceneVersion)
    return false;

  const std::streampos sceneStart = file.tellg();
  file.seekg(0, std::ios::end);
  const std::streampos sceneEnd = file.tellg();
  if (sceneStart < 0 || sceneEnd < sceneStart)
    return false;
  const auto remainingBytes = static_cast<uint64_t>(sceneEnd - sceneStart);
  constexpr uint64_t minimumEntityBytes = sizeof(uint32_t);
  if (entityCount > remainingBytes / minimumEntityBytes)
    return false;
  file.seekg(sceneStart);

  std::vector<SceneEntity> scene;
  if (entityCount > scene.max_size())
    return false;
  scene.reserve(static_cast<size_t>(entityCount));

  for (uint64_t i = 0; i < entityCount; ++i) {
    uint32_t componentCount = 0;
    file.read(reinterpret_cast<char *>(&componentCount),
              sizeof(componentCount));
    if (!file || componentCount > registeredComponentCount)
      return false;

    SceneEntity &sceneEntity = scene.emplace_back();
    sceneEntity.components.reserve(componentCount);
    std::unordered_set<std::string> componentNames;

    for (uint32_t component = 0; component < componentCount; ++component) {
      uint16_t nameLength = 0;
      uint32_t fieldCount = 0;
      file.read(reinterpret_cast<char *>(&nameLength), sizeof(nameLength));
      std::string name(nameLength, '\0');
      file.read(name.data(), nameLength);
      file.read(reinterpret_cast<char *>(&fieldCount), sizeof(fieldCount));
      if (!file || !componentNames.insert(name).second)
        return false;

      bool recognized = false;
      bool valid = true;
      std::optional<SceneComponent> parsedComponent;
      auto readFields = [&]<typename T>(const char *typeName) {
        if (name != typeName)
          return;
        recognized = true;
        T value{};
        char *base = reinterpret_cast<char *>(&value);
        const ComponentInfo &info = reflect<T>();
        if (fieldCount != info.fieldCount) {
          valid = false;
          return;
        }
        for (size_t fieldIndex = 0; fieldIndex < info.fieldCount;
             ++fieldIndex) {
          uint8_t type = 0;
          file.read(reinterpret_cast<char *>(&type), sizeof(type));
          if (!file ||
              type != static_cast<uint8_t>(info.fields[fieldIndex].type)) {
            valid = false;
            return;
          }
          if (!readField(file, base + info.fields[fieldIndex].offset,
                         info.fields[fieldIndex].type, sceneEnd)) {
            valid = false;
            return;
          }
        }
        parsedComponent.emplace(value);
      };
#define ECS_READ_BINARY(Type) readFields.template operator()<Type>(#Type);
      ECS_COMPONENTS(ECS_READ_BINARY)
#undef ECS_READ_BINARY
      if (!recognized || !valid || !parsedComponent)
        return false;
      sceneEntity.components.push_back(*parsedComponent);
    }
  }

  // The current version has no optional footer. Reject trailing data so a
  // truncated/concatenated scene is not silently accepted as valid.
  if (!file || file.peek() != std::char_traits<char>::eof())
    return false;

  std::vector<std::optional<uint32_t>> parentIndices(scene.size());
  for (size_t childIndex = 0; childIndex < scene.size(); ++childIndex) {
    for (const SceneComponent &component : scene[childIndex].components) {
      if (const Parent *parent = std::get_if<Parent>(&component)) {
        if (parent->entity.id >= scene.size() ||
            parent->entity.id == childIndex)
          return false;
        parentIndices[childIndex] = parent->entity.id;
      }
    }
  }
  for (size_t childIndex = 0; childIndex < parentIndices.size(); ++childIndex) {
    std::optional<uint32_t> current = parentIndices[childIndex];
    for (size_t depth = 0; current && depth < parentIndices.size(); ++depth) {
      if (*current == childIndex)
        return false;
      current = parentIndices[*current];
    }
    if (current)
      return false;
  }

  std::vector<Entity> created;
  std::vector<Entity> destroyed;
  std::vector<std::pair<Entity, std::type_index>> added;
  std::vector<std::function<void(Entity)>> createdCallbacks;
  std::vector<std::function<void(Entity)>> destroyedCallbacks;
  std::vector<std::function<void(Entity, std::type_index)>> addedCallbacks;
  {
    std::lock_guard<std::mutex> lock(ecs.mutex);

    // Complete all predictable allocations before clearing the live scene.
    // If one fails, the existing ECS remains untouched.
    destroyed = ecs.entityManager.entities();
    created.reserve(scene.size());
    size_t totalComponentCount = 0;
    for (const SceneEntity &sceneEntity : scene) {
      if (sceneEntity.components.size() >
          std::numeric_limits<size_t>::max() - totalComponentCount)
        return false;
      totalComponentCount += sceneEntity.components.size();
    }
    added.reserve(totalComponentCount);
    createdCallbacks = ecs.createdEvents;
    destroyedCallbacks = ecs.destroyedEvents;
    addedCallbacks = ecs.addedEvents;
    ecs.entityManager.reserveAdditional(scene.size());
    auto countComponents = [&]<typename T>() {
      size_t count = 0;
      for (const SceneEntity &sceneEntity : scene)
        for (const SceneComponent &component : sceneEntity.components)
          count += std::holds_alternative<T>(component) ? 1 : 0;
      return count;
    };
#define ECS_RESERVE_SCENE_POOL(Type)                                           \
  ecs.componentStorage<Type>().reserve(                                        \
      countComponents.template operator()<Type>());
    ECS_COMPONENTS(ECS_RESERVE_SCENE_POOL)
#undef ECS_RESERVE_SCENE_POOL

    ecs.entityManager.clear();
    ecs.pendingDestroy.clear();
    auto clearPool = [](auto &pool) {
      if constexpr (requires { pool.clear(); })
        pool.clear();
    };
    std::apply([&](auto &...pool) { (clearPool(pool), ...); },
               ecs.componentPools);
    for (Entity entity : destroyed)
      ecs.notifyGroups(entity);

    for (size_t index = 0; index < scene.size(); ++index)
      created.push_back(ecs.entityManager.create());

    for (size_t index = 0; index < scene.size(); ++index) {
      const Entity entity = created[index];
      const SceneEntity &sceneEntity = scene[index];
      for (const SceneComponent &component : sceneEntity.components) {
        std::visit(
            [&]<typename T>(const T &value) {
              if constexpr (!std::is_same_v<T, std::monostate>) {
                if constexpr (std::is_same_v<T, Parent>) {
                  ecs.componentStorage<Parent>().add(
                      entity, Parent{created[value.entity.id]});
                } else {
                  ecs.componentStorage<T>().add(entity, value);
                }
                ecs.notifyGroups(entity, typeid(T));
                added.emplace_back(entity, typeid(T));
              }
            },
            component);
      }
    }
    // Scene replacement is an explicit memory boundary: discard capacity left
    // behind by the previous scene once the replacement is fully installed.
    ecs.compactMemoryUnlocked();
  }

  for (Entity entity : destroyed)
    for (auto &callback : destroyedCallbacks)
      callback(entity);
  for (Entity entity : created)
    for (auto &callback : createdCallbacks)
      callback(entity);
  for (const auto &[entity, type] : added)
    for (auto &callback : addedCallbacks)
      callback(entity, type);
  return true;
}
