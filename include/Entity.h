// =============================================================================
// Entity.h
// =============================================================================
// Purpose: Minimal base structure for future entity/mob system.
//
// This file provides the Entity base class that will be extended by
// passive mobs (cows, pigs) and hostile mobs (zombies) in later phases.
//
// Current state: SKELETON ONLY.
//   - Position and velocity tracking
//   - update() stub for per-frame physics/AI
//   - render() stub for future rendering integration
//
// Why this class exists:
//   - Provides a structural hook so future mob code doesn't need to
//     refactor the entire engine
//   - Ensures entity position/velocity is managed consistently
//   - Keeps entity logic separate from world/chunk/block systems
//
// How it communicates with other systems:
//   - World: queries block types for collision and spawning
//   - GameController: manages entity lifecycle and updates
//   - Renderer: (future) renders entity meshes
// =============================================================================

#pragma once

#include <glm/glm.hpp>

// Forward declarations
class World;

// =============================================================================
// EntityUpdateContext — Read-only context passed to all entities each frame.
// =============================================================================
// EntityManager builds this struct once per frame and passes it to every
// entity's update(). This keeps EntityManager generic (no entity-type
// knowledge) while giving entities the read-only data they need.
//
// Fields:
//   playerPosition — Player's feet position (for detection, pursuit, etc.)
//   world          — Non-owning pointer to World (for read-only block queries)
// =============================================================================
struct EntityUpdateContext
{
    glm::vec3 playerPosition          = glm::vec3(0.0f);
    World*    world                   = nullptr;
    float*    playerDamageAccumulator = nullptr;
};

/**
 * @enum EntityType
 * @brief Identifies the type of an entity.
 *
 * Currently only a placeholder. Will be extended with
 * PASSIVE_COW, PASSIVE_PIG, HOSTILE_ZOMBIE, etc.
 */
enum class EntityType : uint8_t
{
    None       = 0,  ///< Placeholder — no entity type
    TestMob    = 1,  ///< Simple test mob for entity system validation
    HostileMob = 2   ///< Hostile mob — detection + pursuit (V1)
};

/**
 * @class Entity
 * @brief Base class for all entities in the voxel world.
 *
 * Provides position, velocity, and stub methods for update/render.
 * This is a structural foundation — no mob behavior is implemented yet.
 *
 * === COORDINATE CONVENTION (CRITICAL — SINGLE INVARIANT) ===
 * Entity::m_position ALWAYS represents the FEET position (bottom center
 * of the entity, ground contact point). This is the single source of truth
 * for ALL systems:
 *
 *   - World queries: position.y = feet Y for ground snapping
 *   - Rendering: the unit cube's bottom is at position.y (NO offset)
 *   - Future physics/collision: position.y = ground contact point
 *
 * World contract: getHighestSolidBlockAt() returns SURFACE Y (block base + 1).
 * Renderer contract: translate(position) places cube bottom at position.y.
 *
 * NO offsets, NO center-based conversions, NO Y corrections anywhere.
 * The entity position IS the render position.
 */
class Entity
{
public:
    /**
     * @brief Construct a new Entity.
     *
     * @param type         The type of this entity.
     * @param position     Initial world position (FEET position — bottom center).
     * @param halfExtents  AABB half-extents for collision (default: 0.3, 0.9, 0.3).
     */
    Entity(EntityType type = EntityType::None,
           const glm::vec3& position = glm::vec3(0.0f),
           const glm::vec3& halfExtents = glm::vec3(0.3f, 0.9f, 0.3f))
        : m_type(type)
        , m_position(position)
        , m_velocity(0.0f)
        , m_halfExtents(halfExtents)
    {
    }

    /// Virtual destructor for polymorphic cleanup
    virtual ~Entity() = default;

    // Allow copy and move
    Entity(const Entity&) = default;
    Entity& operator=(const Entity&) = default;
    Entity(Entity&&) = default;
    Entity& operator=(Entity&&) = default;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /**
     * @brief Update this entity for one frame.
     *
     * Override in derived classes for AI, physics, etc.
     * Receives a read-only EntityUpdateContext with player position and world.
     *
     * @param deltaTime Time elapsed since the last frame in seconds.
     * @param ctx       Read-only context (player position, world pointer).
     */
    virtual void update(float /*deltaTime*/, const EntityUpdateContext& /*ctx*/)
    {
        // No-op: entity system not yet implemented
    }

    /**
     * @brief Render this entity.
     *
     * Stub — will be implemented when entity meshes are added.
     */
    virtual void render()
    {
        // No-op: entity rendering not yet implemented
    }

    /**
     * @brief Get the render position for this entity.
     *
     * Default returns m_position (feet on surface).
     * Override if a derived class needs a different render position.
     *
     * @return glm::vec3 Render position.
     */
    virtual glm::vec3 getRenderPosition() const
    {
        return m_position;
    }

    // =========================================================================
    // Getters / Setters
    // =========================================================================

    EntityType getType() const { return m_type; }
    const glm::vec3& getPosition() const { return m_position; }
    const glm::vec3& getVelocity() const { return m_velocity; }

    void setPosition(const glm::vec3& pos) { m_position = pos; }
    void setVelocity(const glm::vec3& vel) { m_velocity = vel; }

    /**
     * @brief Check whether this entity is allowed to despawn automatically.
     *
     * Entities are protected from automatic despawning by default. Entity
     * subclasses that support despawning must enable it explicitly.
     */
    bool canDespawn() const { return m_canDespawn; }

    /**
     * @brief Enable or disable automatic despawning for this entity.
     *
     * Future gameplay systems can disable despawning without changing the
     * entity manager's generic removal logic.
     */
    void setCanDespawn(bool value) { m_canDespawn = value; }

    /**
     * @brief Check whether this entity has asked its owner to remove it.
     */
    bool isRemovalRequested() const { return m_removalRequested; }

    /**
     * @brief Ask EntityManager to remove this entity after updates finish.
     *
     * This only marks the entity. EntityManager performs the actual deletion
     * later so the entity update loop is not invalidated.
     */
    void requestRemoval() { m_removalRequested = true; }

    /**
     * @brief Set the world reference for this entity.
     *
     * Entities need access to the World for ground-snapping queries
     * (getHighestSolidBlockAt) and future collision detection.
     * The world pointer is set externally by the EntityManager after
     * construction — entities do NOT own the World.
     *
     * @param world Pointer to the World (non-owning, can be null).
     */
    void setWorld(World* world) { m_world = world; }

protected:
    EntityType m_type;         ///< Type identifier for this entity
    glm::vec3  m_position;     ///< World-space position (feet center)
    glm::vec3  m_velocity;     ///< Current velocity in units/sec
    glm::vec3  m_halfExtents;  ///< AABB half-extents for collision (x, y, z)
    World*     m_world;        ///< Non-owning pointer to the World (can be null)
    bool       m_canDespawn = false;       ///< Whether automatic despawning is allowed
    bool       m_removalRequested = false; ///< Whether EntityManager should remove this entity
};
