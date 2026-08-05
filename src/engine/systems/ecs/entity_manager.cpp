#include "entity_manager.h"
#include <algorithm>
#include <functional>
#include <stdexcept>

namespace {

template <typename T>
void reserveWithGrowth(std::vector<T> &values, size_t additional) {
  if (additional > values.max_size() - values.size())
    throw std::length_error("Entity capacity exceeds container limits");

  const size_t required = values.size() + additional;
  if (required <= values.capacity())
    return;

  const size_t growth = values.capacity() / 2 + 1;
  const size_t grown = growth > values.max_size() - values.capacity()
                           ? values.max_size()
                           : values.capacity() + growth;
  values.reserve(grown > required ? grown : required);
}

} // namespace

size_t EntityHash::operator()(Entity entity) const noexcept {
  const uint64_t packed = (static_cast<uint64_t>(entity.id) << 32) |
                          static_cast<uint64_t>(entity.generation);
  return std::hash<uint64_t>{}(packed);
}

Entity EntityManager::create() {
  if (freeIds.empty() && nextId == std::numeric_limits<uint32_t>::max())
    throw std::length_error("Entity ID space exhausted");

  // Reserve every affected vector before changing IDs so allocation failure
  // cannot leave the manager in a partially-created state.
  reserveAdditional(1);

  uint32_t id;
  if (freeIds.empty()) {
    id = nextId++;
    generations.push_back(initialGeneration);
    alive.push_back(false);
    aliveIndices.push_back(invalidIndex);
  } else {
    id = freeIds.front();
    freeIds.pop();
  }
  alive[id] = true;
  Entity entity{id, generations[id]};
  aliveIndices[id] = aliveEntities.size();
  aliveEntities.push_back(entity);
  return entity;
}

void EntityManager::reserveAdditional(size_t count) {
  reserveWithGrowth(aliveEntities, count);
  const size_t newIds = count > freeIds.size() ? count - freeIds.size() : 0;
  reserveWithGrowth(generations, newIds);
  reserveWithGrowth(alive, newIds);
  reserveWithGrowth(aliveIndices, newIds);
}

bool EntityManager::destroy(Entity entity) {
  if (!isAlive(entity))
    return false;

  const bool canReuseId =
      generations[entity.id] != std::numeric_limits<uint32_t>::max();
  // queue::push may allocate. Do it before changing any entity state so an
  // allocation failure cannot leave a half-destroyed entity behind.
  if (canReuseId)
    freeIds.push(entity.id);

  const size_t index = aliveIndices[entity.id];
  const size_t last = aliveEntities.size() - 1;
  if (index != last) {
    aliveEntities[index] = aliveEntities[last];
    aliveIndices[aliveEntities[index].id] = index;
  }
  aliveEntities.pop_back();
  aliveIndices[entity.id] = invalidIndex;
  alive[entity.id] = false;
  // Once the generation counter is exhausted, retire the ID rather than
  // wrapping and accidentally making an ancient entity handle valid again.
  if (canReuseId)
    ++generations[entity.id];
  return true;
}

std::optional<Entity> EntityManager::find(uint32_t id) const {
  if (id >= alive.size() || !alive[id])
    return std::nullopt;
  return Entity{id, generations[id]};
}

bool EntityManager::isAlive(Entity entity) const {
  return entity.id < alive.size() && alive[entity.id] &&
         generations[entity.id] == entity.generation;
}

void EntityManager::shrinkToFit() {
  if (aliveEntities.empty() && (!generations.empty() || !freeIds.empty()))
    clear();

  auto shrink = []<typename T>(std::vector<T> &values) {
    if (values.empty())
      std::vector<T>().swap(values);
    else
      values.shrink_to_fit();
  };
  shrink(generations);
  shrink(alive);
  shrink(aliveEntities);
  shrink(aliveIndices);
}

size_t EntityManager::estimatedUsedBytes() const {
  return generations.size() * sizeof(uint32_t) + (alive.size() + 7) / 8 +
         aliveEntities.size() * sizeof(Entity) +
         aliveIndices.size() * sizeof(size_t) +
         freeIds.size() * sizeof(uint32_t);
}

size_t EntityManager::estimatedReservedBytes() const {
  return generations.capacity() * sizeof(uint32_t) +
         (alive.capacity() + 7) / 8 +
         aliveEntities.capacity() * sizeof(Entity) +
         aliveIndices.capacity() * sizeof(size_t) +
         freeIds.size() * sizeof(uint32_t);
}

void EntityManager::clear() {
  uint32_t maximumGeneration = initialGeneration;
  for (uint32_t generation : generations)
    maximumGeneration = std::max(maximumGeneration, generation);
  if (maximumGeneration == std::numeric_limits<uint32_t>::max())
    throw std::overflow_error("Entity generation space exhausted");
  initialGeneration = maximumGeneration + 1;
  nextId = 0;
  freeIds = {};
  generations.clear();
  alive.clear();
  aliveEntities.clear();
  aliveIndices.clear();
}
