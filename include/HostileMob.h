// =============================================================================
// HostileMob.h
// =============================================================================
// Purpose: Minimal hostile mob — detection + pursuit only.
//
// This is a V1 validation entity. It exists solely to verify that:
//   1. Entities can detect the player via EntityUpdateContext
//   2. Entities can move toward the player
//   3. Entity architecture supports this without coupling violations
//
// Capabilities:
//   - Idle: stand still when player is outside detection radius
//   - Chase: move toward player on XZ plane when player enters radius
//   - Ground-snap: follow terrain surface via world queries
//
// NOT included (by design):
//   - Full combat, health, attacks
//   - Pathfinding, obstacle avoidance, navmesh
//   - Spawning, despawning, day/night logic
//   - Animations, sounds, loot
// =============================================================================

#pragma once

#include "Entity.h"

/**
 * @class HostileMob
 * @brief Minimal hostile mob — detection + pursuit only.
 *
 * Reads player position from EntityUpdateContext (passed by EntityManager).
 * Does NOT couple to PlayerController, Camera, Renderer, or any gameplay system.
 */
class HostileMob : public Entity
{
public:
    /**
     * @brief Construct a new HostileMob.
     *
     * @param position Initial world position (feet on surface).
     * @param detectionRadius Distance at which mob detects the player.
     * @param chaseSpeed Movement speed when chasing (units/sec).
     */
    HostileMob(const glm::vec3& position,
               float detectionRadius = 10.0f,
               float chaseSpeed = 3.0f);

    /**
     * @brief Update each frame — idle or chase based on player distance.
     *
     * Reads ctx.playerPosition for detection + chase direction.
     * Reads ctx.world for ground-snapping.
     *
     * @param deltaTime Time elapsed since last frame.
     * @param ctx       Read-only update context with player position + world.
     */
    void update(float deltaTime, const EntityUpdateContext& ctx) override;

    /**
     * @brief Check whether the mob is close enough to the player to count as contact.
     *
     * This is a V1.2 "would attack" signal only. It does not apply damage.
     *
     * @return true if the mob is currently in contact range.
     */
    bool isInContactRange() const { return m_inContactRange; }

    /**
     * @brief Get the render position (same as entity position — feet on surface).
     *
     * @return glm::vec3 Render position.
     */
    glm::vec3 getRenderPosition() const;

private:
    float m_detectionRadius;  ///< Player detection range in blocks
    float m_chaseSpeed;       ///< Movement speed when chasing (units/sec)
    float m_contactDamage;    ///< Damage requested when contact cooldown is ready
    float m_damageCooldown;   ///< Seconds between contact damage requests
    float m_damageCooldownRemaining;  ///< Time until contact damage can be requested again
    float m_timeBeyondDespawnDistance; ///< Continuous seconds spent farther than the despawn distance
    bool  m_isChasing;        ///< Current state: idle (false) or chase (true)
    bool  m_inContactRange;   ///< True when close enough to the player to "would attack"
    int   m_preferredSidestepSign;  ///< Preferred sidestep direction: +1 = right, -1 = left
    float m_sidestepCommitTimer;    ///< Time remaining to prefer the last successful sidestep
    glm::vec3 m_committedSidestepDirection;  ///< Fixed world-space sidestep direction while committed
    float m_directChaseClearTimer;  ///< Time the direct path has remained valid during sidestep
};
