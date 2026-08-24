#include "ecs.h"
#include "logger.h"

void ECS::warnUnsafeReferenceAccess() {
  static std::once_flag warningFlag;
  std::call_once(warningFlag, [] { logger(WARN, "ECS::getComponentRef() returns an unguarded reference and is unsafe if the ECS is mutated concurrently. Do not add or remove components or destroy entities while using the reference."); });
}

bool ECS::isAliveUnlocked(Entity entity) const { return entityManager.isAlive(entity); }

Entity ECS::createEntity() {
  Entity entity;
  std::vector<std::function<void(Entity)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    // Copy callbacks before mutating the manager. std::function copies may
    // allocate, and a failed copy must not leave behind an entity the caller
    // never received.
    callbacks = createdEvents;
    entity = entityManager.create();
  }
  for (auto &callback : callbacks)
    callback(entity);
  return entity;
}

void ECS::createEntities(size_t count) {
  if (count == 0)
    return;

  std::vector<Entity> created;
  std::vector<std::function<void(Entity)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    entityManager.reserveAdditional(count);
    callbacks = createdEvents;
    if (!callbacks.empty())
      created.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      const Entity entity = entityManager.create();
      if (!callbacks.empty())
        created.push_back(entity);
    }
  }
  for (Entity entity : created)
    for (auto &callback : callbacks)
      callback(entity);
}

std::optional<Entity> ECS::findEntity(uint32_t id) const {
  std::lock_guard<std::mutex> lock(mutex);
  return entityManager.find(id);
}

std::optional<Entity> ECS::findEntityByName(std::string_view name) const {
  std::lock_guard<std::mutex> lock(mutex);
  const ComponentPool<Name> &names = componentStorage<Name>();
  for (Entity entity : names.entities()) {
    const Name *component = names.get(entity);
    if (component && component->value == name)
      return entity;
  }
  return std::nullopt;
}

std::vector<Entity> ECS::getEntities() const {
  std::lock_guard<std::mutex> lock(mutex);
  return entityManager.entities();
}

bool ECS::wouldCreateParentCycleUnlocked(Entity child, Entity parent) const {
  Entity current = parent;
  for (size_t depth = 0; depth <= entityManager.entities().size(); ++depth) {
    if (current == child)
      return true;
    const Parent *relationship = componentStorage<Parent>().get(current);
    if (!relationship || !isAliveUnlocked(relationship->entity))
      return false;
    current = relationship->entity;
  }
  return true;
}

std::optional<glm::vec3> ECS::worldPositionUnlocked(Entity entity) const {
  if (!isAliveUnlocked(entity))
    return std::nullopt;
  const Position *local = componentStorage<Position>().get(entity);
  if (!local)
    return std::nullopt;

  glm::vec3 world = local->position;
  Entity current = entity;
  for (size_t depth = 0; depth < entityManager.entities().size(); ++depth) {
    const Parent *relationship = componentStorage<Parent>().get(current);
    if (!relationship || !isAliveUnlocked(relationship->entity))
      return world;
    current = relationship->entity;
    if (const Position *position = componentStorage<Position>().get(current))
      world += position->position;
  }
  return std::nullopt;
}

std::optional<Entity> ECS::getParent(Entity entity) const {
  std::lock_guard<std::mutex> lock(mutex);
  if (!isAliveUnlocked(entity))
    return std::nullopt;
  const Parent *relationship = componentStorage<Parent>().get(entity);
  if (!relationship || !isAliveUnlocked(relationship->entity))
    return std::nullopt;
  return relationship->entity;
}

bool ECS::setParent(Entity child, Entity parent) {
  std::vector<std::function<void(Entity, std::type_index)>> callbacks;
  bool added = false;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!isAliveUnlocked(child) || !isAliveUnlocked(parent) || child == parent ||
        wouldCreateParentCycleUnlocked(child, parent))
      return false;

    Parent *relationship = componentStorage<Parent>().get(child);
    if (relationship && relationship->entity == parent)
      return true;

    const std::optional<glm::vec3> childWorld = worldPositionUnlocked(child);
    const std::optional<glm::vec3> parentWorld = worldPositionUnlocked(parent);
    if (relationship) {
      relationship->entity = parent;
    } else {
      callbacks = addedEvents;
      if (!componentStorage<Parent>().add(child, Parent{parent}))
        return false;
      try {
        notifyGroups(child, typeid(Parent));
      } catch (...) {
        componentStorage<Parent>().remove(child);
        notifyGroups(child, typeid(Parent));
        throw;
      }
      added = true;
    }

    if (childWorld) {
      if (Position *position = componentStorage<Position>().get(child))
        position->position = *childWorld - parentWorld.value_or(glm::vec3(0.0f));
    }
  }
  if (added)
    for (auto &callback : callbacks)
      callback(child, typeid(Parent));
  return true;
}

bool ECS::clearParent(Entity child) {
  std::vector<std::function<void(Entity, std::type_index)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!isAliveUnlocked(child) ||
        !componentStorage<Parent>().contains(child))
      return false;
    callbacks = removedEvents;
    const std::optional<glm::vec3> world = worldPositionUnlocked(child);
    componentStorage<Parent>().remove(child);
    notifyGroups(child, typeid(Parent));
    if (world) {
      if (Position *position = componentStorage<Position>().get(child))
        position->position = *world;
    }
  }
  for (auto &callback : callbacks)
    callback(child, typeid(Parent));
  return true;
}

std::optional<glm::vec3> ECS::getWorldPosition(Entity entity) const {
  std::lock_guard<std::mutex> lock(mutex);
  return worldPositionUnlocked(entity);
}

void ECS::destroyEntity(Entity entity) {
  std::vector<std::function<void(Entity)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!isAliveUnlocked(entity))
      return;
    // Preserve the entity if copying a callback throws.
    callbacks = destroyedEvents;
    destroyEntityUnlocked(entity);
    compactMemoryIfNeededUnlocked();
  }
  for (auto &callback : callbacks)
    callback(entity);
}

bool ECS::destroyEntityUnlocked(Entity entity) {
  if (!isAliveUnlocked(entity))
    return false;

  std::vector<std::pair<Entity, std::optional<glm::vec3>>> children;
  const ComponentPool<Parent> &parents = componentStorage<Parent>();
  for (Entity child : parents.entities()) {
    const Parent *relationship = parents.get(child);
    if (relationship && relationship->entity == entity)
      children.emplace_back(child, worldPositionUnlocked(child));
  }

  // EntityManager::destroy may allocate while queueing the reusable ID. Let
  // that happen before removing components so allocation failure leaves the
  // entity completely unchanged.
  if (!entityManager.destroy(entity))
    return false;

  for (const auto &[child, world] : children) {
    componentStorage<Parent>().remove(child);
    notifyGroups(child, typeid(Parent));
    if (world) {
      if (Position *position = componentStorage<Position>().get(child))
        position->position = *world;
    }
  }

  auto removeFromPool = [&](auto &pool) {
    if constexpr (requires { pool.remove(entity); }) {
      pool.remove(entity);
    }
  };
  std::apply([&](auto &...pool) { (removeFromPool(pool), ...); }, componentPools);
  notifyGroups(entity);

  ++removalsSinceCompaction;
  return true;
}

void ECS::destroyLater(Entity entity) {
  std::lock_guard<std::mutex> lock(mutex);
  // Duplicate entries are harmless: destroyEntityUnlocked validates the full
  // entity generation. Keeping enqueue O(1) avoids quadratic frame time when
  // many distinct entities are scheduled for destruction.
  if (isAliveUnlocked(entity))
    pendingDestroy.push_back(entity);
}

void ECS::flush() {
  std::vector<Entity> destroyed;
  std::vector<std::function<void(Entity)>> callbacks;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (pendingDestroy.empty())
      return;
    destroyed.reserve(pendingDestroy.size());
    // Do this before processing the queue so an allocation failure cannot
    // destroy entities without delivering the registered notifications.
    callbacks = destroyedEvents;
    for (Entity entity : pendingDestroy) {
      if (destroyEntityUnlocked(entity))
        destroyed.push_back(entity);
    }
    pendingDestroy.clear();
    compactMemoryIfNeededUnlocked();
  }
  for (Entity entity : destroyed)
    for (auto &callback : callbacks)
      callback(entity);
}

void ECS::compactMemoryIfNeededUnlocked() {
  constexpr size_t minimumRemovals = 1024;
  if (removalsSinceCompaction < minimumRemovals)
    return;

  const size_t entityCount = entityManager.entities().size();
  const size_t entityCapacity = entityManager.entities().capacity();
  const size_t unusedCapacity = entityCapacity - entityCount;
  // Compact only after a large amount of churn and when at least a quarter of
  // entity storage is unused. This avoids turning normal deletion into a
  // repeated allocation/copy cycle while still reclaiming meaningful blocks.
  if (entityCount == 0 || unusedCapacity >= entityCapacity / 4)
    try {
      compactMemoryUnlocked();
    } catch (const std::bad_alloc &) {
      // Compaction is optional housekeeping. A failed shrink must not turn a
      // successful entity destruction into an exception or cause an
      // allocation attempt on every subsequent removal.
      removalsSinceCompaction = 0;
    }
}

void ECS::compactMemoryUnlocked() {
  auto shrinkPool = [](auto &pool) {
    if constexpr (requires { pool.shrinkToFit(); })
      pool.shrinkToFit();
  };
  std::apply([&](auto &...pool) { (shrinkPool(pool), ...); }, componentPools);
  entityManager.shrinkToFit();

  if (pendingDestroy.empty())
    std::vector<Entity>().swap(pendingDestroy);
  else
    pendingDestroy.shrink_to_fit();

  for (auto it = groupUpdates.begin(); it != groupUpdates.end();) {
    if (!it->active()) {
      it = groupUpdates.erase(it);
      continue;
    }
    it->compact();
    ++it;
  }
  groupUpdates.shrink_to_fit();
  createdEvents.shrink_to_fit();
  destroyedEvents.shrink_to_fit();
  addedEvents.shrink_to_fit();
  removedEvents.shrink_to_fit();
  removalsSinceCompaction = 0;
}

bool ECS::isAlive(Entity entity) const {
  std::lock_guard<std::mutex> lock(mutex);
  return isAliveUnlocked(entity);
}

void ECS::notifyGroups(Entity entity) {
  for (auto it = groupUpdates.begin(); it != groupUpdates.end();) {
    if (!it->active()) {
      it = groupUpdates.erase(it);
      continue;
    }
    it->update(entity);
    ++it;
  }
}

void ECS::notifyGroups(Entity entity, std::type_index type) {
  for (auto it = groupUpdates.begin(); it != groupUpdates.end();) {
    if (!it->active()) {
      it = groupUpdates.erase(it);
      continue;
    }
    if (it->types.contains(type))
      it->update(entity);
    ++it;
  }
}

void ECS::onEntityCreated(std::function<void(Entity)> callback) {
  if (!callback)
    return;
  std::lock_guard<std::mutex> lock(mutex);
  createdEvents.push_back(std::move(callback));
}

void ECS::onEntityDestroyed(std::function<void(Entity)> callback) {
  if (!callback)
    return;
  std::lock_guard<std::mutex> lock(mutex);
  destroyedEvents.push_back(std::move(callback));
}

void ECS::onComponentAdded(std::function<void(Entity, std::type_index)> callback) {
  if (!callback)
    return;
  std::lock_guard<std::mutex> lock(mutex);
  addedEvents.push_back(std::move(callback));
}

void ECS::onComponentRemoved(std::function<void(Entity, std::type_index)> callback) {
  if (!callback)
    return;
  std::lock_guard<std::mutex> lock(mutex);
  removedEvents.push_back(std::move(callback));
}

ECS::Statistics ECS::statistics() const {
  std::lock_guard<std::mutex> lock(mutex);
  Statistics result;
  result.components.reserve(std::tuple_size_v<decltype(componentPools)> - 1);
  result.entityCount = entityManager.entities().size();
  result.pendingDestroyCount = pendingDestroy.size();
  result.estimatedUsedBytes = entityManager.estimatedUsedBytes() + pendingDestroy.size() * sizeof(Entity);
  result.estimatedReservedBytes = entityManager.estimatedReservedBytes() + pendingDestroy.capacity() * sizeof(Entity);
  for (const GroupUpdate &group : groupUpdates) {
    if (group.active())
      ++result.activeGroupCount;
  }
  auto addPool = [&]<typename T>(const char *name) {
    const auto &pool = componentStorage<T>();
    const size_t usedBytes = pool.estimatedUsedBytes();
    const size_t reservedBytes = pool.estimatedReservedBytes();
    result.componentCount += pool.size();
    result.estimatedUsedBytes += usedBytes;
    result.estimatedReservedBytes += reservedBytes;
    result.components.push_back({name, pool.size(), pool.capacity(), sizeof(T), usedBytes, reservedBytes});
  };
#define ECS_STAT_COMPONENT(Type) addPool.template operator()<Type>(#Type);
  ECS_COMPONENTS(ECS_STAT_COMPONENT)
#undef ECS_STAT_COMPONENT
  return result;
}

void ECS::forEachComponentName(Entity entity, const std::function<void(const std::string &)> &callback) const {
  std::vector<std::string> names;
  {
    std::lock_guard<std::mutex> lock(mutex);

#define ECS_REPORT_COMPONENT(Type)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
  if (componentStorage<Type>().has(entity))                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
    names.emplace_back(#Type);
    ECS_COMPONENTS(ECS_REPORT_COMPONENT)
#undef ECS_REPORT_COMPONENT
  }
  for (const std::string &name : names)
    callback(name);
}
