// =============================================================================
// Shader.cpp
// =============================================================================
// Implementation of the Shader class.
//
// This file handles:
//   - Reading shader source code from files
//   - Compiling vertex and fragment shaders
//   - Linking shaders into a complete program
//   - Setting uniform values of various types
//   - Error checking and reporting for compilation/linking failures
// =============================================================================

#include "Shader.h"

#include <glad/glad.h>

#include <iostream>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

// =============================================================================
// Constructor
// =============================================================================

Shader::Shader(const std::string& vertexPath, const std::string& fragmentPath)
    : m_programID(0)
{
    std::cout << "[Shader] Loading shaders..." << std::endl;
    std::cout << "[Shader]   Vertex:   " << vertexPath << std::endl;
    std::cout << "[Shader]   Fragment: " << fragmentPath << std::endl;

    // Step 1: Read shader source files
    std::string vertexSource   = readFile(vertexPath);
    std::string fragmentSource = readFile(fragmentPath);

    // Step 2: Compile individual shaders
    unsigned int vertexShaderID   = compileShader(GL_VERTEX_SHADER, vertexSource);
    unsigned int fragmentShaderID = compileShader(GL_FRAGMENT_SHADER, fragmentSource);

    // Step 3: Link shaders into a complete program
    m_programID = linkProgram(vertexShaderID, fragmentShaderID);

    // Step 4: Clean up individual shaders (they're now part of the program)
    glDeleteShader(vertexShaderID);
    glDeleteShader(fragmentShaderID);

    std::cout << "[Shader] Shader program created successfully (ID: " << m_programID << ")" << std::endl;
}

// =============================================================================
// Destructor
// =============================================================================

Shader::~Shader()
{
    if (m_programID != 0)
    {
        glDeleteProgram(m_programID);
        m_programID = 0;
    }
}

// =============================================================================
// Move Semantics
// =============================================================================

Shader::Shader(Shader&& other) noexcept
    : m_programID(other.m_programID)
{
    // Invalidate the source object so its destructor doesn't delete our program
    other.m_programID = 0;
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    if (this != &other)
    {
        // Delete our current program if we have one
        if (m_programID != 0)
        {
            glDeleteProgram(m_programID);
        }

        // Transfer ownership
        m_programID = other.m_programID;
        other.m_programID = 0;
    }
    return *this;
}

// =============================================================================
// Public Methods
// =============================================================================

void Shader::use() const
{
    glUseProgram(m_programID);
}

// =============================================================================
// Uniform Setters
// =============================================================================

void Shader::setMat4(const std::string& name, const glm::mat4& value) const
{
    glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, &value[0][0]);
}

void Shader::setMat3(const std::string& name, const glm::mat3& value) const
{
    glUniformMatrix3fv(getUniformLocation(name), 1, GL_FALSE, &value[0][0]);
}

void Shader::setVec4(const std::string& name, const glm::vec4& value) const
{
    glUniform4fv(getUniformLocation(name), 1, &value[0]);
}

void Shader::setVec3(const std::string& name, const glm::vec3& value) const
{
    glUniform3fv(getUniformLocation(name), 1, &value[0]);
}

void Shader::setVec2(const std::string& name, const glm::vec2& value) const
{
    glUniform2fv(getUniformLocation(name), 1, &value[0]);
}

void Shader::setFloat(const std::string& name, float value) const
{
    glUniform1f(getUniformLocation(name), value);
}

void Shader::setInt(const std::string& name, int value) const
{
    glUniform1i(getUniformLocation(name), value);
}

void Shader::setBool(const std::string& name, bool value) const
{
    glUniform1i(getUniformLocation(name), static_cast<int>(value));
}

// =============================================================================
// Private Methods
// =============================================================================

std::string Shader::readFile(const std::string& filePath) const
{
    std::ifstream file(filePath);
    if (!file.is_open())
    {
        throw std::runtime_error("[Shader] Failed to open shader file: " + filePath);
    }

    std::stringstream stream;
    stream << file.rdbuf();
    file.close();

    return stream.str();
}

unsigned int Shader::compileShader(unsigned int type, const std::string& source) const
{
    // Create the shader object
    unsigned int shaderID = glCreateShader(type);
    const char* sourceCStr = source.c_str();

    // Upload the source code to the shader object
    glShaderSource(shaderID, 1, &sourceCStr, nullptr);

    // Compile the shader
    glCompileShader(shaderID);

    // Check for compilation errors
    int success;
    glGetShaderiv(shaderID, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        // Get the error log length
        int logLength;
        glGetShaderiv(shaderID, GL_INFO_LOG_LENGTH, &logLength);

        // Get the error log
        std::string errorLog(logLength, '\0');
        glGetShaderInfoLog(shaderID, logLength, nullptr, &errorLog[0]);

        // Determine the shader type name for the error message
        const char* typeName = (type == GL_VERTEX_SHADER) ? "VERTEX" : "FRAGMENT";

        glDeleteShader(shaderID);

        throw std::runtime_error("[Shader] " + std::string(typeName) +
                                 " shader compilation failed:\n" + errorLog);
    }

    return shaderID;
}

unsigned int Shader::linkProgram(unsigned int vertexShaderID, unsigned int fragmentShaderID) const
{
    // Create the shader program
    unsigned int programID = glCreateProgram();

    // Attach the compiled shaders
    glAttachShader(programID, vertexShaderID);
    glAttachShader(programID, fragmentShaderID);

    // Link the program
    glLinkProgram(programID);

    // Check for linking errors
    int success;
    glGetProgramiv(programID, GL_LINK_STATUS, &success);
    if (!success)
    {
        // Get the error log length
        int logLength;
        glGetProgramiv(programID, GL_INFO_LOG_LENGTH, &logLength);

        // Get the error log
        std::string errorLog(logLength, '\0');
        glGetProgramInfoLog(programID, logLength, nullptr, &errorLog[0]);

        glDeleteProgram(programID);

        throw std::runtime_error("[Shader] Shader program linking failed:\n" + errorLog);
    }

    return programID;
}

int Shader::getUniformLocation(const std::string& name) const
{
    // Static cache to avoid repeated OpenGL calls for the same uniform
    // This is a simple optimization since uniform locations don't change
    static std::unordered_map<std::string, int> locationCache;

    // Check if we've already looked up this uniform
    auto it = locationCache.find(name);
    if (it != locationCache.end())
    {
        return it->second;
    }

    // Look up the uniform location
    int location = glGetUniformLocation(m_programID, name.c_str());
    if (location == -1)
    {
        // This is not necessarily an error - the uniform might be optimized out
        // if it's not used in the shader. We'll still cache the -1 to avoid
        // repeated lookups.
    }

    // Cache the result
    locationCache[name] = location;

    return location;
}
