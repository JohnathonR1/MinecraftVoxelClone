// =============================================================================
// Camera.h
// =============================================================================
// Purpose: First-person camera with WASD movement and mouse look.
//
// This class is responsible for:
//   1. Managing camera position, orientation (yaw/pitch), and view matrix
//   2. Computing the view matrix from position and Euler angles
//   3. Computing the projection matrix (perspective)
//   4. Processing keyboard input for movement (WASD)
//   5. Processing mouse input for camera rotation (yaw/pitch)
//   6. Providing configurable movement speed and mouse sensitivity
//
// Why this class exists:
//   - Encapsulates all camera math in one place
//   - Provides the view and projection matrices needed by the Renderer
//   - Handles FPS-style camera constraints (pitch clamping, smooth movement)
//   - Makes it easy to add different camera modes later (freecam, orbit, etc.)
//
// How it communicates with other systems:
//   - The Renderer calls getViewMatrix() and getProjectionMatrix() to set
//     shader uniforms for rendering
//   - The main game loop calls processKeyboard() and processMouse() with
//     input from InputManager and delta time
//   - The projection matrix depends on the window's aspect ratio, so it
//     needs to be updated when the window is resized
// =============================================================================

#pragma once

// GLM includes for 3D mathematics
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

/**
 * @class Camera
 * @brief First-person perspective camera controller.
 *
 * Implements an FPS-style camera with Euler angle orientation (yaw/pitch),
 * WASD movement, and mouse look. The camera always faces forward along
 * its -Z axis in view space.
 */
class Camera
{
public:
    /**
     * @brief Construct a new Camera with default settings.
     *
     * Initializes the camera at the specified position looking at the origin.
     * Default FOV is 75 degrees, near plane at 0.1, far plane at 1000.0.
     *
     * @param position    Initial world-space position of the camera.
     * @param yaw         Initial horizontal rotation in degrees (0 = +Z direction).
     * @param pitch       Initial vertical rotation in degrees (0 = horizontal).
     */
    Camera(glm::vec3 position = glm::vec3(0.0f, 0.0f, 3.0f),
           float yaw = -90.0f,
           float pitch = 0.0f);

    /**
     * @brief Destroy the Camera.
     */
    ~Camera() = default;

    // Allow copy and move (cameras are lightweight value types)
    Camera(const Camera&) = default;
    Camera& operator=(const Camera&) = default;
    Camera(Camera&&) = default;
    Camera& operator=(Camera&&) = default;

    // =========================================================================
    // Matrix Accessors
    // =========================================================================

    /**
     * @brief Get the view matrix (world-to-camera transform).
     *
     * Computed from the camera's position, target (look-at point), and up vector.
     * This matrix transforms vertices from world space to view space.
     *
     * @return glm::mat4 The 4x4 view matrix.
     */
    glm::mat4 getViewMatrix() const;

    /**
     * @brief Get the projection matrix (camera-to-clip-space transform).
     *
     * Computed from FOV, aspect ratio, and near/far clipping planes.
     * This matrix transforms vertices from view space to clip space.
     *
     * @param aspectRatio The width/height ratio of the viewport.
     * @return glm::mat4 The 4x4 perspective projection matrix.
     */
    glm::mat4 getProjectionMatrix(float aspectRatio) const;

    // =========================================================================
    // Input Processing
    // =========================================================================

    /**
     * @brief Process keyboard input for camera movement.
     *
     * Moves the camera in world space based on which movement keys are held.
     * Movement is frame-rate independent (uses delta time).
     * Supports: W (forward), S (backward), A (left), D (right),
     *           Space (up), Shift (down).
     *
     * @param direction The movement direction to apply.
     * @param deltaTime Time elapsed since the last frame in seconds.
     */
    void processKeyboard(int direction, float deltaTime);

    /**
     * @brief Process mouse input for camera rotation.
     *
     * Updates yaw and pitch based on mouse movement delta.
     * Pitch is clamped to [-89.0, 89.0] degrees to prevent gimbal lock
     * and unnatural upside-down views.
     *
     * @param xoffset Horizontal mouse movement delta.
     * @param yoffset Vertical mouse movement delta.
     * @param constrainPitch Whether to clamp the pitch angle (default: true).
     */
    void processMouse(float xoffset, float yoffset, bool constrainPitch = true);

    // =========================================================================
    // Setters / Getters
    // =========================================================================

    /**
     * @brief Set the camera's world-space position.
     *
     * @param position The new position.
     */
    void setPosition(const glm::vec3& position) { m_position = position; }

    /**
     * @brief Get the camera's current world-space position.
     *
     * @return const glm::vec3& Reference to the camera position.
     */
    const glm::vec3& getPosition() const { return m_position; }

    /**
     * @brief Set the camera's movement speed.
     *
     * @param speed Movement speed in world units per second.
     */
    void setMovementSpeed(float speed) { m_movementSpeed = speed; }

    /**
     * @brief Get the camera's movement speed.
     *
     * @return float Movement speed in world units per second.
     */
    float getMovementSpeed() const { return m_movementSpeed; }

    /**
     * @brief Set the camera's mouse sensitivity.
     *
     * @param sensitivity Mouse sensitivity multiplier.
     */
    void setMouseSensitivity(float sensitivity) { m_mouseSensitivity = sensitivity; }

    /**
     * @brief Get the camera's mouse sensitivity.
     *
     * @return float Mouse sensitivity multiplier.
     */
    float getMouseSensitivity() const { return m_mouseSensitivity; }

    /**
     * @brief Get the camera's forward direction vector.
     *
     * @return glm::vec3 Normalized forward vector in world space.
     */
    glm::vec3 getForward() const { return m_front; }

    /**
     * @brief Get the camera's right direction vector.
     *
     * @return glm::vec3 Normalized right vector in world space.
     */
    glm::vec3 getRight() const { return m_right; }

    /**
     * @brief Get the camera's up direction vector.
     *
     * @return glm::vec3 Normalized up vector in world space.
     */
    glm::vec3 getUp() const { return m_up; }

    /**
     * @brief Set the camera's yaw angle.
     *
     * @param yaw Yaw angle in degrees.
     */
    void setYaw(float yaw) { m_yaw = yaw; updateCameraVectors(); }

    /**
     * @brief Get the camera's yaw angle.
     *
     * @return float Yaw angle in degrees.
     */
    float getYaw() const { return m_yaw; }

    /**
     * @brief Set the camera's pitch angle.
     *
     * @param pitch Pitch angle in degrees.
     */
    void setPitch(float pitch) { m_pitch = pitch; updateCameraVectors(); }

    /**
     * @brief Get the camera's pitch angle.
     *
     * @return float Pitch angle in degrees.
     */
    float getPitch() const { return m_pitch; }

private:
    /**
     * @brief Update the camera's direction vectors from yaw and pitch.
     *
     * Recalculates the front, right, and up vectors based on the current
     * yaw and pitch Euler angles. Called whenever yaw or pitch changes.
     */
    void updateCameraVectors();

    // =========================================================================
    // Camera Parameters
    // =========================================================================

    glm::vec3 m_position;           ///< Camera position in world space
    glm::vec3 m_front;              ///< Forward direction vector (normalized)
    glm::vec3 m_right;              ///< Right direction vector (normalized)
    glm::vec3 m_up;                 ///< Up direction vector (normalized)
    glm::vec3 m_worldUp;            ///< Global up vector (usually +Y)

    // Euler angles (in degrees)
    float m_yaw;                    ///< Horizontal rotation angle (degrees)
    float m_pitch;                  ///< Vertical rotation angle (degrees)

    // =========================================================================
    // Movement Settings
    // =========================================================================

    float m_movementSpeed;          ///< Movement speed in world units/second
    float m_mouseSensitivity;       ///< Mouse sensitivity multiplier

    // =========================================================================
    // Projection Settings
    // =========================================================================

    float m_fov;                    ///< Field of view in degrees (vertical)
    float m_nearPlane;              ///< Near clipping plane distance
    float m_farPlane;               ///< Far clipping plane distance
};

// =============================================================================
// Movement Direction Constants
// =============================================================================
// These constants are used with processKeyboard() to specify movement direction.
// Using an enum-like namespace instead of an enum to avoid implicit conversions.
// =============================================================================

namespace CameraMovement
{
    enum Direction
    {
        FORWARD  = 0,  ///< Move in the camera's forward direction
        BACKWARD = 1,  ///< Move opposite to the camera's forward direction
        LEFT     = 2,  ///< Move in the camera's left direction
        RIGHT    = 3,  ///< Move in the camera's right direction
        UP       = 4,  ///< Move upward in world space
        DOWN     = 5   ///< Move downward in world space
    };
}
