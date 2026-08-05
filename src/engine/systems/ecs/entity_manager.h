#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <queue>
#include <vector>

struct Entity {
  uint32_t id = 0;
  uint32_t generation = 0;

  friend bool operator==(Entity, Entity) = default;
};

struct EntityHash {
  size_t operator()(Entity entity) const noexcept;
};

class EntityManager {
public:
  Entity create();
  void reserveAdditional(size_t count);
  bool destroy(Entity entity);
  std::optional<Entity> find(uint32_t id) const;
  bool isAlive(Entity entity) const;
  void clear();
  void shrinkToFit();
  const std::vector<Entity> &entities() const { return aliveEntities; }
  size_t estimatedUsedBytes() const;
  size_t estimatedReservedBytes() const;

private:
  static constexpr size_t invalidIndex = std::numeric_limits<size_t>::max();

  uint32_t nextId = 0;
  uint32_t initialGeneration = 0;
  std::queue<uint32_t> freeIds;
  std::vector<uint32_t> generations;
  std::vector<bool> alive;
  std::vector<Entity> aliveEntities;
  std::vector<size_t> aliveIndices;
};
