// =============================================================================
// TestMob.cpp
// =============================================================================
// Implementation of the TestMob debug entity.
//
// This is a DEBUG TOOL ONLY. It validates the entity system pipeline:
//   1. Entity position = feet on world surface (no offsets)
//   2. Ground snapping works correctly
//   3. Rendering uses raw entity.position (no Y corrections)
//
// Default mode is STATIC — no movement, no AI, no world interaction.
// Other modes are opt-in for visual validation.
// =============================================================================

#include "TestMob.h"
#include "World.h"
#include "WorldConfig.h"

#include <glm/glm.hpp>
#include <cmath>

// =============================================================================
// Constants
// =============================================================================

constexpr float TWO_PI = 6.28318530718f;  ///< 2 * PI
constexpr float ORBIT_RADIUS = 2.0f;       ///< Radius of the circular orbit
constexpr float ORBIT_SPEED  = 1.5f;       ///< Angular speed (radians/sec)

// =============================================================================
// Constructor
// =============================================================================

TestMob::TestMob(const glm::vec3& position, DebugMobMode mode)
    : Entity(EntityType::TestMob, position, glm::vec3(0.4f, 0.4f, 0.4f))
    , m_spawnPosition(position)
    , m_phase(0.0f)
    , m_mode(mode)
{
}

// =============================================================================
// Update
// =============================================================================

void TestMob::update(float deltaTime, const EntityUpdateContext& /*ctx*/)
{
    switch (m_mode)
    {
        case DebugMobMode::STATIC:
        {
            // No-op. Entity stays at spawn position.
            // This is the default — no movement, no AI, no world queries.
            break;
        }

        case DebugMobMode::ORBIT:
        {
            // Optional visual test: circle around spawn point on XZ plane.
            // This validates that the entity update/render pipeline works
            // end-to-end. No Y modification — entity stays at spawn Y.
            m_phase += ORBIT_SPEED * deltaTime;
            if (m_phase > TWO_PI)
                m_phase -= TWO_PI;

            m_position.x = m_spawnPosition.x + ORBIT_RADIUS * std::cos(m_phase);
            m_position.z = m_spawnPosition.z + ORBIT_RADIUS * std::sin(m_phase);
            break;
        }

        case DebugMobMode::FOLLOW_GROUND:
        {
            // Optional grounding validation: snap Y to terrain surface.
            // This validates that getHighestSolidBlockAt() returns the
            // correct surface height and the entity follows terrain.
            if (m_world != nullptr)
            {
                int blockX = static_cast<int>(std::floor(m_position.x));
                int blockZ = static_cast<int>(std::floor(m_position.z));
                int surfaceY = m_world->getHighestSolidBlockAt(blockX, blockZ);
                if (surfaceY > MIN_WORLD_Y - 1)
                {
                    m_position.y = static_cast<float>(surfaceY);
                }
            }
            break;
        }
    }
}

