// =============================================================================
// HostileMob.cpp
// =============================================================================
// Purpose: Implementation of the minimal hostile mob — detection + pursuit.
//
// This is a V1 validation entity. It includes a minimal contact damage request
// stub, but does NOT include full combat, health, pathfinding, or spawning.
//
// Behavior:
//   - Idle: stand still when player is outside detection radius
//   - Chase: move toward player on XZ plane, ground-snap to terrain
// =============================================================================

#include "HostileMob.h"
#include "World.h"
#include "WorldConfig.h"

#include <glm/glm.hpp>

#include <iostream>

namespace
{
constexpr float HOSTILE_DESPAWN_DISTANCE = 64.0f;
constexpr float HOSTILE_DESPAWN_DISTANCE_SQ =
    HOSTILE_DESPAWN_DISTANCE * HOSTILE_DESPAWN_DISTANCE;
constexpr float HOSTILE_DESPAWN_DELAY_SECONDS = 10.0f;
}

// =============================================================================
// Collision Helpers
// =============================================================================

static bool hostileMobBodyIsClear(const World& world,
                                  const glm::vec3& feetPosition,
                                  const glm::vec3& halfExtents)
{
    constexpr float BODY_HEIGHT = 1.0f;
    constexpr float AABB_MAX_EPSILON = 0.0001f;

    int minBX = static_cast<int>(std::floor(feetPosition.x - halfExtents.x));
    int maxBX = static_cast<int>(std::floor(feetPosition.x + halfExtents.x - AABB_MAX_EPSILON));
    int minBZ = static_cast<int>(std::floor(feetPosition.z - halfExtents.z));
    int maxBZ = static_cast<int>(std::floor(feetPosition.z + halfExtents.z - AABB_MAX_EPSILON));
    int minBY = static_cast<int>(std::floor(feetPosition.y));
    int maxBY = static_cast<int>(std::floor(feetPosition.y + BODY_HEIGHT - AABB_MAX_EPSILON));

    for (int by = minBY; by <= maxBY; ++by)
    {
        for (int bx = minBX; bx <= maxBX; ++bx)
        {
            for (int bz = minBZ; bz <= maxBZ; ++bz)
            {
                if (world.isBlockSolidAt(bx, by, bz))
                {
                    return false;
                }
            }
        }
    }

    return true;
}

// =============================================================================
// Constructor
// =============================================================================

HostileMob::HostileMob(const glm::vec3& position,
                       float detectionRadius,
                       float chaseSpeed)
    : Entity(EntityType::HostileMob, position, glm::vec3(0.5f, 0.5f, 0.5f))
    , m_detectionRadius(detectionRadius)
    , m_chaseSpeed(chaseSpeed)
    , m_contactDamage(1.0f)
    , m_damageCooldown(1.0f)
    , m_damageCooldownRemaining(0.0f)
    , m_timeBeyondDespawnDistance(0.0f)
    , m_isChasing(false)
    , m_inContactRange(false)
{
    // Ordinary hostile mobs participate in automatic despawning by default.
    setCanDespawn(true);
}

// =============================================================================
// Update — Idle / Chase State Machine
// =============================================================================

void HostileMob::update(float deltaTime, const EntityUpdateContext& ctx)
{
    constexpr float CONTACT_RANGE = 0.8f;
    constexpr float CONTACT_RANGE_SQ = CONTACT_RANGE * CONTACT_RANGE;

    // Compute horizontal distance to player (ignore Y for detection)
    glm::vec3 toPlayer = ctx.playerPosition - m_position;
    float distSq = toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z;
    float radiusSq = m_detectionRadius * m_detectionRadius;
    m_inContactRange = distSq <= CONTACT_RANGE_SQ;

    // Despawn only after the mob has remained beyond the horizontal distance
    // for one continuous interval. Coming back within range immediately resets
    // the timer, so several shorter trips away do not add together.
    if (canDespawn() && distSq > HOSTILE_DESPAWN_DISTANCE_SQ)
    {
        m_timeBeyondDespawnDistance += deltaTime;

        if (m_timeBeyondDespawnDistance >= HOSTILE_DESPAWN_DELAY_SECONDS)
        {
            requestRemoval();
            std::cout << "[HostileMob] Despawn requested after 10 seconds beyond 64 blocks."
                      << std::endl;
            return;
        }
    }
    else
    {
        m_timeBeyondDespawnDistance = 0.0f;
    }

    if (m_damageCooldownRemaining > 0.0f)
    {
        m_damageCooldownRemaining -= deltaTime;
        if (m_damageCooldownRemaining < 0.0f)
        {
            m_damageCooldownRemaining = 0.0f;
        }
    }

    if (m_inContactRange &&
        m_damageCooldownRemaining <= 0.0f &&
        ctx.playerDamageAccumulator != nullptr)
    {
        *ctx.playerDamageAccumulator += m_contactDamage;
        m_damageCooldownRemaining = m_damageCooldown;
    }

    if (distSq <= radiusSq)
    {
        // === CHASE STATE ===
        m_isChasing = true;

        if (!m_inContactRange)
        {
            // Move toward player on XZ plane only (no vertical pursuit).
            // The distance check above prevents normalizing a zero-length or
            // near-zero vector when the mob reaches contact range.
            glm::vec3 direction = glm::normalize(glm::vec3(toPlayer.x, 0.0f, toPlayer.z));
            glm::vec3 xzCandidate = m_position + direction * m_chaseSpeed * deltaTime;

            if (ctx.world)
            {
                int candidateBlockX = static_cast<int>(std::floor(xzCandidate.x));
                int candidateBlockZ = static_cast<int>(std::floor(xzCandidate.z));
                int candidateSurfaceY = ctx.world->getHighestSolidBlockAt(candidateBlockX, candidateBlockZ);

                if (candidateSurfaceY > MIN_WORLD_Y - 1 &&
                    static_cast<float>(candidateSurfaceY) <= m_position.y)
                {
                    glm::vec3 candidateFeetPosition(
                        xzCandidate.x,
                        static_cast<float>(candidateSurfaceY),
                        xzCandidate.z);

                    if (hostileMobBodyIsClear(*ctx.world, candidateFeetPosition, m_halfExtents))
                    {
                        m_position = candidateFeetPosition;
                    }
                }
            }
        }
    }
    else
    {
        // === IDLE STATE ===
        m_isChasing = false;
        // No movement — stand still
    }
}

// =============================================================================
// Render Position
// =============================================================================

glm::vec3 HostileMob::getRenderPosition() const
{
    // Entity position = FEET on world surface (SINGLE invariant).
    // The ghost block VAO is a unit cube from (0,0,0) to (1,1,1).
    // translate(position) places the cube's bottom at position.y.
    // Since position.y = surface height, the cube's bottom sits
    // exactly on the walkable surface. NO offset is applied.
    return m_position;
}
