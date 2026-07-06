// =============================================================================
// Camera.cpp
// =============================================================================
// Implementation of the Camera class.
//
// This file handles:
//   - View matrix computation using glm::lookAt
//   - Projection matrix computation using glm::perspective
//   - Euler angle-based camera orientation (yaw/pitch)
//   - WASD-style keyboard movement
//   - Mouse look with pitch clamping
//   - Direction vector updates from Euler angles
// =============================================================================

#include "Camera.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>  // for std::clamp

// =============================================================================
// Constructor
// =============================================================================

Camera::Camera(glm::vec3 position, float yaw, float pitch)
    : m_position(position)
    , m_front(glm::vec3(0.0f, 0.0f, -1.0f))
    , m_right(glm::vec3(1.0f, 0.0f, 0.0f))
    , m_up(glm::vec3(0.0f, 1.0f, 0.0f))
    , m_worldUp(glm::vec3(0.0f, 1.0f, 0.0f))
    , m_yaw(yaw)
    , m_pitch(pitch)
    , m_movementSpeed(5.0f)         // 5 world units per second
    , m_mouseSensitivity(0.1f)      // Degrees per pixel of mouse movement
    , m_fov(75.0f)                  // 75 degrees vertical field of view
    , m_nearPlane(0.1f)             // Near clipping plane at 0.1 units
    , m_farPlane(1000.0f)           // Far clipping plane at 1000 units
{
    // Calculate the initial direction vectors from yaw and pitch
    updateCameraVectors();
}

// =============================================================================
// Matrix Accessors
// =============================================================================

glm::mat4 Camera::getViewMatrix() const
{
    // glm::lookAt creates a view matrix that positions the camera at
    // m_position, looking toward m_position + m_front, with the given up vector.
    // This is the standard "look-at" transformation for FPS cameras.
    return glm::lookAt(m_position, m_position + m_front, m_up);
}

glm::mat4 Camera::getProjectionMatrix(float aspectRatio) const
{
    // glm::perspective creates a perspective projection matrix.
    // Parameters:
    //   - fov:       Vertical field of view in radians
    //   - aspect:    Aspect ratio (width / height) of the viewport
    //   - near:      Distance to the near clipping plane
    //   - far:       Distance to the far clipping plane
    //
    // The perspective projection creates a viewing frustum that gives
    // a sense of depth: objects farther away appear smaller.
    return glm::perspective(glm::radians(m_fov), aspectRatio, m_nearPlane, m_farPlane);
}

// =============================================================================
// Input Processing
// =============================================================================

void Camera::processKeyboard(int direction, float deltaTime)
{
    // Calculate the movement distance for this frame
    // Using deltaTime ensures frame-rate independent movement
    float velocity = m_movementSpeed * deltaTime;

    switch (direction)
    {
        case CameraMovement::FORWARD:
            // Move forward along the camera's front direction
            // We only use the horizontal component (XZ plane) to prevent
            // flying upward when looking up
            m_position += glm::vec3(m_front.x, 0.0f, m_front.z) * velocity;
            break;

        case CameraMovement::BACKWARD:
            // Move backward opposite to the camera's front direction
            m_position -= glm::vec3(m_front.x, 0.0f, m_front.z) * velocity;
            break;

        case CameraMovement::LEFT:
            // Strafe left (perpendicular to the front direction)
            m_position -= m_right * velocity;
            break;

        case CameraMovement::RIGHT:
            // Strafe right (perpendicular to the front direction)
            m_position += m_right * velocity;
            break;

        case CameraMovement::UP:
            // Move upward in world space (not camera-local up)
            // This allows flying up regardless of camera pitch
            m_position += m_worldUp * velocity;
            break;

        case CameraMovement::DOWN:
            // Move downward in world space
            m_position -= m_worldUp * velocity;
            break;
    }
}

void Camera::processMouse(float xoffset, float yoffset, bool constrainPitch)
{
    // Apply mouse sensitivity to the raw mouse delta
    xoffset *= m_mouseSensitivity;
    yoffset *= m_mouseSensitivity;

    // Update yaw (horizontal rotation)
    // Yaw accumulates left/right mouse movement
    m_yaw += xoffset;

    // Update pitch (vertical rotation)
    // Pitch accumulates up/down mouse movement
    m_pitch += yoffset;

    // Constrain pitch to prevent gimbal lock and unnatural views
    // Clamping to ±89 degrees prevents the camera from going
    // completely vertical, which would cause the up vector to flip
    if (constrainPitch)
    {
        m_pitch = std::clamp(m_pitch, -89.0f, 89.0f);
    }

    // Recalculate the direction vectors based on the new yaw and pitch
    updateCameraVectors();
}

// =============================================================================
// Private Methods
// =============================================================================

void Camera::updateCameraVectors()
{
    // Calculate the new front vector from yaw and pitch using spherical coordinates.
    //
    // Spherical to Cartesian conversion:
    //   x = cos(yaw) * cos(pitch)
    //   y = sin(pitch)
    //   z = sin(yaw) * cos(pitch)
    //
    // This gives us a unit vector pointing in the direction the camera is looking.
    glm::vec3 front;
    front.x = cos(glm::radians(m_yaw)) * cos(glm::radians(m_pitch));
    front.y = sin(glm::radians(m_pitch));
    front.z = sin(glm::radians(m_yaw)) * cos(glm::radians(m_pitch));
    m_front = glm::normalize(front);

    // Recalculate the right and up vectors using cross products.
    // Right vector: perpendicular to front and world up
    m_right = glm::normalize(glm::cross(m_front, m_worldUp));

    // Up vector: perpendicular to right and front (camera-local up)
    m_up = glm::normalize(glm::cross(m_right, m_front));
}
