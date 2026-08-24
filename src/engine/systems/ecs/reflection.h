#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

enum class FieldType : std::uint8_t {
  Float,
  Int,
  Bool,
  String,
  Vec2,
  Vec3,
  Vec4,
  Mat2,
  Mat3,
  Mat4,
  Quaternion,
  Entity,
};

struct FieldInfo {
  // Reflected field names are also used as ImGui labels, which require a
  // null-terminated string.
  const char *name;
  FieldType type;
  size_t offset;
};

struct ComponentInfo {
  std::string_view name;
  const FieldInfo *fields;
  size_t fieldCount;
};

template <typename T> struct Reflection;

template <typename T> constexpr const ComponentInfo &reflect() {
  return Reflection<T>::info;
}
