// =============================================================================
// Shader.h
// =============================================================================
// Purpose: Compiles, links, and manages OpenGL shader programs.
//
// This class is responsible for:
//   1. Reading shader source code from files on disk
//   2. Compiling individual vertex and fragment shaders
//   3. Linking them into a complete shader program
//   4. Providing uniform setter methods for common types (mat4, vec3, float, int)
//   5. Activating (binding) the shader program for rendering
//   6. Proper cleanup of OpenGL shader resources
//
// Why this class exists:
//   - Encapsulates the complex OpenGL shader compilation pipeline
//   - Provides type-safe uniform setting with descriptive method names
//   - Handles shader compilation errors with informative error messages
//   - Makes it easy to add new shader programs later (geometry, tessellation, etc.)
//   - Centralizes shader resource management (RAII-style cleanup)
//
// How it communicates with other systems:
//   - The Renderer creates Shader objects and uses them during the render pass
//   - The Renderer calls uniform setters to pass camera matrices and other data
//   - The main game loop doesn't interact with Shader directly
// =============================================================================

#pragma once

#include <string>
#include <glm/glm.hpp>

/**
 * @class Shader
 * @brief Manages an OpenGL shader program.
 *
 * Handles the full lifecycle of an OpenGL shader program: loading source
 * from files, compiling, linking, binding, and cleanup.
 */
class Shader
{
public:
    /**
     * @brief Construct a new Shader program from vertex and fragment shader files.
     *
     * Reads the shader source files, compiles them, and links them into
     * a complete shader program. Prints compilation/linking errors to stderr.
     *
     * @param vertexPath   Path to the vertex shader source file.
     * @param fragmentPath Path to the fragment shader source file.
     */
    Shader(const std::string& vertexPath, const std::string& fragmentPath);

    /**
     * @brief Destroy the Shader program and free OpenGL resources.
     *
     * Deletes the OpenGL shader program object.
     */
    ~Shader();

    // Delete copy semantics (OpenGL objects cannot be copied)
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Allow move semantics
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    /**
     * @brief Activate (bind) this shader program for rendering.
     *
     * All subsequent draw calls will use this shader until another is bound.
     */
    void use() const;

    /**
     * @brief Get the OpenGL program ID.
     *
     * @return unsigned int The OpenGL handle for this shader program.
     */
    unsigned int getProgramID() const { return m_programID; }

    // =========================================================================
    // Uniform Setters
    // =========================================================================
    // These methods set uniform values in the shader program.
    // They require the shader to be bound (use() must be called first).
    // =========================================================================

    /**
     * @brief Set a mat4 (4x4 matrix) uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The matrix value to set.
     */
    void setMat4(const std::string& name, const glm::mat4& value) const;

    /**
     * @brief Set a mat3 (3x3 matrix) uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The matrix value to set.
     */
    void setMat3(const std::string& name, const glm::mat3& value) const;

    /**
     * @brief Set a vec4 (4-component vector) uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The vector value to set.
     */
    void setVec4(const std::string& name, const glm::vec4& value) const;

    /**
     * @brief Set a vec3 (3-component vector) uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The vector value to set.
     */
    void setVec3(const std::string& name, const glm::vec3& value) const;

    /**
     * @brief Set a vec2 (2-component vector) uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The vector value to set.
     */
    void setVec2(const std::string& name, const glm::vec2& value) const;

    /**
     * @brief Set a float uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The float value to set.
     */
    void setFloat(const std::string& name, float value) const;

    /**
     * @brief Set an integer uniform.
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The integer value to set.
     */
    void setInt(const std::string& name, int value) const;

    /**
     * @brief Set a boolean uniform (stored as int in GLSL).
     *
     * @param name  The uniform name as declared in the shader.
     * @param value The boolean value to set.
     */
    void setBool(const std::string& name, bool value) const;

private:
    /**
     * @brief Read the contents of a shader source file.
     *
     * @param filePath Path to the shader file.
     * @return std::string The contents of the file as a string.
     * @throws std::runtime_error if the file cannot be opened.
     */
    std::string readFile(const std::string& filePath) const;

    /**
     * @brief Compile a shader from source code.
     *
     * @param type       The OpenGL shader type (GL_VERTEX_SHADER or GL_FRAGMENT_SHADER).
     * @param source     The shader source code as a string.
     * @return unsigned int The OpenGL handle for the compiled shader.
     * @throws std::runtime_error if compilation fails.
     */
    unsigned int compileShader(unsigned int type, const std::string& source) const;

    /**
     * @brief Link compiled shaders into a complete shader program.
     *
     * @param vertexShaderID   Handle of the compiled vertex shader.
     * @param fragmentShaderID Handle of the compiled fragment shader.
     * @return unsigned int The OpenGL handle for the linked program.
     * @throws std::runtime_error if linking fails.
     */
    unsigned int linkProgram(unsigned int vertexShaderID, unsigned int fragmentShaderID) const;

    /**
     * @brief Get the location of a uniform variable.
     *
     * Caches the result to avoid repeated OpenGL calls for the same uniform.
     *
     * @param name The uniform name.
     * @return int The uniform location (-1 if the uniform is not active).
     */
    int getUniformLocation(const std::string& name) const;

    // --- Member Variables ---

    unsigned int m_programID;   ///< OpenGL handle for the shader program
};
