// =============================================================================
// TestMob.h
// =============================================================================
// Purpose: Pure debug entity for validating the entity system pipeline.
//
// This is a DEBUG TOOL ONLY. It does NOT represent gameplay mob behavior.
// It exists solely to visually verify that:
//   1. Entity position = feet on world surface (no offsets)
//   2. Ground snapping works correctly (follows terrain, drops into holes)
//   3. Rendering uses raw entity.position (no Y corrections)
//
// Debug modes (controlled via DebugMobMode enum):
//   STATIC  (default) — does nothing, sits at spawn point
//   ORBIT            — optional circular motion for visual testing
//   FOLLOW_GROUND    — optional grounding validation (follows terrain)
//
// Movement is OPTIONAL and OFF by default. This entity does NOT influence
// engine behavior, physics, or world state.
// =============================================================================

#pragma once

#include "Entity.h"

/**
 * @enum DebugMobMode
 * @brief Controls TestMob behavior for debugging purposes.
 *
 * Default is STATIC — no movement, no AI, no world interaction.
 * Other modes are opt-in for visual validation only.
 */
enum class DebugMobMode : uint8_t
{
    STATIC,         ///< Default. Does nothing. Sits at spawn point.
    ORBIT,          ///< Optional: circles spawn point (visual test only).
    FOLLOW_GROUND   ///< Optional: follows terrain height (grounding validation).
};

/**
 * @class TestMob
 * @brief Pure debug entity for validating the entity system pipeline.
 *
 * This is NOT a gameplay mob. It is a visual debug tool that:
 *   - Renders as a colored cube via Renderer::renderEntity()
 *   - Uses the ghost block VAO with a distinct color
 *   - Has NO AI, NO collision, NO world modification
 *
 * Coordinate convention:
 *   entity.position = FEET on world surface (SINGLE invariant).
 *   No offsets, no bobbing, no center-based conversions.
 */
class TestMob : public Entity
{
public:
    /**
     * @brief Construct a new TestMob.
     *
     * @param position Initial world position (feet on surface).
     * @param mode     Debug mode (default: STATIC).
     */
    TestMob(const glm::vec3& position = glm::vec3(0.0f),
            DebugMobMode mode = DebugMobMode::STATIC);

    /**
     * @brief Update the mob each frame.
     *
     * Behavior depends on m_mode:
     *   STATIC  — no-op (entity stays at spawn position).
     *   ORBIT   — circles spawn point on XZ plane (visual test).
     *   FOLLOW_GROUND — snaps Y to terrain surface (grounding validation).
     *
     * @param deltaTime Time elapsed since the last frame in seconds.
     * @param ctx       Read-only context (ignored by TestMob).
     */
    void update(float deltaTime, const EntityUpdateContext& ctx) override;

private:
    glm::vec3     m_spawnPosition;  ///< Fixed spawn point (used by ORBIT mode)
    float         m_phase;          ///< Current phase angle (used by ORBIT mode)
    DebugMobMode  m_mode;           ///< Current debug mode
};
