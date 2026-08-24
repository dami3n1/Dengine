#pragma once

#include "glm/ext/vector_float3.hpp"
#include "entity_manager.h"
#include "reflection.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

// Add components here
#define ECS_COMPONENTS(X)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
  X(Name)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
  X(Parent)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
  X(Position)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
  X(Velocity)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
  X(Health)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
  X(AmbientLight)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      \
  X(DiffuseLight)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      \
  X(SpecularLight)

// add structs for the components here
//
struct Name {
  std::string value = "Entity";
};

struct Parent {
  Entity entity;
};

struct Position {
  // Local to Parent when one is assigned; otherwise this is a world position.
  glm::vec3 position = glm::vec3(0.f);
};

struct Velocity {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

struct Health {
  int current = 100;
  int max = 100;
};

struct AmbientLight {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
};

struct DiffuseLight {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
};

struct SpecularLight {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
};

// Reflection metadata
// describes each component's fields for ImGui and scene serialization.
#define ECS_REFLECT_XYZ(Type)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
  template <> struct Reflection<Type> {                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                \
    inline static constexpr std::array<FieldInfo, 3> fields{{{"x", FieldType::Float, offsetof(Type, x)}, {"y", FieldType::Float, offsetof(Type, y)}, {"z", FieldType::Float, offsetof(Type, z)}}};                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
    inline static constexpr ComponentInfo info{#Type, fields.data(), 3};                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
  };

#define ECS_REFLECT_RGB(Type)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
  template <> struct Reflection<Type> {                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                \
    inline static constexpr std::array<FieldInfo, 3> fields{{{"r", FieldType::Float, offsetof(Type, r)}, {"g", FieldType::Float, offsetof(Type, g)}, {"b", FieldType::Float, offsetof(Type, b)}}};                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
    inline static constexpr ComponentInfo info{#Type, fields.data(), 3};                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
  };

ECS_REFLECT_XYZ(Velocity)
ECS_REFLECT_RGB(AmbientLight)
ECS_REFLECT_RGB(DiffuseLight)
ECS_REFLECT_RGB(SpecularLight)

template <> struct Reflection<Position> {
  inline static constexpr std::array<FieldInfo, 1> fields{{
      {"position", FieldType::Vec3, offsetof(Position, position)},
  }};
  inline static constexpr ComponentInfo info{"Position", fields.data(),
                                              fields.size()};
};

template <> struct Reflection<Name> {
  inline static constexpr std::array<FieldInfo, 1> fields{{
      {"value", FieldType::String, offsetof(Name, value)},
  }};
  inline static constexpr ComponentInfo info{"Name", fields.data(), fields.size()};
};

template <> struct Reflection<Parent> {
  inline static constexpr std::array<FieldInfo, 1> fields{{
      {"entity", FieldType::Entity, offsetof(Parent, entity)},
  }};
  inline static constexpr ComponentInfo info{"Parent", fields.data(),
                                              fields.size()};
};

template <> struct Reflection<Health> {
  inline static constexpr std::array<FieldInfo, 2> fields{{
      {"current", FieldType::Int, offsetof(Health, current)},
      {"max", FieldType::Int, offsetof(Health, max)},
  }};

  inline static constexpr ComponentInfo info{
      "Health",
      fields.data(),
      fields.size(),
  };
};

#undef ECS_REFLECT_XYZ
#undef ECS_REFLECT_RGB
