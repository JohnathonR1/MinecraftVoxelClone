// =============================================================================
// HostileMob.cpp
// =============================================================================
// Purpose: Implementation of the minimal hostile mob — detection + pursuit.
//
// This is a V1 validation entity. It does NOT include combat, damage,
// pathfinding, spawning, or any gameplay systems.
//
// Behavior:
//   - Idle: stand still when player is outside detection radius
//   - Chase: move toward player on XZ plane, ground-snap to terrain
// =============================================================================

#include "HostileMob.h"
#include "World.h"
#include "WorldConfig.h"

#include <glm/glm.hpp>

// =============================================================================
// Constructor
// =============================================================================

HostileMob::HostileMob(const glm::vec3& position,
                       float detectionRadius,
                       float chaseSpeed)
    : Entity(EntityType::HostileMob, position, glm::vec3(0.4f, 0.4f, 0.4f))
    , m_detectionRadius(detectionRadius)
    , m_chaseSpeed(chaseSpeed)
    , m_isChasing(false)
{
}

// =============================================================================
// Update — Idle / Chase State Machine
// =============================================================================

void HostileMob::update(float deltaTime, const EntityUpdateContext& ctx)
{
    // Compute horizontal distance to player (ignore Y for detection)
    glm::vec3 toPlayer = ctx.playerPosition - m_position;
    float distSq = toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z;
    float radiusSq = m_detectionRadius * m_detectionRadius;

    if (distSq <= radiusSq)
    {
        // === CHASE STATE ===
        m_isChasing = true;

        // Move toward player on XZ plane only (no vertical pursuit)
        glm::vec3 direction = glm::normalize(glm::vec3(toPlayer.x, 0.0f, toPlayer.z));
        glm::vec3 newPos = m_position + direction * m_chaseSpeed * deltaTime;

        // =====================================================================
        // AABB Footprint Collision Check
        // =====================================================================
        // Before applying movement, check if the mob's body volume at the new
        // position would overlap any solid block. If so, cancel movement.
        //
        // The mob is a cube with halfExtents (0.4, 0.4, 0.4) — 0.8 units wide.
        // We check two Y levels:
        //   - feetY  = floor(m_position.y)       — block at the mob's feet
        //   - midY   = floor(m_position.y + 0.4)  — block at mid-body
        //
        // The ground block is at m_position.y - 1, which is NEVER queried.
        // This ensures the mob can stand on solid ground without being blocked.
        //
        // At each Y level, we iterate the XZ footprint of the mob's AABB
        // (minBX..maxBX, minBZ..maxBZ) and check isBlockSolidAt().
        // If ANY block in the footprint is solid, movement is cancelled.
        // =====================================================================
        bool blocked = false;
        if (ctx.world)
        {
            int minBX = static_cast<int>(std::floor(newPos.x - m_halfExtents.x));
            int maxBX = static_cast<int>(std::floor(newPos.x + m_halfExtents.x));
            int minBZ = static_cast<int>(std::floor(newPos.z - m_halfExtents.z));
            int maxBZ = static_cast<int>(std::floor(newPos.z + m_halfExtents.z));

            // Use current grounded Y for collision samples (never query below feet)
            int feetY = static_cast<int>(std::floor(m_position.y));
            int midY  = static_cast<int>(std::floor(m_position.y + m_halfExtents.y));

            for (int by : {feetY, midY})
            {
                for (int bx = minBX; bx <= maxBX && !blocked; ++bx)
                {
                    for (int bz = minBZ; bz <= maxBZ && !blocked; ++bz)
                    {
                        if (ctx.world->isBlockSolidAt(bx, by, bz))
                        {
                            blocked = true;
                        }
                    }
                }
            }
        }

        if (!blocked)
        {
            m_position.x = newPos.x;
            m_position.z = newPos.z;
        }
        // If blocked, XZ movement is cancelled. Y is still updated below.

        // Ground-snap: keep feet on terrain surface (runs regardless of
        // whether XZ movement was blocked — mob stays grounded).
        if (ctx.world)
        {
            int bx = static_cast<int>(std::floor(m_position.x));
            int bz = static_cast<int>(std::floor(m_position.z));
            int surfaceY = ctx.world->getHighestSolidBlockAt(bx, bz);
            if (surfaceY > MIN_WORLD_Y - 1)
            {
                m_position.y = static_cast<float>(surfaceY);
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
