#pragma once

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "components.h"
#include "entity_manager.h"

// Functions ending in Unlocked do not acquire the ECS mutex. Their caller must
// already hold the mutex for the entire operation.

template <typename... Components> class PersistentGroup;
class SceneSerializer;

// Sparse-set storage: components and entity IDs stay contiguous in dense
// arrays; sparse[entity] gives the dense index in O(1). Removal swaps the last
// dense element into the removed slot, then pops, preserving cache-friendly
// storage. Pool operations are O(1) expected (vector indexing plus occasional
// growth). A separate pool is created for each component type.
template <typename T> class ComponentPool {
  static constexpr size_t invalid = std::numeric_limits<size_t>::max();
  std::vector<T> denseComponents;
  std::vector<Entity> denseEntities;
  std::vector<size_t> sparse;

  void ensure(Entity entity) {
    if (entity.id >= sparse.size()) {
      sparse.resize(static_cast<size_t>(entity.id) + 1, invalid);
    }
  }

public:
  bool add(Entity entity, const T &component) {
    ensure(entity);
    if (contains(entity))
      return false;
    denseComponents.push_back(component);
    try {
      denseEntities.push_back(entity);
    } catch (...) {
      denseComponents.pop_back();
      throw;
    }
    sparse[entity.id] = denseComponents.size() - 1;
    return true;
  }
  bool contains(Entity entity) const {
    if (entity.id >= sparse.size())
      return false;
    const size_t index = sparse[entity.id];
    return index != invalid && index < denseEntities.size() &&
           denseEntities[index] == entity;
  }
  bool has(Entity entity) const { return contains(entity); }
  T *get(Entity entity) {
    return contains(entity) ? &denseComponents[sparse[entity.id]] : nullptr;
  }
  const T *get(Entity entity) const {
    return contains(entity) ? &denseComponents[sparse[entity.id]] : nullptr;
  }
  bool set(Entity entity, const T &component) {
    T *value = get(entity);
    if (!value)
      return false;
    *value = component;
    return true;
  }
  bool remove(Entity entity) {
    if (!contains(entity))
      return false;
    size_t index = sparse[entity.id];
    size_t last = denseComponents.size() - 1;
    if (index != last) {
      denseComponents[index] = std::move(denseComponents[last]);
      denseEntities[index] = denseEntities[last];
      sparse[denseEntities[index].id] = index;
    }
    denseComponents.pop_back();
    denseEntities.pop_back();
    sparse[entity.id] = invalid;
    return true;
  }
  void clear() {
    denseComponents.clear();
    denseEntities.clear();
    sparse.clear();
  }
  void reserve(size_t count) {
    denseComponents.reserve(count);
    denseEntities.reserve(count);
    // A freshly loaded scene commonly assigns components to IDs in the range
    // [0, count). Reserving the sparse side as well prevents one more
    // allocation per pool while the scene is being installed.
    sparse.reserve(count);
  }
  size_t capacity() const { return denseComponents.capacity(); }
  bool empty() const { return denseComponents.empty(); }
  size_t size() const { return denseComponents.size(); }
  size_t estimatedUsedBytes() const {
    return denseComponents.size() * sizeof(T) +
           denseEntities.size() * sizeof(Entity) +
           sparse.size() * sizeof(size_t);
  }
  size_t estimatedReservedBytes() const {
    return denseComponents.capacity() * sizeof(T) +
           denseEntities.capacity() * sizeof(Entity) +
           sparse.capacity() * sizeof(size_t);
  }
  void shrinkToFit() {
    while (!sparse.empty() && sparse.back() == invalid)
      sparse.pop_back();
    auto shrink = []<typename Value>(std::vector<Value> &values) {
      if (values.empty())
        std::vector<Value>().swap(values);
      else
        values.shrink_to_fit();
    };
    shrink(denseComponents);
    shrink(denseEntities);
    shrink(sparse);
  }
  T &getRef(Entity entity) {
    if (!contains(entity))
      throw std::out_of_range("Component does not exist");
    return denseComponents[sparse[entity.id]];
  }
  const T &getRef(Entity entity) const {
    if (!contains(entity))
      throw std::out_of_range("Component does not exist");
    return denseComponents[sparse[entity.id]];
  }
  const std::vector<Entity> &entities() const { return denseEntities; }
};

class ECS {
private:
  template <typename...> friend class ECSView;
  template <typename...> friend class PersistentGroup;
  friend class SceneSerializer;
  template <typename T> ComponentPool<T> &componentStorage();
  template <typename T> const ComponentPool<T> &componentStorage() const;

  EntityManager entityManager;
  std::vector<Entity> pendingDestroy;
  size_t removalsSinceCompaction = 0;

#define ECS_POOL_TYPE(Type) ComponentPool<Type>,
  std::tuple<ECS_COMPONENTS(ECS_POOL_TYPE) std::monostate> componentPools;
#undef ECS_POOL_TYPE
  mutable std::mutex mutex;
  struct GroupUpdate {
    std::unordered_set<std::type_index> types;
    std::function<void(Entity)> update;
    std::function<bool()> active;
    std::function<void()> compact;
  };
  std::vector<GroupUpdate> groupUpdates;
  std::vector<std::function<void(Entity)>> createdEvents;
  std::vector<std::function<void(Entity)>> destroyedEvents;
  std::vector<std::function<void(Entity, std::type_index)>> addedEvents;
  std::vector<std::function<void(Entity, std::type_index)>> removedEvents;

  void notifyGroups(Entity entity);
  void notifyGroups(Entity entity, std::type_index type);
  bool isAliveUnlocked(Entity entity) const;
  bool destroyEntityUnlocked(Entity entity);
  bool wouldCreateParentCycleUnlocked(Entity child, Entity parent) const;
  std::optional<glm::vec3> worldPositionUnlocked(Entity entity) const;
  void compactMemoryIfNeededUnlocked();
  void compactMemoryUnlocked();
  static void warnUnsafeReferenceAccess();

public:
  struct ComponentStatistics {
    std::string name;
    size_t count = 0;
    size_t capacity = 0;
    size_t elementSize = 0;
    size_t usedBytes = 0;
    size_t reservedBytes = 0;
  };

  struct Statistics {
    size_t entityCount = 0;
    size_t componentCount = 0;
    size_t pendingDestroyCount = 0;
    size_t activeGroupCount = 0;
    size_t estimatedUsedBytes = 0;
    size_t estimatedReservedBytes = 0;
    std::vector<ComponentStatistics> components;
  };

  Entity createEntity();
  void createEntities(size_t count);
  std::optional<Entity> findEntity(uint32_t id) const;
  // Names are not required to be unique; this returns the first live match.
  std::optional<Entity> findEntityByName(std::string_view name) const;
  std::vector<Entity> getEntities() const;
  std::optional<Entity> getParent(Entity entity) const;
  // Reparenting and detaching preserve the child's current world position.
  bool setParent(Entity child, Entity parent);
  bool clearParent(Entity child);
  std::optional<glm::vec3> getWorldPosition(Entity entity) const;
  void destroyEntity(Entity entity);
  void destroyLater(Entity entity);
  void flush();
  bool isAlive(Entity entity) const;
  void onEntityCreated(std::function<void(Entity)> callback);
  void onEntityDestroyed(std::function<void(Entity)> callback);
  void onComponentAdded(std::function<void(Entity, std::type_index)> callback);
  void
  onComponentRemoved(std::function<void(Entity, std::type_index)> callback);
  Statistics statistics() const;

  ECS() = default;

  template <typename T> bool addComponent(Entity entity, const T &component);
  template <typename T> bool setComponent(Entity entity, const T &component);
  template <typename T> std::optional<T> getComponent(Entity entity) const;
  template <typename T>
  std::optional<T> getComponent(const std::optional<Entity> &entity) const;
  template <typename T> T &getComponentRef(Entity entity);
  template <typename T> const T &getComponentRef(Entity entity) const;
  template <typename T> bool removeComponent(Entity entity);
  template <typename T> bool hasComponent(Entity entity) const;

  // view() takes one lock while selecting its smallest pool. Iteration performs
  // no locking or allocation; callers must prevent mutation while iterating.
  template <typename... Components> auto view() const;
  template <typename... Components>
  std::shared_ptr<PersistentGroup<Components...>> createGroup();

  void forEachComponentName(
      Entity entity,
      const std::function<void(const std::string &)> &callback) const;
};

template <typename... Components> class PersistentGroup {
  friend class ECS;
  std::vector<Entity> members;
  std::unordered_map<Entity, size_t, EntityHash> indices;

  void update(Entity entity, const ECS &ecs) {
    bool matches = (ecs.componentStorage<Components>().contains(entity) && ...);
    auto it = indices.find(entity);
    if (matches && it == indices.end()) {
      const size_t index = members.size();
      members.push_back(entity);
      try {
        indices.emplace(entity, index);
      } catch (...) {
        members.pop_back();
        throw;
      }
    } else if (!matches && it != indices.end()) {
      size_t index = it->second;
      size_t last = members.size() - 1;
      if (index != last) {
        members[index] = members[last];
        indices[members[index]] = index;
      }
      members.pop_back();
      indices.erase(it);
    }
  }

public:
  using iterator = std::vector<Entity>::const_iterator;
  iterator begin() const { return members.begin(); }
  iterator end() const { return members.end(); }
  size_t size() const { return members.size(); }
};

template <typename... Components> class ECSView {
  const ECS *ecs;
  const std::vector<Entity> *candidates;

  bool matches(Entity entity) const {
    return (ecs->componentStorage<Components>().contains(entity) && ...);
  }

public:
  class iterator {
    const ECSView *view;
    size_t index;

    void skip() {
      while (index < view->candidates->size() &&
             !view->matches((*view->candidates)[index])) {
        ++index;
      }
    }

  public:
    using value_type = Entity;
    iterator(const ECSView *owner, size_t position)
        : view(owner), index(position) {
      skip();
    }
    Entity operator*() const { return (*view->candidates)[index]; }
    iterator &operator++() {
      ++index;
      skip();
      return *this;
    }
    bool operator!=(const iterator &other) const {
      return index != other.index;
    }
  };

  ECSView(const ECS *owner, const std::vector<Entity> *candidateEntities)
      : ecs(owner), candidates(candidateEntities) {}
  iterator begin() const { return iterator(this, 0); }
  iterator end() const { return iterator(this, candidates->size()); }
};

template <typename T> ComponentPool<T> &ECS::componentStorage() {
  return std::get<ComponentPool<T>>(componentPools);
}

template <typename T> const ComponentPool<T> &ECS::componentStorage() const {
  return std::get<ComponentPool<T>>(componentPools);
}

template <typename T>
bool ECS::addComponent(Entity entity, const T &component) {
  if constexpr (std::is_same_v<T, Parent>)
    return setParent(entity, component.entity);

  std::vector<std::function<void(Entity, std::type_index)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!isAliveUnlocked(entity))
      return false;
    if (componentStorage<T>().contains(entity))
      return false;
    // Copy potentially allocating callbacks before changing component state.
    callbacks = addedEvents;
    if (!componentStorage<T>().add(entity, component))
      return false;
    try {
      notifyGroups(entity, typeid(T));
    } catch (...) {
      // A persistent group may need to allocate for its new member. Roll the
      // component and any groups already updated back to their original state
      // if that allocation fails.
      componentStorage<T>().remove(entity);
      notifyGroups(entity, typeid(T));
      throw;
    }
  }
  for (auto &callback : callbacks)
    callback(entity, typeid(T));
  return true;
}

template <typename T>
bool ECS::setComponent(Entity entity, const T &component) {
  if constexpr (std::is_same_v<T, Parent>)
    return setParent(entity, component.entity);

  std::lock_guard<std::mutex> lock(mutex);
  if (!isAliveUnlocked(entity))
    return false;
  return componentStorage<T>().set(entity, component);
}

template <typename T> std::optional<T> ECS::getComponent(Entity entity) const {
  std::lock_guard<std::mutex> lock(mutex);
  if (!isAliveUnlocked(entity))
    return std::nullopt;
  const T *component = componentStorage<T>().get(entity);
  return component == nullptr ? std::nullopt : std::optional<T>(*component);
}

template <typename T>
std::optional<T>
ECS::getComponent(const std::optional<Entity> &entity) const {
  if (!entity)
    throw std::out_of_range("Entity lookup did not find a matching entity");
  return getComponent<T>(*entity);
}

// The caller must ensure no concurrent mutation while using this reference.
template <typename T> T &ECS::getComponentRef(Entity entity) {
#ifndef NDEBUG
  warnUnsafeReferenceAccess();
#endif
  return componentStorage<T>().getRef(entity);
}

template <typename T> const T &ECS::getComponentRef(Entity entity) const {
#ifndef NDEBUG
  warnUnsafeReferenceAccess();
#endif
  return componentStorage<T>().getRef(entity);
}

template <typename T> bool ECS::removeComponent(Entity entity) {
  if constexpr (std::is_same_v<T, Parent>)
    return clearParent(entity);

  std::vector<std::function<void(Entity, std::type_index)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!isAliveUnlocked(entity))
      return false;
    if (!componentStorage<T>().contains(entity))
      return false;
    // Copy potentially allocating callbacks before changing component state.
    callbacks = removedEvents;
    if (!componentStorage<T>().remove(entity))
      return false;
    notifyGroups(entity, typeid(T));
  }
  for (auto &callback : callbacks)
    callback(entity, typeid(T));
  return true;
}

template <typename T> bool ECS::hasComponent(Entity entity) const {
  std::lock_guard<std::mutex> lock(mutex);
  if (!isAliveUnlocked(entity))
    return false;
  return componentStorage<T>().has(entity);
}

template <typename... Components> auto ECS::view() const {
  static_assert(sizeof...(Components) > 0,
                "A view needs at least one component");

  std::lock_guard<std::mutex> lock(mutex);
  using FirstComponent = std::tuple_element_t<0, std::tuple<Components...>>;
  const std::vector<Entity> *candidates =
      &componentStorage<FirstComponent>().entities();

  auto chooseSmaller = [&]<typename T>() {
    const auto &entities = componentStorage<T>().entities();
    if (entities.size() < candidates->size()) {
      candidates = &entities;
    }
  };
  (chooseSmaller.template operator()<Components>(), ...);

  return ECSView<Components...>(this, candidates);
}

template <typename... Components>
std::shared_ptr<PersistentGroup<Components...>> ECS::createGroup() {
  static_assert(sizeof...(Components) > 0,
                "A persistent group needs at least one component");
  std::lock_guard<std::mutex> lock(mutex);
  auto group = std::make_shared<PersistentGroup<Components...>>();
  using FirstComponent = std::tuple_element_t<0, std::tuple<Components...>>;
  const auto *candidates = &componentStorage<FirstComponent>().entities();

  auto chooseSmaller = [&]<typename T>() {
    const auto &entities = componentStorage<T>().entities();
    if (entities.size() < candidates->size())
      candidates = &entities;
  };
  (chooseSmaller.template operator()<Components>(), ...);

  for (Entity entity : *candidates) {
    if ((componentStorage<Components>().contains(entity) && ...)) {
      group->members.push_back(entity);
      group->indices[entity] = group->members.size() - 1;
    }
  }
  std::weak_ptr<PersistentGroup<Components...>> weakGroup = group;
  std::unordered_set<std::type_index> types{typeid(Components)...};
  groupUpdates.push_back({std::move(types),
                          [this, weakGroup](Entity entity) {
                            if (auto activeGroup = weakGroup.lock())
                              activeGroup->update(entity, *this);
                          },
                          [weakGroup] { return !weakGroup.expired(); },
                          [weakGroup] {
                            if (auto activeGroup = weakGroup.lock()) {
                              activeGroup->members.shrink_to_fit();
                              activeGroup->indices.rehash(0);
                            }
                          }});
  return group;
}
