// =============================================================================
// PlayerController.h
// =============================================================================
// Purpose: Adds player physics (gravity, ground detection, AABB collision) on
//          top of the existing Camera system.
//
// This class is responsible for:
//   1. Applying gravity each frame when the player is not grounded
//   2. Detecting ground contact by checking for solid blocks below the feet
//   3. AABB collision resolution against solid blocks (axis-separated)
//   4. Jumping (Space key, only when grounded)
//   5. Constraining WASD movement to the XZ ground plane
//
// Why this class exists:
//   - Separates player physics from camera math (Camera stays a pure view tool)
//   - The Camera handles view matrix + orientation; PlayerController handles
//     position + collision
//   - Easy to disable/replace physics without touching rendering or input
//   - Keeps main.cpp clean by encapsulating the physics loop
//
// How it communicates with other systems:
//   - Takes a Camera& in the constructor and updates its position each frame
//   - Takes a World& for block queries (isBlockSolidAt)
//   - The main loop calls update() each frame with deltaTime and input state
//   - The main loop calls processKeyboard() for WASD movement (XZ only)
//   - The main loop calls jump() when Space is pressed (only if grounded)
//
// Bounding box:
//   The player is modeled as an AABB (axis-aligned bounding box) with:
//     - Width:  0.6 units (extends ±0.3 from center on X and Z)
//     - Height: 1.8 units (extends from feet at Y to head at Y + 1.8)
//   The camera eye is at Y + 1.6 (slightly below the top of the head).
//
// Collision resolution:
//   Uses axis-separated collision (resolve X, then Y, then Z independently).
//   This is simple, stable, and avoids most edge cases with corner collisions.
// =============================================================================

#pragma once

#include "Camera.h"
#include "World.h"

#include <glm/glm.hpp>

/**
 * @class PlayerController
 * @brief Adds gravity, ground detection, AABB collision, and jumping to the
 *        existing Camera system.
 *
 * The PlayerController owns the player's physical state (velocity, grounded
 * flag, bounding box) and updates the Camera's position each frame after
 * applying physics and collision resolution.
 *
 * Camera bob is handled as a purely visual offset. The PlayerController
 * computes the bob offset but does NOT apply it to the Camera's position.
 * Instead, the Renderer applies the bob offset when computing the view
 * matrix. This ensures:
 *   - Physics/collision use the stable, un-bobbed position
 *   - Chunk streaming uses the stable position
 *   - Block interaction raycasts use the stable position
 *   - Only the rendered view is affected by the bob
 */
class PlayerController
{
public:
    /**
     * @brief Construct a new PlayerController.
     *
     * @param camera  Reference to the Camera whose position will be controlled.
     * @param world   Reference to the World for block collision queries.
     */
    PlayerController(Camera& camera, const World& world);

    /**
     * @brief Destroy the PlayerController.
     */
    ~PlayerController() = default;

    // Allow copy and move
    PlayerController(const PlayerController&) = default;
    PlayerController& operator=(const PlayerController&) = default;
    PlayerController(PlayerController&&) = default;
    PlayerController& operator=(PlayerController&&) = default;

    // =========================================================================
    // Physics Update
    // =========================================================================

    /**
     * @brief Update player physics for one frame.
     *
     * This is the main update method. It must be called every frame in the
     * game loop, AFTER inputManager.update() but BEFORE rendering.
     *
     * Order of operations:
     *   1. Apply gravity to velocity (if not grounded)
     *   2. Compute desired movement from WASD input
     *   3. Move on X axis with collision resolution
     *   4. Move on Y axis with collision resolution
     *   5. Move on Z axis with collision resolution
     *   6. Update grounded state
     *   7. Update camera position to match player position + eye height
     *   8. Compute visual bob offset (stored, not applied to camera)
     *
     * @param deltaTime  Time elapsed since the last frame in seconds.
     */
    void update(float deltaTime);

    /**
     * @brief Process WASD keyboard input for XZ-plane movement.
     *
     * Unlike Camera::processKeyboard(), this only handles horizontal movement
     * (forward, backward, left, right). Vertical movement is handled by
     * gravity and jumping.
     *
     * @param direction  The movement direction (CameraMovement::FORWARD, etc.).
     * @param deltaTime  Time elapsed since the last frame in seconds.
     */
    void processKeyboard(int direction, float deltaTime);

    /**
     * @brief Trigger a jump.
     *
     * Only has an effect if the player is currently grounded.
     * Sets the upward velocity to the jump strength.
     */
    void jump();

    /**
     * @brief Reset player physics and camera state for respawn/teleport.
     *
     * Moves the player to a new feet position and clears transient physics
     * state so the next update starts cleanly.
     *
     * @param feetPosition New player feet position.
     */
    void resetForRespawn(const glm::vec3& feetPosition);

    // =========================================================================
    // Getters
    // =========================================================================

    /**
     * @brief Check if the player is currently on the ground.
     *
     * @return true if the player is standing on a solid block.
     */
    bool isGrounded() const { return m_grounded; }

    /**
     * @brief Get the player's current feet position (center-bottom of AABB).
     *
     * This is the position used for collision detection and chunk streaming.
     * The camera is at feet + eyeHeight.
     *
     * @return glm::vec3 Feet position in world coordinates.
     */
    glm::vec3 getFeetPosition() const { return m_camera.getPosition() - glm::vec3(0.0f, m_eyeHeight, 0.0f); }

    /**
     * @brief Get the player's current velocity.
     *
     * @return const glm::vec3& Reference to the velocity vector.
     */
    const glm::vec3& getVelocity() const { return m_velocity; }

    /**
     * @brief Get the player's bounding box half-extents.
     *
     * @return const glm::vec3& Half-extents (width/2, height/2, depth/2).
     */
    const glm::vec3& getHalfExtents() const { return m_halfExtents; }

    /**
     * @brief Get the eye height above the player's feet.
     *
     * The camera is positioned at feet + eyeHeight.
     *
     * @return float Eye height in world units.
     */
    float getEyeHeight() const { return m_eyeHeight; }

    /**
     * @brief Get the current visual camera bob offset.
     *
     * This offset is computed each frame based on the player's movement
     * and grounded state. It is NOT applied to the Camera's position.
     * Instead, the Renderer applies this offset when computing the view
     * matrix, making the bob a purely visual effect.
     *
     * The offset is in world space and should be added to the camera
     * position before computing the view matrix.
     *
     * @return glm::vec3 The visual bob offset (world space).
     */
    glm::vec3 getVisualBobOffset() const { return m_visualBobOffset; }

    // =========================================================================
    // Setters
    // =========================================================================

    /**
     * @brief Set the gravity acceleration.
     *
     * @param gravity Gravity in units/sec^2 (negative = downward).
     */
    void setGravity(float gravity) { m_gravity = gravity; }

    /**
     * @brief Set the jump strength.
     *
     * @param strength Initial upward velocity when jumping in units/sec.
     */
    void setJumpStrength(float strength) { m_jumpStrength = strength; }

    /**
     * @brief Set the movement speed.
     *
     * @param speed Horizontal movement speed in units/sec.
     */
    void setMovementSpeed(float speed) { m_movementSpeed = speed; }

private:
    // =========================================================================
    // Collision Helpers
    // =========================================================================

    /**
     * @brief Check if an AABB at the given position collides with any solid
     *        blocks in the world.
     *
     * Iterates over all blocks that the AABB overlaps and checks if any
     * are solid. This is used for collision detection during movement.
     *
     * @param pos  The center-bottom position of the AABB (feet position).
     * @return true if the AABB overlaps any solid block.
     */
    bool collidesAt(const glm::vec3& pos) const;

    /**
     * @brief Resolve collision on a single axis.
     *
     * Attempts to move the player by `amount` on the given axis. If the
     * new position collides, the player is placed as close as possible
     * to the collision surface (slid to the edge of the blocking block).
     *
     * @param pos      The current position (modified in place on resolution).
     * @param amount   The desired movement amount on this axis.
     * @param axis     The axis index (0=X, 1=Y, 2=Z).
     */
    void resolveAxis(glm::vec3& pos, float amount, int axis);

    // =========================================================================
    // Member Variables
    // =========================================================================

    Camera& m_camera;           ///< Reference to the camera (position is synced)
    const World& m_world;       ///< Reference to the world for block queries

    // Physics state
    glm::vec3 m_velocity;       ///< Current velocity in units/sec
    bool      m_grounded;       ///< Whether the player is on the ground

    // Bounding box dimensions
    glm::vec3 m_halfExtents;    ///< Half-extents of the player AABB (0.3, 0.9, 0.3)
    float     m_eyeHeight;      ///< Eye height above feet (1.6 units)

    // Physics constants
    float m_gravity;            ///< Gravitational acceleration (units/sec^2)
    float m_jumpStrength;       ///< Initial upward velocity when jumping (units/sec)
    float m_movementSpeed;      ///< Horizontal movement speed (units/sec)

    // Accumulated movement input for the current frame
    glm::vec3 m_moveInput;      ///< Desired movement direction for this frame

    // =========================================================================
    // Camera Bob (Visual Only)
    // =========================================================================
    // Camera bob simulates the natural up-and-down motion of walking.
    // The bob is a PURELY VISUAL effect — it does NOT modify the Camera's
    // world position. Instead, the bob offset is stored separately and
    // applied by the Renderer when computing the view matrix.
    //
    // This separation ensures:
    //   - Physics/collision use the stable, un-bobbed position
    //   - Chunk streaming uses the stable position
    //   - Block interaction raycasts use the stable position
    //   - Only the rendered view is affected by the bob
    //
    // The bob uses a sine wave based on the total distance traveled.
    // Bob is disabled when the player is airborne (not grounded).

    float m_bobTimer;               ///< Accumulated bob phase (increases with movement)
    float m_bobAmplitude;           ///< Vertical bob amplitude (default: 0.06 units)
    float m_bobFrequency;           ///< Bob oscillation frequency (default: 7.0 Hz)
    glm::vec3 m_visualBobOffset;    ///< Current visual bob offset (world space, not applied to camera)

};
