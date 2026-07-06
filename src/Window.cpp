// =============================================================================
// Window.cpp
// =============================================================================
// Purpose: Manages the GLFW window, OpenGL context, and window lifecycle.
//
// This class is responsible for:
//   1. Creating and configuring the GLFW window
//   2. Initializing GLAD (OpenGL function pointer loading)
//   3. Configuring OpenGL state (viewport, depth testing, etc.)
//   4. Managing the window event loop lifecycle
//   5. Handling window resize events
//
// Why this class exists:
//   - Encapsulates all GLFW initialization and teardown
//   - Ensures GLAD is initialized in the correct order (after GLFW context creation)
//   - Provides a clean interface for the rest of the engine
//   - Handles window-close requests and framebuffer resize
//
// How it communicates with other systems:
//   - Provides the GLFWwindow* to InputManager for input handling
//   - Provides the GLFWwindow* to the main loop for swap buffers
//   - The Renderer uses the window for viewport dimensions
// =============================================================================

// IMPORTANT: GLAD must be included BEFORE GLFW.
// GLAD provides the OpenGL function pointers that GLFW needs.
// Including GLFW before GLAD would cause OpenGL header conflicts.
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Window.h"
#include <iostream>
#include <stdexcept>

// =============================================================================
// Constructor
// =============================================================================
Window::Window(int width, int height, const char* title)
    : m_window(nullptr)
    , m_width(width)
    , m_height(height)
    , m_title(title)
{
    // Attempt to create the window; throws on failure
    initialize(width, height, title);
}

// =============================================================================
// Destructor
// =============================================================================
Window::~Window()
{
    // Clean up GLFW resources
    if (m_window)
    {
        glfwDestroyWindow(m_window);
    }
    glfwTerminate();
}

// =============================================================================
// Initialization
// =============================================================================
void Window::initialize(int width, int height, const char* title)
{
    std::cout << "[Window] Initializing GLFW..." << std::endl;

    // --- Initialize GLFW ---
    if (!glfwInit())
    {
        throw std::runtime_error("[Window] Failed to initialize GLFW!");
    }

    // --- Configure GLFW for OpenGL 4.6 Core Profile ---
    // These hints must be set BEFORE window creation
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);      // OpenGL 4.6 major version
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);      // OpenGL 4.6 minor version
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);  // Core profile (no deprecated functions)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);         // Forward compatible
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);                      // Allow window resizing
    glfwWindowHint(GLFW_SAMPLES, 4);                                // 4x MSAA for smoother edges

    // --- Create Window ---
    m_window = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!m_window)
    {
        glfwTerminate();
        throw std::runtime_error("[Window] Failed to create GLFW window!");
    }

    // Make the OpenGL context current on this thread
    glfwMakeContextCurrent(m_window);

    // Enable v-sync (1 = on, 0 = off)
    glfwSwapInterval(0);

    std::cout << "[Window] GLFW window created successfully." << std::endl;

    // --- Initialize GLAD ---
    // GLAD loads OpenGL function pointers from the driver.
    // This MUST happen after the OpenGL context is made current.
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        throw std::runtime_error("[Window] Failed to initialize GLAD!");
    }

    std::cout << "[Window] GLAD initialized successfully." << std::endl;

    // --- Print OpenGL Info ---
    std::cout << "[Window] OpenGL Vendor:   " << glGetString(GL_VENDOR) << std::endl;
    std::cout << "[Window] OpenGL Renderer: " << glGetString(GL_RENDERER) << std::endl;
    std::cout << "[Window] OpenGL Version:  " << glGetString(GL_VERSION) << std::endl;

    // --- Set Framebuffer Resize Callback ---
    // This ensures the viewport updates when the window is resized
    glfwSetFramebufferSizeCallback(m_window, framebufferResizeCallback);

    // --- Configure OpenGL State ---
    // Set the viewport to cover the entire window
    glViewport(0, 0, width, height);

    // Enable depth testing - essential for 3D rendering
    // Without this, faces render in draw order instead of depth order
    glEnable(GL_DEPTH_TEST);

    // Use LESS for depth comparison (default is LESS)
    // This means a fragment passes if its depth is less than the stored depth
    glDepthFunc(GL_LESS);

    // Enable back-face culling for performance
    // Triangles facing away from the camera are not rendered
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    // Enable MSAA (multisample anti-aliasing) for smoother edges
    glEnable(GL_MULTISAMPLE);
}

// =============================================================================
// Window State Queries
// =============================================================================
bool Window::shouldClose() const
{
    return glfwWindowShouldClose(m_window);
}

void Window::swapBuffers()
{
    glfwSwapBuffers(m_window);
}

void Window::pollEvents()
{
    glfwPollEvents();
}

void Window::getFramebufferSize(int& width, int& height) const
{
    glfwGetFramebufferSize(m_window, &width, &height);
}

GLFWwindow* Window::getGLFWWindow() const
{
    return m_window;
}

// =============================================================================
// Static Callback: Framebuffer Resize
// =============================================================================
void Window::framebufferResizeCallback(GLFWwindow* window, int width, int height)
{
    // Update the viewport to match the new window dimensions
    glViewport(0, 0, width, height);

    std::cout << "[Window] Resized to: " << width << "x" << height << std::endl;
}
