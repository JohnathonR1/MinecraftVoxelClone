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
#include <cmath>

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

static bool hostileMobTryCandidateMove(const World& world,
                                       const glm::vec3& currentFeetPosition,
                                       const glm::vec3& candidateXZPosition,
                                       const glm::vec3& halfExtents,
                                       glm::vec3& outFeetPosition)
{
    int candidateBlockX = static_cast<int>(std::floor(candidateXZPosition.x));
    int candidateBlockZ = static_cast<int>(std::floor(candidateXZPosition.z));
    int candidateSurfaceY = world.getHighestSolidBlockAt(candidateBlockX, candidateBlockZ);

    // Preserve the current terrain rule: never step upward yet.
    if (candidateSurfaceY <= MIN_WORLD_Y - 1 ||
        static_cast<float>(candidateSurfaceY) > currentFeetPosition.y)
    {
        return false;
    }

    glm::vec3 candidateFeetPosition(
        candidateXZPosition.x,
        static_cast<float>(candidateSurfaceY),
        candidateXZPosition.z);

    if (!hostileMobBodyIsClear(world, candidateFeetPosition, halfExtents))
    {
        return false;
    }

    outFeetPosition = candidateFeetPosition;
    return true;
}

static glm::vec3 hostileMobMakeSidestepDirection(const glm::vec3& direction, int sidestepSign)
{
    if (sidestepSign < 0)
    {
        return glm::vec3(-direction.z, 0.0f, direction.x);
    }

    return glm::vec3(direction.z, 0.0f, -direction.x);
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
    , m_preferredSidestepSign(1)
    , m_sidestepCommitTimer(0.0f)
    , m_committedSidestepDirection(0.0f)
    , m_directChaseClearTimer(0.0f)
{
    // Ordinary hostile mobs participate in automatic despawning by default.
    setCanDespawn(true);
}

// =============================================================================
// Update — Idle / Chase State Machine
// =============================================================================

void HostileMob::update(float deltaTime, const EntityUpdateContext& ctx)
{
    constexpr float SIDESTEP_COMMIT_DURATION = 0.18f;
    constexpr float DIRECT_CHASE_CLEAR_DURATION = 0.12f;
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

    if (m_sidestepCommitTimer > 0.0f)
    {
        m_sidestepCommitTimer -= deltaTime;
        if (m_sidestepCommitTimer < 0.0f)
        {
            m_sidestepCommitTimer = 0.0f;
        }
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
            if (ctx.world)
            {
                glm::vec2 flatToPlayer(toPlayer.x, toPlayer.z);
                float flatDistanceSq = flatToPlayer.x * flatToPlayer.x + flatToPlayer.y * flatToPlayer.y;
                if (flatDistanceSq > 0.000001f)
                {
                    float flatDistance = std::sqrt(flatDistanceSq);
                    glm::vec3 direction(flatToPlayer.x / flatDistance, 0.0f, flatToPlayer.y / flatDistance);
                    float moveDistance = m_chaseSpeed * deltaTime;

                    glm::vec3 candidateFeetPosition;
                    glm::vec3 directCandidate = m_position + direction * moveDistance;

                    auto clearSidestepCommit = [&]()
                    {
                        m_sidestepCommitTimer = 0.0f;
                        m_directChaseClearTimer = 0.0f;
                        m_committedSidestepDirection = glm::vec3(0.0f);
                    };

                    auto beginSidestepCommit = [&](int sidestepSign)
                    {
                        m_preferredSidestepSign = sidestepSign;
                        m_committedSidestepDirection = hostileMobMakeSidestepDirection(direction, sidestepSign);
                        m_sidestepCommitTimer = SIDESTEP_COMMIT_DURATION;
                        m_directChaseClearTimer = 0.0f;
                    };

                    auto trySidestepDirection = [&](int sidestepSign, bool startCommit) -> bool
                    {
                        glm::vec3 sidestepDirection = hostileMobMakeSidestepDirection(direction, sidestepSign);

                        glm::vec3 sidestepCandidate = m_position + sidestepDirection * moveDistance;
                        if (hostileMobTryCandidateMove(*ctx.world, m_position, sidestepCandidate, m_halfExtents, candidateFeetPosition))
                        {
                            m_position = candidateFeetPosition;
                            if (startCommit)
                            {
                                beginSidestepCommit(sidestepSign);
                            }
                            return true;
                        }

                        return false;
                    };

                    if (m_sidestepCommitTimer > 0.0f)
                    {
                        if (hostileMobTryCandidateMove(*ctx.world, m_position, directCandidate, m_halfExtents, candidateFeetPosition))
                        {
                            m_directChaseClearTimer += deltaTime;
                            if (m_directChaseClearTimer >= DIRECT_CHASE_CLEAR_DURATION)
                            {
                                m_position = candidateFeetPosition;
                                clearSidestepCommit();
                            }
                            else if (m_committedSidestepDirection != glm::vec3(0.0f))
                            {
                                glm::vec3 committedSidestepDirection = m_committedSidestepDirection;
                                glm::vec3 committedCandidate = m_position + committedSidestepDirection * moveDistance;
                                if (hostileMobTryCandidateMove(*ctx.world, m_position, committedCandidate, m_halfExtents, candidateFeetPosition))
                                {
                                    m_position = candidateFeetPosition;
                                }
                                else
                                {
                                    clearSidestepCommit();
                                }
                            }
                            else
                            {
                                clearSidestepCommit();
                            }
                        }
                        else if (m_committedSidestepDirection != glm::vec3(0.0f))
                        {
                            m_directChaseClearTimer = 0.0f;
                            glm::vec3 committedSidestepDirection = m_committedSidestepDirection;
                            glm::vec3 committedCandidate = m_position + committedSidestepDirection * moveDistance;
                            if (hostileMobTryCandidateMove(*ctx.world, m_position, committedCandidate, m_halfExtents, candidateFeetPosition))
                            {
                                m_position = candidateFeetPosition;
                            }
                            else
                            {
                                clearSidestepCommit();

                                glm::vec3 oppositeSidestep = -committedSidestepDirection;
                                glm::vec3 oppositeCandidate = m_position + oppositeSidestep * moveDistance;
                                if (hostileMobTryCandidateMove(*ctx.world, m_position, oppositeCandidate, m_halfExtents, candidateFeetPosition))
                                {
                                    m_position = candidateFeetPosition;
                                    beginSidestepCommit(-m_preferredSidestepSign);
                                }
                                else
                                {
                                    clearSidestepCommit();
                                }
                            }
                        }
                        else
                        {
                            clearSidestepCommit();
                        }
                    }
                    else if (hostileMobTryCandidateMove(*ctx.world, m_position, directCandidate, m_halfExtents, candidateFeetPosition))
                    {
                        m_position = candidateFeetPosition;
                    }
                    else
                    {
                        // Direct chase failed. Try a deterministic sidestep.
                        m_directChaseClearTimer = 0.0f;
                        glm::vec3 preferredCandidate = m_position + hostileMobMakeSidestepDirection(direction, m_preferredSidestepSign) * moveDistance;
                        if (hostileMobTryCandidateMove(*ctx.world, m_position, preferredCandidate, m_halfExtents, candidateFeetPosition))
                        {
                            m_position = candidateFeetPosition;
                            beginSidestepCommit(m_preferredSidestepSign);
                        }
                        else
                        {
                            int alternateSign = -m_preferredSidestepSign;
                            glm::vec3 alternateCandidate = m_position + hostileMobMakeSidestepDirection(direction, alternateSign) * moveDistance;
                            if (hostileMobTryCandidateMove(*ctx.world, m_position, alternateCandidate, m_halfExtents, candidateFeetPosition))
                            {
                                m_position = candidateFeetPosition;
                                beginSidestepCommit(alternateSign);
                            }
                        }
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
