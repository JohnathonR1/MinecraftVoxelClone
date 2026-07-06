// =============================================================================
// Renderer.cpp
// =============================================================================
// Implementation of the Renderer class.
//
// This file handles:
//   - OpenGL state initialization (depth testing, face culling, clear color)
//   - Shader program loading and management
//   - Per-frame matrix updates (view, projection)
//   - Draw call issuance for chunk meshes
//   - Face highlight overlay (single quad on targeted block face)
//   - Ghost block preview (semi-transparent cube at placement position)
//   - Crosshair overlay rendering
//   - Fog uniform updates for depth perception
//   - Resource cleanup
// =============================================================================

#include "Renderer.h"
#include "Window.h"
#include "Camera.h"
#include "Shader.h"
#include "ChunkMesh.h"
#include "BlockTextureAtlas.h"
#include "AtlasData.h"

#include <glad/glad.h>

#include <iostream>
#include <string>
#include <vector>
#include <cmath>

// =============================================================================
// FPS Counter Shader Source (embedded as raw strings)
// =============================================================================
// These minimal shaders render a textured quad in NDC space for the FPS
// counter. The vertex shader takes NDC positions and UV coordinates, and
// the fragment shader samples a bitmap font texture, outputting white text
// with a black background (which is made transparent via alpha testing).
//
// The texture is a simple bitmap font atlas containing digits 0-9.
// =============================================================================

static const char* FPS_VERTEX_SHADER = R"(
#version 460 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
void main()
{
    gl_Position = vec4(aPosition, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)";

static const char* FPS_FRAGMENT_SHADER = R"(
#version 460 core
in vec2 vTexCoord;
layout(location = 0) out vec4 fColor;
uniform sampler2D uFontTexture;
void main()
{
    // Sample the bitmap font texture
    // White pixels (text) are rendered as white, black pixels (background)
    // are discarded via alpha testing (alpha < 0.5 = transparent)
    vec4 texel = texture(uFontTexture, vTexCoord);
    float alpha = texel.r;  // Font texture is grayscale, use red channel
    if (alpha < 0.5) discard;
    fColor = vec4(1.0, 1.0, 1.0, 1.0);  // White text
}
)";

// =============================================================================
// Crosshair Shader Source (embedded as raw strings)
// =============================================================================

// These are minimal shaders for rendering the 2D crosshair overlay.
// They use NDC coordinates directly (no model/view/projection matrices).
//
// The vertex shader takes positions in NDC (-1 to 1) and passes them through.
// The fragment shader outputs a solid white color with full opacity.
//
// We embed these as strings to avoid needing separate shader files for such
// a simple overlay. The crosshair is rendered as GL_LINES, so no indices
// are needed.
// =============================================================================

static const char* CROSSHAIR_VERTEX_SHADER = R"(
#version 460 core
layout(location = 0) in vec2 aPosition;
void main()
{
    gl_Position = vec4(aPosition, 0.0, 1.0);
}
)";

static const char* CROSSHAIR_FRAGMENT_SHADER = R"(
#version 460 core
layout(location = 0) out vec4 fColor;
void main()
{
    // White crosshair with full opacity
    fColor = vec4(1.0, 1.0, 1.0, 1.0);
}
)";

// =============================================================================
// Overlay Shader Source (face highlight + ghost block)
// =============================================================================
// This shader is used for rendering the face highlight quad and the ghost
// block preview. It supports alpha blending and takes a color uniform.
//
// The vertex shader transforms positions using the standard MVP matrices
// (same as the main shader) but does NOT use vertex colors.
//
// The fragment shader outputs a uniform color with alpha for transparency.
// =============================================================================

static const char* OVERLAY_VERTEX_SHADER = R"(
#version 460 core
layout(location = 0) in vec3 aPosition;
uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
void main()
{
    gl_Position = uProjection * uView * uModel * vec4(aPosition, 1.0);
}
)";

static const char* OVERLAY_FRAGMENT_SHADER = R"(
#version 460 core
layout(location = 0) out vec4 fColor;
uniform vec4 uColor;
void main()
{
    fColor = uColor;
}
)";

// =============================================================================
// Helper: Compile a shader from source string
// =============================================================================

/**
 * @brief Compile a shader from a source string.
 *
 * This is a minimal helper used only for the crosshair and overlay shaders.
 * The main Shader class handles file-based shaders.
 *
 * @param type The OpenGL shader type (GL_VERTEX_SHADER or GL_FRAGMENT_SHADER).
 * @param source The shader source code as a string.
 * @return unsigned int The OpenGL handle for the compiled shader.
 */
static unsigned int compileShaderFromSource(unsigned int type, const std::string& source)
{
    unsigned int shaderID = glCreateShader(type);
    const char* sourceCStr = source.c_str();
    glShaderSource(shaderID, 1, &sourceCStr, nullptr);
    glCompileShader(shaderID);

    // Check for compilation errors
    int success;
    glGetShaderiv(shaderID, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        int logLength;
        glGetShaderiv(shaderID, GL_INFO_LOG_LENGTH, &logLength);
        std::string errorLog(logLength, '\0');
        glGetShaderInfoLog(shaderID, logLength, nullptr, &errorLog[0]);
        std::cerr << "[Renderer] Shader compilation failed:\n" << errorLog << std::endl;
        glDeleteShader(shaderID);
        return 0;
    }

    return shaderID;
}

/**
 * @brief Link a shader program from vertex and fragment shaders.
 *
 * @param vertexShaderID   Handle of the compiled vertex shader.
 * @param fragmentShaderID Handle of the compiled fragment shader.
 * @return unsigned int The OpenGL handle for the linked program, or 0 on failure.
 */
static unsigned int linkShaderProgram(unsigned int vertexShaderID, unsigned int fragmentShaderID)
{
    unsigned int programID = glCreateProgram();
    glAttachShader(programID, vertexShaderID);
    glAttachShader(programID, fragmentShaderID);
    glLinkProgram(programID);

    // Check for linking errors
    int success;
    glGetProgramiv(programID, GL_LINK_STATUS, &success);
    if (!success)
    {
        int logLength;
        glGetProgramiv(programID, GL_INFO_LOG_LENGTH, &logLength);
        std::string errorLog(logLength, '\0');
        glGetProgramInfoLog(programID, logLength, nullptr, &errorLog[0]);
        std::cerr << "[Renderer] Shader linking failed:\n" << errorLog << std::endl;
        glDeleteProgram(programID);
        return 0;
    }

    return programID;
}

// =============================================================================
// Constructor / Destructor
// =============================================================================

Renderer::Renderer(Window* window)
    : m_shader(nullptr)
    , m_window(window)
    , m_crosshairVAO(0)
    , m_crosshairVBO(0)
    , m_crosshairShader(0)
    , m_overlayShader(0)
    , m_ghostVAO(0)
    , m_ghostVBO(0)
    , m_ghostIndexCount(0)
    , m_fpsVAO(0)
    , m_fpsVBO(0)
    , m_fpsShader(0)
    , m_fpsFontTexture(0)
    , m_lastView(1.0f)
    , m_lastProjection(1.0f)
{
}


Renderer::~Renderer()
{
    delete m_shader;
    m_shader = nullptr;

    destroyCrosshair();
    destroyOverlayShader();
    destroyGhostBlock();
    destroyTextureAtlas();
    destroyFPS();

    std::cout << "[Renderer] Cleanup complete." << std::endl;
}


// =============================================================================
// Initialization
// =============================================================================

bool Renderer::initialize()
{
    std::cout << "[Renderer] Initializing OpenGL state..." << std::endl;

    // --- Set the clear color (background color) ---
    // A dark blue-gray color that provides good contrast for the terrain
    // This is also used as the fog color for distance fog
    glClearColor(0.4f, 0.6f, 0.8f, 1.0f);

    // --- Enable depth testing ---
    // This ensures that fragments closer to the camera occlude fragments
    // that are farther away. Essential for correct 3D rendering.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);  // Default depth function: pass if fragment depth < stored depth

    // --- Enable face culling ---
    // Triangles facing away from the camera are not drawn.
    // This is an optimization that roughly halves the number of triangles rendered.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);   // Cull back faces
    glFrontFace(GL_CCW);   // Counter-clockwise winding = front face

    // --- Enable blending for transparent overlays ---
    // Standard alpha blending: src_alpha * src_color + (1 - src_alpha) * dst_color
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // --- Enable multisampling ---
    // Smooths out jagged edges on geometry
    glEnable(GL_MULTISAMPLE);

    // --- Set the viewport ---
    int fbWidth, fbHeight;
    m_window->getFramebufferSize(fbWidth, fbHeight);
    glViewport(0, 0, fbWidth, fbHeight);

    // --- Load the main shader program ---
    try
    {
        // Shader files are expected to be in a "shaders/" subdirectory
        // relative to the working directory (set by CMake to the build directory)
        m_shader = new Shader("shaders/vertex.glsl", "shaders/fragment.glsl");
    }
    catch (const std::exception& e)
    {
        std::cerr << "[Renderer] Failed to load shaders: " << e.what() << std::endl;
        return false;
    }

    // --- Initialize the overlay shader ---
    initOverlayShader();

    // --- Initialize the ghost block ---
    initGhostBlock();

    // --- Initialize the crosshair ---
    initCrosshair();

    // --- Initialize the texture atlas ---
    if (!initTextureAtlas())
    {
        std::cerr << "[Renderer] Failed to initialize texture atlas!" << std::endl;
        // Continue without texture - blocks will appear black/magenta
    }

    // --- Initialize the FPS counter ---
    initFPS();

    std::cout << "[Renderer] Initialization complete." << std::endl;
    return true;

}

// =============================================================================
// Per-Frame Rendering
// =============================================================================

void Renderer::clear()
{
    // Clear both the color buffer (pixels) and the depth buffer (z-buffer)
    // This must be called ONCE per frame before any renderMesh() calls.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::renderMesh(const Camera* camera, const ChunkMesh* mesh, const glm::vec3& visualBobOffset)
{
    // If no mesh is provided, there's nothing to render
    if (mesh == nullptr || !mesh->isValid())
    {
        return;
    }

    // --- Bind the shader program ---
    m_shader->use();

    // --- Set up the Model matrix ---
    // The chunk mesh vertices are already in world space (absolute coordinates
    // within the chunk), so the model matrix is the identity matrix.
    glm::mat4 model = glm::mat4(1.0f);

    // --- Compute the Visual Camera Position ---
    // The camera's stored position is the physics position (stable, no bob).
    // We add the visual bob offset to get the rendered camera position.
    // This ensures the bob is a purely visual effect that does NOT affect
    // physics, collision, chunk streaming, or block interaction raycasts.
    glm::vec3 physicsPos = camera->getPosition();
    glm::vec3 visualPos  = physicsPos + visualBobOffset;

    // --- Set up the View matrix ---
    // The view matrix transforms from world space to camera space.
    // We use the VISUAL camera position (with bob offset) so the rendered
    // view follows the head bob. The Camera's stored position is NOT modified.
    m_lastView = glm::lookAt(visualPos, visualPos + camera->getForward(), camera->getUp());

    // --- Set up the Projection matrix ---
    // The projection matrix transforms from view space to clip space.
    int fbWidth, fbHeight;
    m_window->getFramebufferSize(fbWidth, fbHeight);
    float aspectRatio = static_cast<float>(fbWidth) / static_cast<float>(fbHeight);
    m_lastProjection = camera->getProjectionMatrix(aspectRatio);

    // --- Upload uniforms to the shader ---
    m_shader->setMat4("uModel",      model);
    m_shader->setMat4("uView",       m_lastView);
    m_shader->setMat4("uProjection", m_lastProjection);

    // --- Upload fog uniforms for depth perception ---
    m_shader->setVec3("uCameraPos", visualPos);
    m_shader->setVec3("uFogColor", glm::vec3(0.4f, 0.6f, 0.8f));  // Sky blue
    m_shader->setFloat("uFogDensity", 0.008f);  // Subtle fog that builds with distance

    // --- Bind the texture atlas ---
    // Bind the atlas texture to texture unit 0
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_atlasTexture);

    // Set the sampler uniform to texture unit 0
    m_shader->setInt("uAtlas", 0);

    // --- Render the chunk mesh ---
    mesh->render();
}

// =============================================================================
// Face Highlight Rendering
// =============================================================================

void Renderer::renderFaceHighlight(int blockX, int blockY, int blockZ, const glm::ivec3& faceNormal)
{
    if (m_overlayShader == 0)
    {
        return;  // Overlay shader not initialized
    }

    // --- Determine the face quad vertices ---
    // The face is a unit square on the surface of a unit cube at (blockX, blockY, blockZ).
    // We offset the quad slightly (0.001 units) from the block face to prevent z-fighting.
    constexpr float OFFSET = 0.001f;

    float fx = static_cast<float>(blockX);
    float fy = static_cast<float>(blockY);
    float fz = static_cast<float>(blockZ);

    // The two tangent axes (the axes perpendicular to the normal)
    int axis1, axis2;
    if (faceNormal.x != 0)
    {
        axis1 = 1;  // Y axis
        axis2 = 2;  // Z axis
    }
    else if (faceNormal.y != 0)
    {
        axis1 = 0;  // X axis
        axis2 = 2;  // Z axis
    }
    else
    {
        axis1 = 0;  // X axis
        axis2 = 1;  // Y axis
    }

    // Build the 4 corners of the face quad
    // The face is on the surface of the unit cube, offset by OFFSET in the normal direction
    glm::vec3 basePos(
        fx + (faceNormal.x > 0 ? 1.0f : 0.0f) + static_cast<float>(faceNormal.x) * OFFSET,
        fy + (faceNormal.y > 0 ? 1.0f : 0.0f) + static_cast<float>(faceNormal.y) * OFFSET,
        fz + (faceNormal.z > 0 ? 1.0f : 0.0f) + static_cast<float>(faceNormal.z) * OFFSET
    );

    // The 4 corners of the face quad (counter-clockwise winding for front face)
    glm::vec3 axis1Vec(0.0f), axis2Vec(0.0f);
    axis1Vec[axis1] = 1.0f;
    axis2Vec[axis2] = 1.0f;

    glm::vec3 c0 = basePos;
    glm::vec3 c1 = basePos + axis1Vec;
    glm::vec3 c2 = basePos + axis1Vec + axis2Vec;
    glm::vec3 c3 = basePos + axis2Vec;

    // Two triangles forming the quad: (c0, c1, c2) and (c0, c2, c3)
    float quadVertices[] = {
        c0.x, c0.y, c0.z,
        c1.x, c1.y, c1.z,
        c2.x, c2.y, c2.z,

        c0.x, c0.y, c0.z,
        c2.x, c2.y, c2.z,
        c3.x, c3.y, c3.z
    };

    // --- Save current state ---
    GLint previousVAO;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVAO);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);

    // --- Use the overlay shader ---
    glUseProgram(m_overlayShader);

    // --- Set up MVP matrices ---
    // Model = identity (vertices are in world space)
    glm::mat4 model = glm::mat4(1.0f);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &m_lastView[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &m_lastProjection[0][0]);

    // --- Set the highlight color ---
    // Bright cyan with ~0.4 alpha for a subtle but visible highlight
    glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 0.0f, 1.0f, 1.0f, 0.4f);

    // --- Create temporary VAO/VBO for the face quad ---
    unsigned int faceVAO, faceVBO;
    glGenVertexArrays(1, &faceVAO);
    glGenBuffers(1, &faceVBO);

    glBindVertexArray(faceVAO);
    glBindBuffer(GL_ARRAY_BUFFER, faceVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STREAM_DRAW);

    // Position attribute (location 0) - vec3
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // --- Disable face culling so the quad is visible from both sides ---
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Draw the face quad ---
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // --- Restore face culling ---
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);

    // --- Clean up temporary resources ---
    glDeleteBuffers(1, &faceVBO);
    glDeleteVertexArrays(1, &faceVAO);

    // --- Restore previous VAO ---
    glBindVertexArray(static_cast<unsigned int>(previousVAO));
}

// =============================================================================
// Ghost Block Rendering
// =============================================================================

void Renderer::renderGhostBlock(int blockX, int blockY, int blockZ)
{
    if (m_overlayShader == 0 || m_ghostVAO == 0)
    {
        return;  // Resources not initialized
    }

    // --- Save current state ---
    GLint previousVAO;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVAO);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);

    // --- Use the overlay shader ---
    glUseProgram(m_overlayShader);

    // --- Set up the Model matrix ---
    // Translate the unit cube to the block position.
    glm::mat4 model = glm::translate(glm::mat4(1.0f),
        glm::vec3(static_cast<float>(blockX),
                  static_cast<float>(blockY),
                  static_cast<float>(blockZ)));
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &m_lastView[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &m_lastProjection[0][0]);

    // --- Set the ghost block color ---
    // Light gray with ~0.3 alpha for a subtle ghost effect
    glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 0.7f, 0.7f, 0.7f, 0.3f);

    // --- Disable depth writing so the ghost block doesn't occlude other geometry ---
    // Depth testing is still enabled so the ghost block is hidden behind
    // solid geometry, but it doesn't write to the depth buffer so it won't
    // affect subsequent rendering.
    glDepthMask(GL_FALSE);

    // --- Disable face culling so the ghost block is visible from all angles ---
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Bind the ghost block VAO ---
    glBindVertexArray(m_ghostVAO);

    // --- Draw the ghost block ---
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(m_ghostIndexCount), GL_UNSIGNED_INT, (void*)0);

    // --- Restore face culling ---
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);

    // --- Restore depth writing ---
    glDepthMask(GL_TRUE);

    // --- Restore previous VAO ---
    glBindVertexArray(static_cast<unsigned int>(previousVAO));
}

// =============================================================================
// Crosshair Rendering
// =============================================================================

void Renderer::renderCrosshair()
{
    // --- Save current OpenGL state ---
    // We need to temporarily disable depth testing so the crosshair is always
    // rendered on top of the 3D scene, regardless of what geometry is behind it.
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Use the crosshair shader ---
    glUseProgram(m_crosshairShader);

    // --- Bind the crosshair VAO ---
    glBindVertexArray(m_crosshairVAO);

    // --- Draw the crosshair as two perpendicular lines ---
    // The crosshair consists of 4 line segments (2 lines, each with 2 endpoints):
    //   - Horizontal line: left to right
    //   - Vertical line:   top to bottom
    // Each line is drawn as GL_LINES (2 vertices per line).
    glDrawArrays(GL_LINES, 0, 4);

    // --- Unbind VAO ---
    glBindVertexArray(0);

    // --- Restore OpenGL state ---
    if (depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
}

// =============================================================================
// Overlay Shader Initialization
// =============================================================================

void Renderer::initOverlayShader()
{
    // --- Compile the overlay shader ---
    unsigned int vertexShader = compileShaderFromSource(GL_VERTEX_SHADER, OVERLAY_VERTEX_SHADER);
    unsigned int fragmentShader = compileShaderFromSource(GL_FRAGMENT_SHADER, OVERLAY_FRAGMENT_SHADER);

    if (vertexShader == 0 || fragmentShader == 0)
    {
        std::cerr << "[Renderer] Failed to compile overlay shaders!" << std::endl;
        return;
    }

    // Link the shader program
    m_overlayShader = linkShaderProgram(vertexShader, fragmentShader);

    // Clean up individual shaders (they're now part of the program)
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    if (m_overlayShader == 0)
    {
        std::cerr << "[Renderer] Overlay shader initialization failed!" << std::endl;
        return;
    }

    std::cout << "[Renderer] Overlay shader initialized." << std::endl;
}

void Renderer::destroyOverlayShader()
{
    if (m_overlayShader != 0)
    {
        glDeleteProgram(m_overlayShader);
        m_overlayShader = 0;
    }
}

// =============================================================================
// Ghost Block Initialization
// =============================================================================

void Renderer::initGhostBlock()
{
    // --- Define a unit cube mesh (8 vertices, 36 indices) ---
    // The cube spans from (0,0,0) to (1,1,1).
    // Each face is 2 triangles (6 indices).
    // 8 unique vertices + 36 indices (12 triangles)
    float indexedVertices[] = {
        // 8 corners of the cube
        0.0f, 0.0f, 0.0f,  // 0: bottom-back-left
        1.0f, 0.0f, 0.0f,  // 1: bottom-back-right
        1.0f, 1.0f, 0.0f,  // 2: top-back-right
        0.0f, 1.0f, 0.0f,  // 3: top-back-left
        0.0f, 0.0f, 1.0f,  // 4: bottom-front-left
        1.0f, 0.0f, 1.0f,  // 5: bottom-front-right
        1.0f, 1.0f, 1.0f,  // 6: top-front-right
        0.0f, 1.0f, 1.0f   // 7: top-front-left
    };

    unsigned int indices[] = {
        // Front face (+Z)
        4, 5, 6,   4, 6, 7,
        // Back face (-Z)
        1, 0, 3,   1, 3, 2,
        // Top face (+Y)
        3, 7, 6,   3, 6, 2,
        // Bottom face (-Y)
        0, 1, 5,   0, 5, 4,
        // Right face (+X)
        1, 2, 6,   1, 6, 5,
        // Left face (-X)
        0, 4, 7,   0, 7, 3
    };

    m_ghostIndexCount = sizeof(indices) / sizeof(indices[0]);

    // Create and bind VAO
    glGenVertexArrays(1, &m_ghostVAO);
    glBindVertexArray(m_ghostVAO);

    // Create and bind VBO
    glGenBuffers(1, &m_ghostVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_ghostVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(indexedVertices), indexedVertices, GL_STATIC_DRAW);

    // Create and bind EBO
    unsigned int ghostEBO;
    glGenBuffers(1, &ghostEBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ghostEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    // Set up vertex attribute (position = vec3)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // Unbind VAO (EBO is stored as part of the VAO state)
    glBindVertexArray(0);

    std::cout << "[Renderer] Ghost block initialized." << std::endl;
}

void Renderer::destroyGhostBlock()
{
    if (m_ghostVAO != 0)
    {
        // The EBO is stored as part of the VAO state, so deleting the VAO
        // will also delete the EBO. We only need to explicitly delete the VBO.
        glDeleteBuffers(1, &m_ghostVBO);
        glDeleteVertexArrays(1, &m_ghostVAO);
        m_ghostVAO = 0;
        m_ghostVBO = 0;
        m_ghostIndexCount = 0;
    }
}

// =============================================================================
// Crosshair Initialization
// =============================================================================

void Renderer::initCrosshair()
{
    // --- Compile the crosshair shader ---
    unsigned int vertexShader = compileShaderFromSource(GL_VERTEX_SHADER, CROSSHAIR_VERTEX_SHADER);
    unsigned int fragmentShader = compileShaderFromSource(GL_FRAGMENT_SHADER, CROSSHAIR_FRAGMENT_SHADER);

    if (vertexShader == 0 || fragmentShader == 0)
    {
        std::cerr << "[Renderer] Failed to compile crosshair shaders!" << std::endl;
        return;
    }

    // Link the shader program
    m_crosshairShader = glCreateProgram();
    glAttachShader(m_crosshairShader, vertexShader);
    glAttachShader(m_crosshairShader, fragmentShader);
    glLinkProgram(m_crosshairShader);

    // Check for linking errors
    int success;
    glGetProgramiv(m_crosshairShader, GL_LINK_STATUS, &success);
    if (!success)
    {
        int logLength;
        glGetProgramiv(m_crosshairShader, GL_INFO_LOG_LENGTH, &logLength);
        std::string errorLog(logLength, '\0');
        glGetProgramInfoLog(m_crosshairShader, logLength, nullptr, &errorLog[0]);
        std::cerr << "[Renderer] Crosshair shader linking failed:\n" << errorLog << std::endl;
        glDeleteProgram(m_crosshairShader);
        m_crosshairShader = 0;
    }

    // Clean up individual shaders (they're now part of the program)
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    if (m_crosshairShader == 0)
    {
        std::cerr << "[Renderer] Crosshair initialization failed!" << std::endl;
        return;
    }

    // --- Define crosshair vertices in NDC ---
    // The crosshair is centered at (0, 0) in NDC.
    // It consists of 4 vertices forming 2 perpendicular lines:
    //
    //   Vertex 0: (-0.03, 0.0)  — left end of horizontal line
    //   Vertex 1: ( 0.03, 0.0)  — right end of horizontal line
    //   Vertex 2: ( 0.0, -0.03) — bottom end of vertical line
    //   Vertex 3: ( 0.0,  0.03) — top end of vertical line
    //
    // The gap in the center (between -0.01 and 0.01) creates the classic
    // crosshair look with a small gap in the middle for precision aiming.
    //
    // NDC ranges from -1 to 1 in both X and Y, so 0.03 is ~1.5% of the
    // screen width/height. This creates a small, unobtrusive crosshair.
    //
    // We use a small gap in the center so the player can see exactly
    // which block they're targeting.
    float crosshairVertices[] = {
        // Horizontal line (left to right, with center gap)
        -0.03f,  0.0f,    // Left endpoint
        -0.01f,  0.0f,    // Inner left (gap start)
         0.01f,  0.0f,    // Inner right (gap end)
         0.03f,  0.0f,    // Right endpoint

        // Vertical line (bottom to top, with center gap)
         0.0f,  -0.03f,   // Bottom endpoint
         0.0f,  -0.01f,   // Inner bottom (gap start)
         0.0f,   0.01f,   // Inner top (gap end)
         0.0f,   0.03f    // Top endpoint
    };

    // Create and bind VAO
    glGenVertexArrays(1, &m_crosshairVAO);
    glBindVertexArray(m_crosshairVAO);

    // Create and bind VBO
    glGenBuffers(1, &m_crosshairVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_crosshairVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(crosshairVertices), crosshairVertices, GL_STATIC_DRAW);

    // Set up vertex attribute (position = vec2)
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // Unbind VAO
    glBindVertexArray(0);

    std::cout << "[Renderer] Crosshair initialized." << std::endl;
}

void Renderer::destroyCrosshair()
{
    if (m_crosshairVAO != 0)
    {
        glDeleteVertexArrays(1, &m_crosshairVAO);
        m_crosshairVAO = 0;
    }
    if (m_crosshairVBO != 0)
    {
        glDeleteBuffers(1, &m_crosshairVBO);
        m_crosshairVBO = 0;
    }
    if (m_crosshairShader != 0)
    {
        glDeleteProgram(m_crosshairShader);
        m_crosshairShader = 0;
    }
}

// =============================================================================
// Texture Atlas Initialization
// =============================================================================

bool Renderer::initTextureAtlas()
{
    std::cout << "[Renderer] Initializing texture atlas..." << std::endl;

    // Generate an OpenGL texture object
    glGenTextures(1, &m_atlasTexture);
    glBindTexture(GL_TEXTURE_2D, m_atlasTexture);

    // Upload the pixel data from the embedded header
    glTexImage2D(
        GL_TEXTURE_2D,
        0,                          // Mipmap level 0
        GL_RGBA,                    // Internal format
        ATLAS_DATA_WIDTH,           // Width
        ATLAS_DATA_HEIGHT,          // Height
        0,                          // Border (must be 0)
        GL_RGBA,                    // Input format
        GL_UNSIGNED_BYTE,           // Input type
        ATLAS_DATA                  // Pixel data
    );

    // Set texture parameters
    // GL_NEAREST for min/mag filter gives a crisp pixel-art look
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Clamp to edge to prevent bleeding between tiles in the atlas
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Unbind the texture
    glBindTexture(GL_TEXTURE_2D, 0);

    std::cout << "[Renderer] Texture atlas initialized: "
              << ATLAS_DATA_WIDTH << "x" << ATLAS_DATA_HEIGHT << " pixels."
              << std::endl;

    return true;
}

void Renderer::destroyTextureAtlas()
{
    if (m_atlasTexture != 0)
    {
        glDeleteTextures(1, &m_atlasTexture);
        m_atlasTexture = 0;
    }
}

// =============================================================================
// FPS Counter Implementation
// =============================================================================
// The FPS counter uses a procedurally-generated bitmap font texture containing
// digits 0-9. Each digit is 8x12 pixels in a 10-column grid (80x12 total).
// The digits are rendered as textured quads in NDC space, positioned in the
// top-left corner of the screen.
//
// Font texture layout (80x12 pixels):
//   Column 0: Digit '0'
//   Column 1: Digit '1'
//   ...
//   Column 9: Digit '9'
//
// Each digit is drawn as a 7-segment-style pattern of white pixels on a
// black background. The fragment shader discards black pixels (alpha < 0.5),
// so only the white text pixels are visible.
// =============================================================================

unsigned int Renderer::createFontTexture()
{
    // =========================================================================
    // Bitmap font data for digits 0-9
    // =========================================================================
    // Each digit is 8x12 pixels, stored as 12 rows of 8 bits.
    // A '1' bit means white (text), a '0' bit means black (background).
    // The digits are arranged in a 10-column grid (80x12 total).
    //
    // The patterns below create simple 7-segment-style digits.
    // =========================================================================

    // Each entry is one digit: 12 rows of 8-bit patterns
    // The bits are packed MSB-first (leftmost pixel = most significant bit)
    static const unsigned char DIGIT_BITMAPS[10][12] = {
        // 0
        { 0b00111100, 0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b01100110,
          0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b00111100 },
        // 1
        { 0b00011000, 0b00111000, 0b01111000, 0b00011000, 0b00011000, 0b00011000,
          0b00011000, 0b00011000, 0b00011000, 0b00011000, 0b00011000, 0b01111110 },
        // 2
        { 0b00111100, 0b01100110, 0b01100110, 0b00000110, 0b00001100, 0b00011000,
          0b00110000, 0b01100000, 0b01100000, 0b01100000, 0b01100110, 0b01111110 },
        // 3
        { 0b00111100, 0b01100110, 0b01100110, 0b00000110, 0b00000110, 0b00011100,
          0b00000110, 0b00000110, 0b00000110, 0b01100110, 0b01100110, 0b00111100 },
        // 4
        { 0b00001100, 0b00011100, 0b00111100, 0b01101100, 0b01101100, 0b01101100,
          0b01111110, 0b00001100, 0b00001100, 0b00001100, 0b00001100, 0b00001100 },
        // 5
        { 0b01111110, 0b01100000, 0b01100000, 0b01100000, 0b01111100, 0b00000110,
          0b00000110, 0b00000110, 0b00000110, 0b01100110, 0b01100110, 0b00111100 },
        // 6
        { 0b00111100, 0b01100110, 0b01100000, 0b01100000, 0b01100000, 0b01111100,
          0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b00111100 },
        // 7
        { 0b01111110, 0b01100110, 0b01100110, 0b00000110, 0b00001100, 0b00011000,
          0b00011000, 0b00011000, 0b00011000, 0b00011000, 0b00011000, 0b00011000 },
        // 8
        { 0b00111100, 0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b00111100,
          0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b00111100 },
        // 9
        { 0b00111100, 0b01100110, 0b01100110, 0b01100110, 0b01100110, 0b00111110,
          0b00000110, 0b00000110, 0b00000110, 0b01100110, 0b01100110, 0b00111100 },
    };

    constexpr int DIGIT_WIDTH  = 8;   // Width of each digit in pixels
    constexpr int DIGIT_HEIGHT = 12;  // Height of each digit in pixels
    constexpr int NUM_DIGITS   = 10;  // Number of digits (0-9)
    constexpr int FONT_WIDTH   = DIGIT_WIDTH * NUM_DIGITS;  // 80 pixels
    constexpr int FONT_HEIGHT  = DIGIT_HEIGHT;              // 12 pixels

    // Create the font texture data (grayscale, 1 byte per pixel)
    std::vector<unsigned char> fontData(FONT_WIDTH * FONT_HEIGHT, 0);

    // Rasterize each digit into the font texture
    for (int d = 0; d < NUM_DIGITS; ++d)
    {
        for (int row = 0; row < DIGIT_HEIGHT; ++row)
        {
            unsigned char pattern = DIGIT_BITMAPS[d][row];
            for (int col = 0; col < DIGIT_WIDTH; ++col)
            {
                // Check if this pixel is set (MSB = leftmost pixel)
                bool isSet = (pattern >> (7 - col)) & 1;
                int pixelIndex = row * FONT_WIDTH + d * DIGIT_WIDTH + col;
                fontData[pixelIndex] = isSet ? 255 : 0;
            }
        }
    }

    // Create OpenGL texture
    unsigned int textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    // Upload the font texture (1 channel, grayscale)
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RED,           // Internal format: single channel (red)
        FONT_WIDTH,
        FONT_HEIGHT,
        0,
        GL_RED,           // Input format: single channel
        GL_UNSIGNED_BYTE,
        fontData.data()
    );

    // Set texture parameters for crisp pixel rendering
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Unbind the texture
    glBindTexture(GL_TEXTURE_2D, 0);

    return textureID;
}


void Renderer::initFPS()
{
    // --- Compile the FPS shader ---
    unsigned int vertexShader = compileShaderFromSource(GL_VERTEX_SHADER, FPS_VERTEX_SHADER);
    unsigned int fragmentShader = compileShaderFromSource(GL_FRAGMENT_SHADER, FPS_FRAGMENT_SHADER);

    if (vertexShader == 0 || fragmentShader == 0)
    {
        std::cerr << "[Renderer] Failed to compile FPS shaders!" << std::endl;
        return;
    }

    // Link the shader program
    m_fpsShader = glCreateProgram();
    glAttachShader(m_fpsShader, vertexShader);
    glAttachShader(m_fpsShader, fragmentShader);
    glLinkProgram(m_fpsShader);

    // Check for linking errors
    int success;
    glGetProgramiv(m_fpsShader, GL_LINK_STATUS, &success);
    if (!success)
    {
        int logLength;
        glGetProgramiv(m_fpsShader, GL_INFO_LOG_LENGTH, &logLength);
        std::string errorLog(logLength, '\0');
        glGetProgramInfoLog(m_fpsShader, logLength, nullptr, &errorLog[0]);
        std::cerr << "[Renderer] FPS shader linking failed:\n" << errorLog << std::endl;
        glDeleteProgram(m_fpsShader);
        m_fpsShader = 0;
    }

    // Clean up individual shaders (they're now part of the program)
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    if (m_fpsShader == 0)
    {
        std::cerr << "[Renderer] FPS shader initialization failed!" << std::endl;
        return;
    }

    // --- Create the font texture ---
    m_fpsFontTexture = createFontTexture();

    // --- Create VAO and VBO for FPS digit quads ---
    // We use a single VBO that will be updated each frame with the
    // positions and UVs for the current FPS value's digits.
    // We render 3 lines (FPS, Loaded Chunks, Rendered Chunks).
    // Each line can have up to 4 digits.
    // Each digit is a quad (2 triangles = 6 vertices) with position (vec2)
    // and texcoord (vec2) = 4 floats per vertex.
    // Max 3 lines * 4 digits * 6 vertices * 4 floats = 288 floats
    glGenVertexArrays(1, &m_fpsVAO);
    glBindVertexArray(m_fpsVAO);

    glGenBuffers(1, &m_fpsVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_fpsVBO);
    glBufferData(GL_ARRAY_BUFFER, 288 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);

    // Position attribute (location 0) - vec2
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // TexCoord attribute (location 1) - vec2
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // Unbind VAO
    glBindVertexArray(0);

    std::cout << "[Renderer] FPS counter initialized." << std::endl;
}


void Renderer::destroyFPS()
{
    if (m_fpsVAO != 0)
    {
        glDeleteVertexArrays(1, &m_fpsVAO);
        m_fpsVAO = 0;
    }
    if (m_fpsVBO != 0)
    {
        glDeleteBuffers(1, &m_fpsVBO);
        m_fpsVBO = 0;
    }
    if (m_fpsShader != 0)
    {
        glDeleteProgram(m_fpsShader);
        m_fpsShader = 0;
    }
    if (m_fpsFontTexture != 0)
    {
        glDeleteTextures(1, &m_fpsFontTexture);
        m_fpsFontTexture = 0;
    }
}


void Renderer::renderFPS(int fps, int loadedChunks, int renderedChunks)
{
    if (m_fpsShader == 0 || m_fpsVAO == 0 || m_fpsFontTexture == 0)
    {
        return;  // FPS resources not initialized
    }

    // --- Save current OpenGL state ---
    // Disable depth testing so the overlay is always on top
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Use the FPS shader ---
    glUseProgram(m_fpsShader);

    // --- Bind the font texture ---
    // Use texture unit 1 (unit 0 is used by the main shader for the atlas)
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_fpsFontTexture);
    glUniform1i(glGetUniformLocation(m_fpsShader, "uFontTexture"), 1);

    // =========================================================================
    // Character size and layout constants
    // =========================================================================
    // Slightly smaller font to fit three lines of statistics.
    // Each line is rendered as a separate row of digit quads.
    // =========================================================================
    constexpr float CHAR_WIDTH   = 0.028f;   // Width of each character in NDC (slightly smaller)
    constexpr float CHAR_HEIGHT  = 0.048f;   // Height of each character in NDC (slightly smaller)
    constexpr float CHAR_SPACING = 0.001f;   // Extra spacing between characters
    constexpr float LINE_HEIGHT  = 0.055f;   // Vertical spacing between lines
    constexpr float START_X      = -0.98f;   // Left margin in NDC
    constexpr float START_Y      =  0.94f;   // Top margin in NDC (positive Y = up)
    constexpr float TEX_DIGIT_WIDTH = 1.0f / 10.0f;  // Each digit is 1/10 of texture width

    // =========================================================================
    // Helper lambda: Render a single line of text at a given Y position
    // =========================================================================
    // Renders the numeric value as digit quads. The font only contains digits
    // 0-9, so we only render the number (no label text like "FPS: ").
    // The label is implied by the line position (first line = FPS, etc.).
    //
    // Parameters:
    //   value    - The integer value to render (e.g., 144)
    //   lineY    - The Y position in NDC for this line (top of the line)
    //   vertexData - Output buffer for vertex data
    //   vertOffset  - [in/out] Current offset into vertexData
    // =========================================================================
    auto renderLine = [&](int value, float lineY, float* vertexData, int& vertOffset) {
        // Format the number as a string
        char str[16];
        int len = snprintf(str, sizeof(str), "%d", value);
        if (len > 4) len = 4;  // Clamp to 4 digits max

        for (int i = 0; i < len; ++i)
        {
            char c = str[i];
            int digitIndex = -1;

            if (c >= '0' && c <= '9')
            {
                digitIndex = c - '0';
            }

            // Calculate the X position for this character
            float xPos = START_X + i * (CHAR_WIDTH + CHAR_SPACING);
            float yPos = lineY;

            if (digitIndex >= 0 && digitIndex < 10)
            {
                // Calculate texture coordinates for this digit
                float texLeft   = static_cast<float>(digitIndex) * TEX_DIGIT_WIDTH;
                float texRight  = texLeft + TEX_DIGIT_WIDTH;
                float texTop    = 0.0f;
                float texBottom = 1.0f;

                // 6 vertices for the quad (2 triangles)
                int vi = vertOffset;

                // Vertex 0: bottom-left
                vertexData[vi + 0] = xPos;
                vertexData[vi + 1] = yPos - CHAR_HEIGHT;
                vertexData[vi + 2] = texLeft;
                vertexData[vi + 3] = texBottom;

                // Vertex 1: bottom-right
                vertexData[vi + 4] = xPos + CHAR_WIDTH;
                vertexData[vi + 5] = yPos - CHAR_HEIGHT;
                vertexData[vi + 6] = texRight;
                vertexData[vi + 7] = texBottom;

                // Vertex 2: top-right
                vertexData[vi + 8] = xPos + CHAR_WIDTH;
                vertexData[vi + 9] = yPos;
                vertexData[vi + 10] = texRight;
                vertexData[vi + 11] = texTop;

                // Vertex 3: bottom-left (duplicate for second triangle)
                vertexData[vi + 12] = xPos;
                vertexData[vi + 13] = yPos - CHAR_HEIGHT;
                vertexData[vi + 14] = texLeft;
                vertexData[vi + 15] = texBottom;

                // Vertex 4: top-right (duplicate)
                vertexData[vi + 16] = xPos + CHAR_WIDTH;
                vertexData[vi + 17] = yPos;
                vertexData[vi + 18] = texRight;
                vertexData[vi + 19] = texTop;

                // Vertex 5: top-left
                vertexData[vi + 20] = xPos;
                vertexData[vi + 21] = yPos;
                vertexData[vi + 22] = texLeft;
                vertexData[vi + 23] = texTop;

                vertOffset += 6 * 4;  // Advance by 6 vertices * 4 floats
            }
            else
            {
                // Skip this character (space or unknown) - zero-area quad
                int vi = vertOffset;
                for (int j = 0; j < 6 * 4; ++j)
                {
                    vertexData[vi + j] = 0.0f;
                }
                vertOffset += 6 * 4;
            }
        }
    };

    // =========================================================================
    // Build vertex data for all three lines
    // =========================================================================
    // Line 0: FPS value (top line)
    // Line 1: Loaded Chunks count (middle line)
    // Line 2: Rendered Chunks count (bottom line)
    //
    // Each line is rendered as a row of digit quads. The label (e.g., "FPS")
    // is not rendered since the font only has digits. The position implies
    // the meaning (first line = FPS, second = loaded, third = rendered).
    // =========================================================================
    float vertexData[3 * 4 * 6 * 4];  // 3 lines * 4 digits * 6 verts * 4 floats
    int vertOffset = 0;

    // Line 0: FPS value
    renderLine(fps, START_Y, vertexData, vertOffset);

    // Line 1: Loaded Chunks count
    renderLine(loadedChunks, START_Y - LINE_HEIGHT, vertexData, vertOffset);

    // Line 2: Rendered Chunks count
    renderLine(renderedChunks, START_Y - 2.0f * LINE_HEIGHT, vertexData, vertOffset);

    // --- Upload vertex data ---
    glBindBuffer(GL_ARRAY_BUFFER, m_fpsVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertOffset * sizeof(float), vertexData);

    // --- Bind the VAO ---
    glBindVertexArray(m_fpsVAO);

    // --- Draw all character quads ---
    // Total vertices = vertOffset / 4 (since each vertex is 4 floats)
    glDrawArrays(GL_TRIANGLES, 0, vertOffset / 4);

    // --- Unbind VAO ---
    glBindVertexArray(0);

    // --- Restore OpenGL state ---
    if (depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
}



// =============================================================================
// Resize Handling
// =============================================================================

void Renderer::onResize(int width, int height)
{
    // Update the OpenGL viewport to match the new framebuffer size
    glViewport(0, 0, width, height);
}


