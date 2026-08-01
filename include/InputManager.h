// =============================================================================
// InputManager.h
// =============================================================================
// Purpose: Centralized input handling for keyboard and mouse.
//
// This class is responsible for:
//   1. Tracking which keys are currently pressed, held, or released
//   2. Tracking mouse cursor position and button states
//   3. Managing mouse capture (cursor locking for FPS-style camera)
//   4. Providing a clean, queryable interface for input state
//   5. Syncing internal state with GLFW cursor mode on every transition
//   6. Handling window focus changes to restore cursor mode
//
// Why this class exists:
//   - Decouples input handling from the rest of the engine
//   - Provides a single source of truth for input state each frame
//   - Makes it easy to implement input rebinding later
//   - Handles the complexity of GLFW callbacks internally
//   - Prevents other systems from needing to include GLFW headers
//
// How it communicates with other systems:
//   - The Camera queries InputManager for WASD keys and mouse movement
//   - The main game loop calls update() at the start of each frame
//   - Window provides the GLFWwindow pointer needed for input polling
//   - Uses GLFW callbacks registered during construction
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
// =============================================================================

#pragma once

// Forward declare GLFWwindow to avoid including GLFW in headers
struct GLFWwindow;

// Include GLM for vector types used in the public interface
#include <glm/glm.hpp>

#include <vector>

/**
 * @class InputManager
 * @brief Centralized input handling system.
 *
 * Tracks keyboard and mouse state each frame. Provides methods to query
 * whether keys are pressed, held, or released, and retrieves mouse
 * position and delta movement for camera control.
 */
class InputManager
{
public:
    /**
     * @brief Construct a new InputManager.
     *
     * @param window Pointer to the GLFWwindow to capture input from.
     */
    InputManager(GLFWwindow* window);

    /**
     * @brief Destroy the InputManager.
     */
    ~InputManager() = default;

    // Delete copy semantics (manages unique GLFW callback state)
    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    /**
     * @brief Update input state at the start of each frame.
     *
     * Must be called once per frame before any input queries.
     * Updates key state transitions and calculates mouse delta.
     */
    void update();

    /**
     * @brief Check if a key is currently held down.
     *
     * @param key GLFW key code (e.g., GLFW_KEY_W, GLFW_KEY_SPACE).
     * @return true if the key is currently pressed.
     */
    bool isKeyPressed(int key) const;

    /**
     * @brief Check if a key was just pressed this frame.
     *
     * Useful for single-shot actions like jumping or opening menus.
     *
     * @param key GLFW key code.
     * @return true if the key transitioned from released to pressed this frame.
     */
    bool isKeyJustPressed(int key) const;

    /**
     * @brief Check if a key was just released this frame.
     *
     * @param key GLFW key code.
     * @return true if the key transitioned from pressed to released this frame.
     */
    bool isKeyJustReleased(int key) const;

    /**
     * @brief Get the mouse cursor position in screen coordinates.
     *
     * @return glm::vec2 The current mouse position (x, y).
     */
    glm::vec2 getMousePosition() const;

    /**
     * @brief Get the mouse movement delta since the last frame.
     *
     * This is the primary method for FPS-style camera look controls.
     *
     * @return glm::vec2 The mouse delta (dx, dy).
     */
    glm::vec2 getMouseDelta() const;

    /**
     * @brief Check if a mouse button is currently held.
     *
     * @param button GLFW mouse button code (e.g., GLFW_MOUSE_BUTTON_LEFT).
     * @return true if the button is currently pressed.
     */
    bool isMouseButtonPressed(int button) const;

    /**
     * @brief Check if a mouse button was just pressed this frame.
     *
     * Useful for single-shot actions like block placement or mining.
     * Returns true only on the frame the button transitions from
     * released to pressed.
     *
     * @param button GLFW mouse button code (e.g., GLFW_MOUSE_BUTTON_LEFT).
     * @return true if the button was just pressed this frame.
     */
    bool isMouseButtonJustPressed(int button) const;

    /**
     * @brief Enable or disable mouse cursor capture.
     *
     * When captured, the cursor is hidden and locked to the window center,
     * which is essential for FPS-style camera controls.
     *
     * This is the SINGLE entry point for changing cursor mode. It ALWAYS
     * updates BOTH the internal boolean state AND the GLFW cursor mode.
     * Never modify m_cursorCaptured directly without calling glfwSetInputMode().
     *
     * @param captured true to capture the cursor, false to release it.
     */
    void setCursorCaptured(bool captured);

    /**
     * @brief Check if the mouse cursor is currently captured.
     *
     * @return true if the cursor is captured (hidden and locked).
     */
    bool isCursorCaptured() const { return m_cursorCaptured; }

    /**
     * @brief Consume the accumulated scroll wheel offset since the last frame.
     *
     * Positive = scroll up, Negative = scroll down.
     * Returns the current offset AND resets it to 0.
     * This ensures the offset is consumed exactly once per frame.
     *
     * @return float The accumulated scroll wheel offset.
     */
    float consumeScrollOffset() { float v = m_scrollOffset; m_scrollOffset = 0.0f; return v; }

    /**
     * @brief Consume text characters received since the previous call.
     *
     * GLFW reports text separately from physical key presses so Shift,
     * Caps Lock, and keyboard layouts are handled correctly. The returned
     * Unicode code points are removed from the internal queue exactly once.
     *
     * @return Characters typed since the queue was last consumed.
     */
    std::vector<unsigned int> consumeTypedCharacters();

    /**
     * @brief Called when the window gains or loses focus.
     *
     * When the window loses focus, the cursor is automatically released
     * to prevent the cursor from being stuck in disabled mode.
     * When the window regains focus, the cursor is restored to its
     * previous captured state.
     *
     * This is called by the Window class's focus callback.
     *
     * @param focused true if the window gained focus, false if it lost focus.
     */
    void onWindowFocusChanged(bool focused);

private:
    /**
     * @brief Register GLFW callbacks for keyboard and mouse input.
     *
     * Sets up static callbacks that forward events to this InputManager instance.
     */
    void setupCallbacks();

    /**
     * @brief Static GLFW key callback.
     *
     * Called by GLFW whenever a key is pressed, repeated, or released.
     *
     * @param window The window that received the event.
     * @param key    The keyboard key that was pressed or released.
     * @param scancode The system-specific scancode of the key.
     * @param action GLFW_PRESS, GLFW_RELEASE, or GLFW_REPEAT.
     * @param mods   Bit field describing which modifier keys were held.
     */
    static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);

    /**
     * @brief Static GLFW text character callback.
     *
     * Called for printable text input. Physical controls such as Enter,
     * Escape, and Backspace continue to use the normal key-state API.
     *
     * @param window    The window that received the text.
     * @param codepoint Unicode code point produced by the keyboard layout.
     */
    static void characterCallback(GLFWwindow* window, unsigned int codepoint);

    /**
     * @brief Static GLFW cursor position callback.
     *
     * Called by GLFW whenever the mouse cursor moves.
     *
     * @param window The window that received the event.
     * @param xpos   The new cursor x-coordinate.
     * @param ypos   The new cursor y-coordinate.
     */
    static void mousePositionCallback(GLFWwindow* window, double xpos, double ypos);

    /**
     * @brief Static GLFW mouse button callback.
     *
     * Called by GLFW whenever a mouse button is pressed or released.
     *
     * @param window The window that received the event.
     * @param button The mouse button that was pressed or released.
     * @param action GLFW_PRESS or GLFW_RELEASE.
     * @param mods   Bit field describing which modifier keys were held.
     */
    static void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods);

    /**
     * @brief Static GLFW scroll callback.
     *
     * Called by GLFW when the mouse scroll wheel is used.
     * Accumulates the scroll offset for querying in the game loop.
     *
     * @param window The window that received the event.
     * @param xoffset The horizontal scroll offset.
     * @param yoffset The vertical scroll offset.
     */
    static void scrollCallback(GLFWwindow* window, double xoffset, double yoffset);

    /**
     * @brief Static GLFW window focus callback.
     *
     * Called by GLFW when the window gains or loses focus.
     * Forwards the event to the InputManager instance via onWindowFocusChanged().
     *
     * @param window  The window that received the event.
     * @param focused GLFW_TRUE if the window gained focus, GLFW_FALSE otherwise.
     */
    static void windowFocusCallback(GLFWwindow* window, int focused);

    // --- Member Variables ---

    GLFWwindow* m_window;           ///< Pointer to the GLFW window for input polling

    // Keyboard state arrays (GLFW supports up to GLFW_KEY_LAST keys)
    bool m_keys[512];               ///< Current key state (true = pressed this frame)
    bool m_keysPrev[512];           ///< Previous frame key state (for edge detection)

    // Text entered through GLFW's character callback. Menu code consumes this
    // queue once per frame so characters cannot leak into a later text field.
    std::vector<unsigned int> m_typedCharacters;

    // Mouse state
    double m_mouseX;                ///< Current mouse X position (updated by callback)
    double m_mouseY;                ///< Current mouse Y position (updated by callback)
    double m_mouseDeltaAccumX;      ///< Accumulated mouse X delta (written by callback, read in update)
    double m_mouseDeltaAccumY;      ///< Accumulated mouse Y delta (written by callback, read in update)
    double m_mouseDeltaX;           ///< Mouse X movement since last frame (read by game code)
    double m_mouseDeltaY;           ///< Mouse Y movement since last frame (read by game code)
    bool   m_firstMouse;            ///< Flag for first mouse update (avoids large initial delta)

    // Mouse button state
    bool m_mouseButtons[8];         ///< Current mouse button state
    bool m_mouseButtonsPrev[8];     ///< Previous frame mouse button state

    bool m_cursorCaptured;          ///< Whether the cursor is currently captured (internal state)
    bool m_windowFocused;           ///< Whether the window currently has focus

    // Scroll wheel state
    float m_scrollOffset;           ///< Accumulated scroll wheel offset (reset each frame)
};
