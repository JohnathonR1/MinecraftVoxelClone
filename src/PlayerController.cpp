// =============================================================================
// PlayerController.cpp
// =============================================================================
// Implementation of the PlayerController class.
//
// This file handles:
//   - Gravity application (constant downward acceleration)
//   - Ground detection (solid block below feet)
//   - AABB collision resolution (axis-separated)
//   - Jumping (only when grounded)
//   - XZ-plane WASD movement constrained to ground
//   - Camera position syncing (feet + eye height)
//   - Visual-only camera bob offset computation
// =============================================================================

#include "PlayerController.h"
#include "ChunkConstants.h"

#include <glm/glm.hpp>

#include <algorithm>  // for std::clamp
#include <cmath>      // for std::floor, std::ceil
#include <iostream>   // for debug logging

// =============================================================================
// Constructor
// =============================================================================

PlayerController::PlayerController(Camera& camera, const World& world)
    : m_camera(camera)
    , m_world(world)
    , m_velocity(0.0f, 0.0f, 0.0f)
    , m_grounded(false)
    , m_halfExtents(0.3f, 0.9f, 0.3f)   // Width 0.6, Height 1.8, Depth 0.6
    , m_eyeHeight(1.6f)                   // Eyes at 1.6 units above feet
    , m_gravity(-25.0f)                   // 25 units/sec^2 downward
    , m_jumpStrength(8.0f)                // 8 units/sec upward on jump
    , m_movementSpeed(5.0f)               // 5 units/sec horizontal movement
    , m_moveInput(0.0f, 0.0f, 0.0f)
    // Camera bob initialization (visual-only offset)
    , m_bobTimer(0.0f)                    // Start at phase 0
    , m_bobAmplitude(0.04f)               // 0.04 units vertical bob (smooth FPS head bob)
    , m_bobFrequency(2.0f)                // 2 oscillations per second (even slower)
    , m_visualBobOffset(0.0f, 0.0f, 0.0f) // Start with no offset
{
    // Nothing else to initialize — all members are set in the initializer list.
}


// =============================================================================
// Public Methods
// =============================================================================

void PlayerController::processKeyboard(int direction, float deltaTime)
{
    // Accumulate movement input based on camera orientation.
    // Only horizontal (XZ) movement is handled here — vertical movement
    // is managed by gravity and jumping.
    //
    // We use the camera's front and right vectors projected onto the XZ plane
    // so that movement direction is relative to where the player is looking.

    float speed = m_movementSpeed * deltaTime;

    switch (direction)
    {
        case CameraMovement::FORWARD:
        {
            // Move forward along the camera's horizontal facing direction
            glm::vec3 forward = m_camera.getForward();
            m_moveInput.x += forward.x * speed;
            m_moveInput.z += forward.z * speed;
            break;
        }
        case CameraMovement::BACKWARD:
        {
            glm::vec3 forward = m_camera.getForward();
            m_moveInput.x -= forward.x * speed;
            m_moveInput.z -= forward.z * speed;
            break;
        }
        case CameraMovement::LEFT:
        {
            // Strafe left (perpendicular to forward direction)
            glm::vec3 right = m_camera.getRight();
            m_moveInput.x -= right.x * speed;
            m_moveInput.z -= right.z * speed;
            break;
        }
        case CameraMovement::RIGHT:
        {
            glm::vec3 right = m_camera.getRight();
            m_moveInput.x += right.x * speed;
            m_moveInput.z += right.z * speed;
            break;
        }
        // NOTE: CameraMovement::UP and CameraMovement::DOWN are intentionally
        // not handled here. Vertical movement is controlled by gravity and
        // jumping only. Space/Shift for fly mode is removed.
        default:
            break;
    }
}

void PlayerController::jump()
{
    // Only allow jumping when the player is on the ground
    if (m_grounded)
    {
        m_velocity.y = m_jumpStrength;
        m_grounded = false;
    }
}

void PlayerController::resetForRespawn(const glm::vec3& feetPosition)
{
    // Reset all transient physics state so the player respawns cleanly.
    m_velocity = glm::vec3(0.0f, 0.0f, 0.0f);
    m_moveInput = glm::vec3(0.0f, 0.0f, 0.0f);
    m_grounded = false;
    m_bobTimer = 0.0f;
    m_visualBobOffset = glm::vec3(0.0f, 0.0f, 0.0f);

    // The camera stores the eye position, so offset by eye height.
    m_camera.setPosition(feetPosition + glm::vec3(0.0f, m_eyeHeight, 0.0f));
}

void PlayerController::update(float deltaTime)
{
    // =========================================================================
    // Step 1: Apply Gravity
    // =========================================================================
    // Gravity is a constant downward acceleration. It applies every frame
    // regardless of grounded state. When grounded, the Y-axis collision
    // resolution will prevent the player from falling through the floor.
    m_velocity.y += m_gravity * deltaTime;

    // =========================================================================
    // Step 2: Compute Desired Movement
    // =========================================================================
    // The movement input accumulated by processKeyboard() is combined with
    // the current velocity. We normalize the horizontal input to prevent
    // faster diagonal movement (otherwise moving diagonally would be ~1.4x
    // faster than moving along a single axis).
    glm::vec3 desiredMove = m_moveInput;

    // Normalize horizontal input to prevent speed boost on diagonals
    float horizLen = std::sqrt(desiredMove.x * desiredMove.x + desiredMove.z * desiredMove.z);
    if (horizLen > 0.0f)
    {
        // Scale the horizontal input so that the total horizontal speed
        // never exceeds the movement speed, even when moving diagonally
        float speed = m_movementSpeed * deltaTime;
        desiredMove.x = (desiredMove.x / horizLen) * speed;
        desiredMove.z = (desiredMove.z / horizLen) * speed;
    }

    // Add vertical velocity (gravity + jump) to the desired movement
    desiredMove.y = m_velocity.y * deltaTime;

    // =========================================================================
    // Step 3: Axis-Separated Collision Resolution
    // =========================================================================
    // We resolve collision on each axis independently. This prevents the
    // player from getting stuck on corners and allows sliding along walls.
    //
    // Order: X, Y, Z — this is important for stability. Resolving Y before
    // X or Z can cause the player to get stuck on stairs or small bumps.
    // Resolving X and Z before Y ensures horizontal sliding works correctly.

    glm::vec3 playerPos = m_camera.getPosition() - glm::vec3(0.0f, m_eyeHeight, 0.0f);

    // Resolve X axis
    resolveAxis(playerPos, desiredMove.x, 0);

    // Resolve Y axis
    resolveAxis(playerPos, desiredMove.y, 1);

    // Resolve Z axis
    resolveAxis(playerPos, desiredMove.z, 2);

    // =========================================================================
    // Step 4: Update Grounded State
    // =========================================================================
    // The player is grounded if there is a solid block directly below their
    // feet. We check by testing a position shifted slightly downward.
    // A small epsilon (0.01) prevents floating-point precision issues.
    const float groundCheckEpsilon = 0.01f;
    glm::vec3 checkPos = playerPos + glm::vec3(0.0f, -groundCheckEpsilon, 0.0f);
    m_grounded = collidesAt(checkPos);

    // If grounded and moving downward, stop vertical velocity
    if (m_grounded && m_velocity.y < 0.0f)
    {
        m_velocity.y = 0.0f;
    }

    // =========================================================================
    // Step 5: Update Camera Position (Physics Position Only)
    // =========================================================================
    // The camera is positioned at the player's eye level (feet + eyeHeight).
    // This is the STABLE physics position — NO bob is applied here.
    // The bob is computed separately as a visual offset (Step 6) and applied
    // by the Renderer when generating the view matrix.
    glm::vec3 cameraPos = playerPos + glm::vec3(0.0f, m_eyeHeight, 0.0f);
    m_camera.setPosition(cameraPos);

    // =========================================================================
    // Step 6: Compute Visual Camera Bob Offset (Purely Visual)
    // =========================================================================
    // Camera bob simulates the natural up-and-down motion of walking.
    // This is a PURELY VISUAL effect — it does NOT modify the Camera's
    // world position. Instead, the bob offset is stored in m_visualBobOffset
    // and applied by the Renderer when computing the view matrix.
    //
    // This separation ensures:
    //   - Physics/collision use the stable, un-bobbed position
    //   - Chunk streaming uses the stable position
    //   - Block interaction raycasts use the stable position
    //   - Only the rendered view is affected by the bob
    //
    // Bob formula:
    //   verticalBob = sin(bobTimer) * bobAmplitude
    //
    // The vertical bob uses sin() so it starts at 0 and oscillates up/down.
    // Only vertical bob is applied (no horizontal sway) for a clean FPS feel.
    //
    // The bob phase (m_bobTimer) accumulates based on the horizontal movement
    // distance traveled. This means:
    //   - Moving faster = faster bob oscillation
    //   - Standing still = no bob (timer doesn't advance)
    //   - Jumping/falling = no bob (only when grounded)

    // Calculate horizontal movement distance this frame
    float horizMovement = std::sqrt(
        desiredMove.x * desiredMove.x +
        desiredMove.z * desiredMove.z
    );

    if (m_grounded && horizMovement > 0.001f)
    {
        // Advance the bob timer based on movement distance
        // The bob frequency controls how fast the oscillation is
        m_bobTimer += horizMovement * m_bobFrequency;
    }
    else if (!m_grounded)
    {
        // When airborne, smoothly decay the bob timer back to zero
        // This prevents the camera from snapping instantly when landing
        m_bobTimer *= 0.9f;
    }

    // Calculate vertical bob offset using a sine wave
    // Bob is only applied when the player is actually moving horizontally
    // while grounded. When standing still or airborne, the bob offset is 0.
    float verticalBob = 0.0f;

    if (m_grounded && horizMovement > 0.001f)
    {
        verticalBob = std::sin(m_bobTimer) * m_bobAmplitude;
    }

    // Store the visual bob offset
    // This is a purely vertical offset (Y axis only) for a clean FPS head bob.
    // The offset is in world space and will be added to the camera position
    // by the Renderer when computing the view matrix.
    m_visualBobOffset = glm::vec3(0.0f, verticalBob, 0.0f);

    // =========================================================================
    // Step 7: Reset Movement Input for Next Frame
    // =========================================================================
    m_moveInput = glm::vec3(0.0f, 0.0f, 0.0f);


    // =========================================================================
    // Debug Logging (commented out by default — uncomment for physics debugging)
    // =========================================================================
    // std::cout << "[PHYSICS] grounded = " << (m_grounded ? "true" : "false") << std::endl;
    // std::cout << "[PHYSICS] velocity = " << m_velocity.x << ", " << m_velocity.y << ", " << m_velocity.z << std::endl;
    // std::cout << "[PHYSICS] position = " << playerPos.x << ", " << playerPos.y << ", " << playerPos.z << std::endl;

    // =========================================================================
    // Camera Bob Verification Diagnostics
    // =========================================================================
    // These logs verify that:
    //   1. The physics position remains stable (no drift)
    //   2. The camera world position remains stable (no drift)
    //   3. Only the bob offset changes during walking
    //
    // Expected behavior while walking on ground:
    //   - PhysicsPos should remain constant (no drift)
    //   - CameraPos should remain constant (no drift)
    //   - BobOffset.y should oscillate between -0.06 and +0.06
    //
    // Expected behavior while standing still:
    //   - PhysicsPos should remain constant
    //   - CameraPos should remain constant
    //   - BobOffset should be (0, 0, 0)
    //
    // Expected behavior while airborne:
    //   - BobOffset should decay toward (0, 0, 0)
    // {
    //     static int bobLogCounter = 0;
    //     bobLogCounter++;
    //     if (bobLogCounter % 120 == 0)
    //     {
    //         glm::vec3 storedCamPos = m_camera.getPosition();
    //         std::cout << "[BOB VERIFY]"
    //                   << " PhysicsPos=(" << playerPos.x << ", " << playerPos.y << ", " << playerPos.z << ")"
    //                   << " CameraPos=(" << storedCamPos.x << ", " << storedCamPos.y << ", " << storedCamPos.z << ")"
    //                   << " BobOffset=(" << m_visualBobOffset.x << ", " << m_visualBobOffset.y << ", " << m_visualBobOffset.z << ")"
    //                   << " grounded=" << (m_grounded ? "Y" : "N")
    //                   << " horizMove=" << horizMovement
    //                   << std::endl;
    //     }
    // }
}

// =============================================================================
// Private Methods
// =============================================================================

bool PlayerController::collidesAt(const glm::vec3& pos) const
{
    // Calculate the AABB bounds from the center-bottom position and half-extents.
    // The AABB extends from (pos - halfExtents) to (pos + halfExtents) on X and Z,
    // and from pos.y to pos.y + halfExtents.y * 2 on Y.
    glm::vec3 min(
        pos.x - m_halfExtents.x,
        pos.y,
        pos.z - m_halfExtents.z
    );
    glm::vec3 max(
        pos.x + m_halfExtents.x,
        pos.y + m_halfExtents.y * 2.0f,
        pos.z + m_halfExtents.z
    );

    // Iterate over all integer block positions that the AABB overlaps.
    // We use std::floor for the minimum and std::ceil for the maximum to
    // ensure we check all blocks that the AABB touches.
    int minX = static_cast<int>(std::floor(min.x));
    int minY = static_cast<int>(std::floor(min.y));
    int minZ = static_cast<int>(std::floor(min.z));
    int maxX = static_cast<int>(std::ceil(max.x)) - 1;
    int maxY = static_cast<int>(std::ceil(max.y)) - 1;
    int maxZ = static_cast<int>(std::ceil(max.z)) - 1;

    for (int y = minY; y <= maxY; ++y)
    {
        for (int z = minZ; z <= maxZ; ++z)
        {
            for (int x = minX; x <= maxX; ++x)
            {
                if (m_world.isBlockSolidAt(x, y, z))
                {
                    return true;
                }
            }
        }
    }

    return false;
}

void PlayerController::resolveAxis(glm::vec3& pos, float amount, int axis)
{
    if (amount == 0.0f)
    {
        return;  // No movement on this axis — nothing to resolve
    }

    // Try the full movement on this axis
    glm::vec3 newPos = pos;
    newPos[axis] += amount;

    // Check if the new position collides
    if (!collidesAt(newPos))
    {
        // No collision — accept the full movement
        pos = newPos;
        return;
    }

    // Collision detected — slide to the edge of the blocking block.
    // We use binary search to find the exact position where collision starts.
    // This is more robust than stepping by small increments.
    //
    // Alternative approach: step by 0.01 increments. Binary search is
    // more precise and faster for large movements.
    float low  = pos[axis];
    float high = newPos[axis];
    float mid;

    for (int iter = 0; iter < 8; ++iter)  // 8 iterations gives ~0.2% precision
    {
        mid = (low + high) * 0.5f;
        glm::vec3 testPos = pos;
        testPos[axis] = mid;

        if (collidesAt(testPos))
        {
            // Still colliding — move the search range toward the start
            high = mid;
        }
        else
        {
            // No collision — move the search range toward the end
            low = mid;
        }
    }

    // Set the position to the last non-colliding position
    pos[axis] = low;

    // If we were moving on the Y axis and hit something, stop vertical velocity
    if (axis == 1)
    {
        m_velocity.y = 0.0f;
    }
}
