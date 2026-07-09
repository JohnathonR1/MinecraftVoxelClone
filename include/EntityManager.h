// =============================================================================
// EntityManager.h
// =============================================================================
// Purpose: Manages all entities in the world — update lifecycle, rendering,
//          and world interaction queries.
//
// This is a minimal, non-invasive entity management layer. It provides:
//   1. Storage for all active entities (std::vector)
//   2. Per-frame update loop (updateEntities)
//   3. Per-frame render loop (renderEntities)
//   4. Read-only world queries for entity physics/collision
//
// Integration with the main loop:
//   - updateEntities() is called AFTER player update + world streaming
//   - renderEntities() is called AFTER world chunk rendering, BEFORE UI
//
// Why this class exists:
//   - Centralizes entity lifecycle in one place
//   - Keeps entity logic separate from world/chunk/block systems
//   - Provides a clean hook for future mob AI, spawning, and physics
//   - Does NOT modify any existing gameplay systems
//
// How it communicates with other systems:
//   - World: read-only block queries via isBlockSolidAt()
//   - Renderer: (future) renders entity meshes via render()
//   - Camera: (future) for entity culling
// =============================================================================

#pragma once

#include "Entity.h"

#include <glm/glm.hpp>

#include <vector>
#include <memory>

// Forward declarations
class World;
class Renderer;

/**
 * @class EntityManager
 * @brief Manages all entities in the voxel world.
 *
 * Provides storage, per-frame update, and per-frame render for entities.
 * Currently inert — no mobs, no AI, no spawning.
 */
class EntityManager
{
public:
    /**
     * @brief Construct a new EntityManager.
     *
     * @param world    Reference to the World for read-only block queries.
     * @param renderer Pointer to the Renderer for entity rendering (can be null).
     */
    EntityManager(World& world, Renderer* renderer = nullptr);

    /**
     * @brief Destroy the EntityManager and all entities.
     */
    ~EntityManager() = default;

    // Delete copy semantics (manages unique entity pointers)
    EntityManager(const EntityManager&) = delete;
    EntityManager& operator=(const EntityManager&) = delete;

    // Allow move semantics
    EntityManager(EntityManager&&) = default;
    EntityManager& operator=(EntityManager&&) = default;

    // =========================================================================
    // Entity Lifecycle
    // =========================================================================

    /**
     * @brief Add an entity to the manager.
     *
     * Takes ownership of the entity via unique_ptr.
     *
     * @param entity Pointer to the entity to add.
     */
    void addEntity(std::unique_ptr<Entity> entity);

    /**
     * @brief Remove all entities from the manager.
     */
    void clear();

    /**
     * @brief Get the number of entities currently managed.
     *
     * @return size_t Entity count.
     */
    size_t getEntityCount() const { return m_entities.size(); }

    // =========================================================================
    // Per-Frame Update
    // =========================================================================

    /**
     * @brief Set the player position for entity update context.
     *
     * Called by main.cpp each frame after player update.
     * Stored and passed to all entities via EntityUpdateContext during
     * updateEntities(). EntityManager does NOT interpret this value —
     * it is purely a passthrough.
     *
     * @param pos Player's feet position.
     */
    void setPlayerPosition(const glm::vec3& pos) { m_playerPosition = pos; }

    /**
     * @brief Set the optional per-frame player damage accumulator.
     *
     * EntityManager only passes this pointer through EntityUpdateContext.
     * It does not interpret damage or modify player health.
     *
     * @param accumulator Pointer to a caller-owned per-frame damage total.
     */
    void setPlayerDamageAccumulator(float* accumulator) { m_playerDamageAccumulator = accumulator; }

    /**
     * @brief Update all entities for one frame.
     *
     * Builds an EntityUpdateContext with player position and world reference,
     * then passes it to every entity's update().
     *
     * Must be called AFTER player update and world streaming,
     * but BEFORE rendering.
     *
     * @param deltaTime Time elapsed since the last frame in seconds.
     */
    void updateEntities(float deltaTime);

    /**
     * @brief Render all entities.
     *
     * Calls Entity::render() for each entity.
     * Currently inert — no entity meshes are implemented.
     *
     * Must be called AFTER world chunk rendering, but BEFORE UI rendering.
     */
    void renderEntities();

private:
    // =========================================================================
    // Dependencies (non-owning reference)
    // =========================================================================

    World& m_world;  ///< Read-only world access for block queries
    Renderer* m_renderer;  ///< Pointer to the Renderer for entity rendering

    // =========================================================================
    // Update Context Data
    // =========================================================================

    glm::vec3 m_playerPosition = glm::vec3(0.0f);  ///< Player position (set by main.cpp each frame)
    float* m_playerDamageAccumulator = nullptr;  ///< Optional per-frame damage sink (owned by caller)

    // =========================================================================
    // Entity Storage
    // =========================================================================

    /**
     * @brief All active entities, stored as unique_ptr for polymorphic support.
     *
     * Entities are stored in insertion order. Update and render loops
     * iterate this vector sequentially.
     */
    std::vector<std::unique_ptr<Entity>> m_entities;
};
