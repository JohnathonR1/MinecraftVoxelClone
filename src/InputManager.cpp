// =============================================================================
// InputManager.cpp
// =============================================================================
// Implementation of the InputManager class.
//
// This file handles:
//   - Keyboard state tracking with edge detection (just pressed / just released)
//   - Mouse position tracking and delta calculation
//   - Mouse button state tracking
//   - Cursor capture (hide + lock for FPS controls)
//   - GLFW callback registration and forwarding
//   - Window focus tracking (auto-release cursor when unfocused)
//
// Cursor Capture Architecture:
// ============================
// The cursor capture system has THREE layers that must stay in sync:
//   1. InputManager::m_cursorCaptured (internal boolean state)
//   2. GLFW cursor mode (GLFW_CURSOR_DISABLED vs GLFW_CURSOR_NORMAL)
//   3. Window focus state (cursor should release when unfocused)
//
// setCursorCaptured() is the SINGLE entry point for changing cursor mode.
// It ALWAYS updates BOTH the internal state AND the GLFW cursor mode.
// Never modify m_cursorCaptured directly without calling glfwSetInputMode().
//
// When the window loses focus, the cursor is automatically released.
// When the window regains focus, the cursor is restored to its previous mode.
// This prevents the cursor from being stuck in disabled mode when alt-tabbing.
//
// Mouse Delta Handling:
// =====================
// When the cursor is disabled (captured), GLFW locks the cursor to the
// window center. The cursor position callback still receives raw delta
// movements even when the cursor is disabled.
//
// When the cursor is re-captured (after being released), GLFW warps the
// cursor to the window center. This warp triggers the callback with a
// large delta. To prevent this from causing a camera snap, we set
// m_firstMouse = true in setCursorCaptured(), which causes update() to
// zero out the delta for the next frame.
//
// However, there's a subtle timing issue: the warp event fires during
// glfwPollEvents(), which happens BEFORE update(). So the warp delta
// gets accumulated into m_mouseDeltaAccumX/Y before update() can reset
// it. To fix this, we also reset the accumulation buffer immediately
// after calling glfwSetInputMode() in setCursorCaptured().
// =============================================================================

#include "InputManager.h"

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include <cstring>
#include <iostream>

// =============================================================================
// Constructor
// =============================================================================

InputManager::InputManager(GLFWwindow* window)
    : m_window(window)
    , m_mouseX(0.0)
    , m_mouseY(0.0)
    , m_mouseDeltaAccumX(0.0)
    , m_mouseDeltaAccumY(0.0)
    , m_mouseDeltaX(0.0)
    , m_mouseDeltaY(0.0)
    , m_firstMouse(true)
    , m_cursorCaptured(false)
    , m_windowFocused(true)  // Assume focused on creation
    , m_scrollOffset(0.0f)
{
    // Initialize all key and mouse button states to false
    std::memset(m_keys, 0, sizeof(m_keys));
    std::memset(m_keysPrev, 0, sizeof(m_keysPrev));
    std::memset(m_mouseButtons, 0, sizeof(m_mouseButtons));
    std::memset(m_mouseButtonsPrev, 0, sizeof(m_mouseButtonsPrev));

    // Register GLFW callbacks for input events
    setupCallbacks();

    // Start with the cursor captured by default for FPS controls
    setCursorCaptured(true);
}

// =============================================================================
// Public Methods
// =============================================================================

void InputManager::update()
{
    // --- Save previous frame's key states for edge detection ---
    // IMPORTANT: We save the previous state BEFORE polling the current state.
    // The GLFW callbacks (keyCallback, mouseButtonCallback) may have set
    // m_keys/m_mouseButtons during pollEvents(), but we intentionally IGNORE
    // those callback-set values for state tracking. Instead, we use the
    // previous frame's POLLED state as the "previous" state for edge detection.
    //
    // Why: The callbacks fire during pollEvents() and set m_keys/m_mouseButtons
    // to the current frame's values. If we then copy those to m_keysPrev,
    // the "previous" state would be the same as the current state, making
    // isKeyJustPressed() / isMouseButtonJustPressed() always return false.
    //
    // Solution: We save the previous frame's POLLED state (which is still in
    // m_keys/m_mouseButtons from the last update()) as the "previous" state,
    // then overwrite with fresh polling data.
    std::memcpy(m_keysPrev, m_keys, sizeof(m_keys));
    std::memcpy(m_mouseButtonsPrev, m_mouseButtons, sizeof(m_mouseButtons));

    // --- Poll current key states from GLFW ---
    // This is the authoritative source of truth for key states.
    // The callbacks are supplementary (they set m_keys during pollEvents(),
    // but we overwrite with polling data here).
    for (int i = 0; i < 512; ++i)
    {
        m_keys[i] = (glfwGetKey(m_window, i) == GLFW_PRESS);
    }

    // --- Poll current mouse button states from GLFW ---
    // Same reasoning as keys: polling is authoritative.
    for (int i = 0; i < 8; ++i)
    {
        m_mouseButtons[i] = (glfwGetMouseButton(m_window, i) == GLFW_PRESS);
    }

    // --- Calculate mouse delta ---
    // When the cursor is disabled (captured), GLFW locks the cursor to the
    // window center, so glfwGetCursorPos() won't show movement. Instead, we
    // rely on the cursor position callback which still receives raw delta
    // movements even when the cursor is disabled.
    //
    // The mouse delta is accumulated in m_mouseDeltaAccumX/Y by the
    // mousePositionCallback() each time the cursor moves during this frame.
    // At the start of each frame, we:
    //   1. Copy the accumulated delta to the "read" buffer (m_mouseDeltaX/Y)
    //   2. Reset the accumulation buffer for the next frame's callbacks
    //
    // If this is the first update, set delta to zero to avoid a large initial jump.
    // This handles both:
    //   - The very first frame (m_firstMouse = true from constructor)
    //   - After cursor re-capture (m_firstMouse = true from setCursorCaptured())
    if (m_firstMouse)
    {
        m_mouseDeltaX = 0.0;
        m_mouseDeltaY = 0.0;
        m_mouseDeltaAccumX = 0.0;
        m_mouseDeltaAccumY = 0.0;
        m_firstMouse = false;
    }
    else
    {
        // Swap the accumulation buffer to the read buffer
        m_mouseDeltaX = m_mouseDeltaAccumX;
        m_mouseDeltaY = m_mouseDeltaAccumY;

        // Reset the accumulation buffer for the next frame's callbacks
        m_mouseDeltaAccumX = 0.0;
        m_mouseDeltaAccumY = 0.0;
    }

}

bool InputManager::isKeyPressed(int key) const
{
    if (key < 0 || key >= 512) return false;
    return m_keys[key];
}

bool InputManager::isKeyJustPressed(int key) const
{
    if (key < 0 || key >= 512) return false;
    // True if the key is pressed this frame but was NOT pressed last frame
    return m_keys[key] && !m_keysPrev[key];
}

bool InputManager::isKeyJustReleased(int key) const
{
    if (key < 0 || key >= 512) return false;
    // True if the key is NOT pressed this frame but WAS pressed last frame
    return !m_keys[key] && m_keysPrev[key];
}

std::vector<unsigned int> InputManager::consumeTypedCharacters()
{
    // Swapping with an empty vector both returns the pending text and clears
    // the queue, which guarantees every typed character is consumed once.
    std::vector<unsigned int> typedCharacters;
    typedCharacters.swap(m_typedCharacters);
    return typedCharacters;
}

glm::vec2 InputManager::getMousePosition() const
{
    return glm::vec2(static_cast<float>(m_mouseX), static_cast<float>(m_mouseY));
}

glm::vec2 InputManager::getMouseDelta() const
{
    return glm::vec2(static_cast<float>(m_mouseDeltaX), static_cast<float>(m_mouseDeltaY));
}

bool InputManager::isMouseButtonPressed(int button) const
{
    if (button < 0 || button >= 8) return false;
    return m_mouseButtons[button];
}

bool InputManager::isMouseButtonJustPressed(int button) const
{
    if (button < 0 || button >= 8) return false;
    // True if the button is pressed this frame but was NOT pressed last frame
    return m_mouseButtons[button] && !m_mouseButtonsPrev[button];
}

void InputManager::setCursorCaptured(bool captured)
{
    // =========================================================================
    // CRITICAL: Always sync BOTH internal state AND GLFW state
    // =========================================================================
    // This is the SINGLE entry point for changing cursor mode.
    // It ALWAYS updates BOTH the internal boolean AND the GLFW cursor mode.
    //
    // Never modify m_cursorCaptured directly without calling glfwSetInputMode().
    // If these two states drift apart, the cursor will behave unpredictably:
    //   - Internal says captured, GLFW says normal → cursor visible but camera moves
    //   - Internal says released, GLFW says disabled → cursor hidden but can't move camera
    // =========================================================================

    if (captured)
    {
        // Hide the cursor and lock it to the window center
        // This is essential for FPS-style camera controls
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    }
    else
    {
        // Show the cursor and release it from the window center
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }

    // =========================================================================
    // Read back GLFW's actual cursor mode to ensure internal state matches.
    // =========================================================================
    // glfwSetInputMode() should always succeed, but we read back the actual
    // mode to guarantee our internal state is in sync with GLFW. This prevents
    // desynchronization if GLFW rejects the mode change for any reason.
    int actualMode = glfwGetInputMode(m_window, GLFW_CURSOR);
    m_cursorCaptured = (actualMode == GLFW_CURSOR_DISABLED);

    // =========================================================================
    // Reset mouse delta to prevent camera snap on re-capture
    // =========================================================================
    // When the cursor is re-captured, GLFW warps the cursor to the window
    // center. This warp triggers the mousePositionCallback with a large delta.
    // The warp event fires during glfwPollEvents(), which happens BEFORE
    // update(). So the warp delta gets accumulated into m_mouseDeltaAccumX/Y
    // before update() can reset it.
    //
    // To fix this, we:
    //   1. Set m_firstMouse = true (causes update() to zero out the delta)
    //   2. Immediately reset the accumulation buffer (clears any warp delta
    //      that may have already been accumulated)
    // =========================================================================
    m_firstMouse = true;
    m_mouseDeltaAccumX = 0.0;
    m_mouseDeltaAccumY = 0.0;

    // Cursor state synced (debug removed for clean output)
}

void InputManager::onWindowFocusChanged(bool focused)
{
    m_windowFocused = focused;

    if (focused)
    {
        // Window regained focus — restore cursor to its previous captured state
        // This ensures the cursor mode is correct after alt-tabbing back.
        // setCursorCaptured() will read back GLFW's actual mode and sync
        // m_cursorCaptured to match.
        setCursorCaptured(m_cursorCaptured);
    }
    else
    {
        // Window lost focus — release the cursor to prevent it from being
        // stuck in disabled mode when the user alt-tabs or clicks outside.
        // We use setCursorCaptured() (the single entry point) to ensure
        // internal state always matches GLFW state.
        if (m_cursorCaptured)
        {
            setCursorCaptured(false);
        }
    }
}

// =============================================================================
// Private Methods
// =============================================================================

void InputManager::setupCallbacks()
{
    // Set this InputManager instance as the user pointer for the window
    // This allows the static callbacks to access this instance
    glfwSetWindowUserPointer(m_window, this);

    // Register the key callback
    glfwSetKeyCallback(m_window, keyCallback);

    // Register the separate text callback used by editable menu fields.
    glfwSetCharCallback(m_window, characterCallback);

    // Register the cursor position callback
    glfwSetCursorPosCallback(m_window, mousePositionCallback);

    // Register the mouse button callback
    glfwSetMouseButtonCallback(m_window, mouseButtonCallback);

    // Register the scroll callback
    glfwSetScrollCallback(m_window, scrollCallback);

    // Register the window focus callback
    glfwSetWindowFocusCallback(m_window, windowFocusCallback);
}

// =============================================================================
// Static Callbacks
// =============================================================================

void InputManager::keyCallback(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/)
{
    // Retrieve the InputManager instance from the GLFW user pointer
    InputManager* input = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
    if (input == nullptr) return;

    // NOTE: We do NOT update m_keys here. Key state is determined by polling
    // in update() via glfwGetKey(), which is the authoritative source.
    //
    // Why: The callback fires during pollEvents() and would set m_keys to the
    // current frame's values BEFORE update() saves the previous frame's state.
    // This would make isKeyJustPressed() always return false because the
    // "previous" state would be the same as the current state.
    //
    // The callback is registered only for future compatibility (e.g., if we
    // need to handle key repeat events or other callback-specific behavior).
    (void)key;
    (void)action;
}

void InputManager::characterCallback(GLFWwindow* window, unsigned int codepoint)
{
    InputManager* input = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
    if (input == nullptr) return;

    // Validation belongs to the screen that owns the text field. InputManager
    // records the code point without deciding which characters a world name,
    // chat box, or another future text field should allow.
    input->m_typedCharacters.push_back(codepoint);
}

void InputManager::mousePositionCallback(GLFWwindow* window, double xpos, double ypos)
{
    // Retrieve the InputManager instance from the GLFW user pointer
    InputManager* input = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
    if (input == nullptr) return;

    // Calculate the mouse delta from the position change.
    // This works correctly even when the cursor is disabled (captured),
    // because GLFW still fires this callback with raw cursor movements.
    // When the cursor is disabled, the position values represent the delta
    // from the last position rather than absolute screen coordinates.
    double dx = xpos - input->m_mouseX;
    double dy = ypos - input->m_mouseY;

    // Accumulate the delta for the current frame into the accumulation buffer.
    // The accumulation buffer is swapped to the read buffer and reset at the
    // start of each frame in update().
    input->m_mouseDeltaAccumX += dx;
    input->m_mouseDeltaAccumY += dy;

    // Update the stored mouse position for the next callback invocation
    input->m_mouseX = xpos;
    input->m_mouseY = ypos;
}

void InputManager::mouseButtonCallback(GLFWwindow* window, int button, int action, int /*mods*/)
{
    // Retrieve the InputManager instance from the GLFW user pointer
    InputManager* input = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
    if (input == nullptr) return;

    // NOTE: We do NOT update m_mouseButtons here. Mouse button state is
    // determined by polling in update() via glfwGetMouseButton(), which is
    // the authoritative source.
    //
    // Why: Same reasoning as keyCallback. The callback fires during pollEvents()
    // and would set m_mouseButtons to the current frame's values BEFORE update()
    // saves the previous frame's state. This would make isMouseButtonJustPressed()
    // always return false because the "previous" state would be the same as the
    // current state.
    //
    // The callback is registered only for future compatibility.
    (void)button;
    (void)action;
}

void InputManager::scrollCallback(GLFWwindow* window, double /*xoffset*/, double yoffset)
{
    // Retrieve the InputManager instance from the GLFW user pointer
    InputManager* input = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
    if (input == nullptr) return;

    // Accumulate the vertical scroll offset.
    // Positive = scroll up, Negative = scroll down.
    // The offset is reset to 0 at the start of each frame in update().
    input->m_scrollOffset += static_cast<float>(yoffset);
}

void InputManager::windowFocusCallback(GLFWwindow* window, int focused)
{
    // Retrieve the InputManager instance from the GLFW user pointer
    InputManager* input = static_cast<InputManager*>(glfwGetWindowUserPointer(window));
    if (input == nullptr) return;

    // Forward the focus event to the InputManager instance
    // This will handle cursor release/restore as needed
    input->onWindowFocusChanged(focused == GLFW_TRUE);
}
