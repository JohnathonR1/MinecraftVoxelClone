// =============================================================================
// Window.h
// =============================================================================
// Purpose: Manages the GLFW window, OpenGL context, and window lifecycle.
//
// This class is responsible for:
//   1. Creating and configuring a GLFW window with an OpenGL 4.6 core profile
//   2. Initializing GLAD (OpenGL function pointer loader)
//   3. Managing the window's framebuffer size and aspect ratio
//   4. Handling window resize events via a callback
//   5. Providing access to the raw GLFWwindow pointer for input polling
//
// Why this class exists:
//   - Encapsulates all GLFW initialization and teardown in one place
//   - Provides a clean interface for the rest of the engine to interact with
//     the window without needing to know GLFW details
//   - Makes it easy to change windowing libraries later if needed
//   - Handles the critical OpenGL context creation and GLAD initialization
//
// How it communicates with other systems:
//   - The Renderer uses Window to get the framebuffer size for viewport setup
//   - The InputManager uses Window's getGLFWWindow() to poll input state
//   - The main game loop calls shouldClose() to determine when to exit
//   - Window resize callbacks can notify the Renderer of viewport changes
// =============================================================================

#pragma once

// Forward declare GLFWwindow to avoid including GLFW in headers
struct GLFWwindow;

/**
 * @class Window
 * @brief Manages the application window and OpenGL context.
 *
 * Handles window creation, OpenGL context initialization, and window
 * lifecycle management. Uses GLFW for cross-platform windowing.
 */
class Window
{
public:
    /**
     * @brief Construct a new Window object.
     *
     * @param width  The initial width of the window in screen coordinates.
     * @param height The initial height of the window in screen coordinates.
     * @param title  The title displayed in the window's title bar.
     */
    Window(int width, int height, const char* title);

    /**
     * @brief Destroy the Window object and clean up GLFW resources.
     *
     * Terminates GLFW and frees all associated resources.
     */
    ~Window();

    // Delete copy constructor and assignment operator to prevent copying
    // (GLFW windows have unique ownership semantics)
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Allow move semantics
    Window(Window&&) = default;
    Window& operator=(Window&&) = default;

    /**
     * @brief Check if the window has been requested to close.
     *
     * @return true if the close button has been pressed or glfwSetWindowShouldClose was called.
     * @return false if the window should continue running.
     */
    bool shouldClose() const;

    /**
     * @brief Swap the front and back buffers (double buffering).
     *
     * Call this at the end of each frame to display the rendered content.
     */
    void swapBuffers();

    /**
     * @brief Poll for pending window events (input, resize, etc.).
     *
     * This must be called each frame to process user input and window events.
     */
    void pollEvents();

    /**
     * @brief Get the current framebuffer size in pixels.
     *
     * On high-DPI displays, this may differ from the window size.
     *
     * @param width  [out] Will be set to the framebuffer width.
     * @param height [out] Will be set to the framebuffer height.
     */
    void getFramebufferSize(int& width, int& height) const;

    /**
     * @brief Get the raw GLFWwindow pointer.
     *
     * Used by InputManager and other systems that need direct GLFW access.
     *
     * @return GLFWwindow* Pointer to the underlying GLFW window.
     */
    GLFWwindow* getGLFWWindow() const;

    /**
     * @brief Get the window's current width in screen coordinates.
     *
     * @return int The window width.
     */
    int getWidth() const { return m_width; }

    /**
     * @brief Get the window's current height in screen coordinates.
     *
     * @return int The window height.
     */
    int getHeight() const { return m_height; }

private:
    /**
     * @brief Initialize GLFW library and create the window.
     *
     * Sets up the OpenGL context with version 4.6 core profile,
     * creates the window, and initializes GLAD.
     *
     * @param width  The desired window width.
     * @param height The desired window height.
     * @param title  The window title.
     */
    void initialize(int width, int height, const char* title);

    /**
     * @brief Static callback function for window resize events.
     *
     * Registered with GLFW to handle framebuffer resize events.
     * Updates the stored width and height when the window is resized.
     *
     * @param window The GLFWwindow that was resized.
     * @param width  The new framebuffer width.
     * @param height The new framebuffer height.
     */
    static void framebufferResizeCallback(GLFWwindow* window, int width, int height);

    // --- Member Variables ---

    GLFWwindow* m_window;   ///< Pointer to the GLFW window object
    int         m_width;    ///< Current window width in screen coordinates
    int         m_height;   ///< Current window height in screen coordinates
    const char* m_title;    ///< Window title text
};
