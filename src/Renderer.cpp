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
#include "BitmapFont5x7.h"

#include <glad/glad.h>

#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <iterator>

namespace
{
constexpr int UI_VERTEX_COMPONENTS = 3;

void appendUIRectangle(std::vector<float>& vertices,
                       float left, float top, float right, float bottom)
{
    const float rectangleVertices[] = {
        left,  bottom, 0.0f,
        right, bottom, 0.0f,
        right, top,    0.0f,
        left,  bottom, 0.0f,
        right, top,    0.0f,
        left,  top,    0.0f
    };

    vertices.insert(vertices.end(),
                    std::begin(rectangleVertices),
                    std::end(rectangleVertices));
}

float measureBitmapText(const std::string& text, float pixelSize)
{
    if (text.empty())
    {
        return 0.0f;
    }

    const std::size_t logicalPixelWidth =
        (text.length() - 1) * BitmapFont5x7::GLYPH_ADVANCE +
        BitmapFont5x7::GLYPH_WIDTH;
    return static_cast<float>(logicalPixelWidth) * pixelSize;
}

std::string fitBitmapText(const std::string& text,
                          float pixelSize,
                          float maximumWidth)
{
    if (measureBitmapText(text, pixelSize) <= maximumWidth)
    {
        return text;
    }

    constexpr const char* ELLIPSIS = "...";
    if (measureBitmapText(ELLIPSIS, pixelSize) > maximumWidth)
    {
        return "";
    }

    for (std::size_t characterCount = text.length(); characterCount > 0; --characterCount)
    {
        std::string candidate = text.substr(0, characterCount) + ELLIPSIS;
        if (measureBitmapText(candidate, pixelSize) <= maximumWidth)
        {
            return candidate;
        }
    }

    return ELLIPSIS;
}

void appendBitmapText(std::vector<float>& vertices,
                      const std::string& text,
                      float left,
                      float top,
                      float pixelSize)
{
    float characterLeft = left;

    for (char character : text)
    {
        const BitmapFont5x7::Glyph glyph = BitmapFont5x7::getGlyph(character);

        for (int row = 0; row < BitmapFont5x7::GLYPH_HEIGHT; ++row)
        {
            for (int column = 0; column < BitmapFont5x7::GLYPH_WIDTH; ++column)
            {
                const int bitIndex = BitmapFont5x7::GLYPH_WIDTH - 1 - column;
                const bool pixelIsFilled = (glyph[row] & (1u << bitIndex)) != 0;
                if (!pixelIsFilled)
                {
                    continue;
                }

                const float pixelLeft = characterLeft + column * pixelSize;
                const float pixelTop = top - row * pixelSize;
                appendUIRectangle(vertices,
                                  pixelLeft,
                                  pixelTop,
                                  pixelLeft + pixelSize,
                                  pixelTop - pixelSize);
            }
        }

        characterLeft += BitmapFont5x7::GLYPH_ADVANCE * pixelSize;
    }
}
}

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
    , m_menuVAO(0)
    , m_menuVBO(0)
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
    destroyMenuUI();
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

    // --- Initialize reusable buffers for menu panels and bitmap text ---
    initMenuUI();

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

// =============================================================================
// Bitmap Menu Rendering
// =============================================================================

void Renderer::renderMenuScreen(const std::string& title,
                                const std::vector<std::string>& rows,
                                int selectedRow,
                                const std::string& statusMessage,
                                std::size_t totalRowCount,
                                std::size_t firstVisibleRow)
{
    if (m_overlayShader == 0 || m_menuVAO == 0 || m_menuVBO == 0)
    {
        return;
    }

    int framebufferWidth = 0;
    int framebufferHeight = 0;
    m_window->getFramebufferSize(framebufferWidth, framebufferHeight);
    if (framebufferWidth <= 0 || framebufferHeight <= 0)
    {
        return;
    }

    const float aspect = static_cast<float>(framebufferWidth) /
                         static_cast<float>(framebufferHeight);
    const glm::mat4 uiProjection = glm::ortho(
        -aspect, aspect, -1.0f, 1.0f, -1.0f, 1.0f);
    const glm::mat4 identity(1.0f);

    // Menu rendering temporarily changes common OpenGL state. Save the exact
    // previous values so this preview cannot disturb later gameplay rendering.
    const GLboolean depthTestWasEnabled = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean cullFaceWasEnabled = glIsEnabled(GL_CULL_FACE);
    const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    GLboolean previousDepthMask = GL_TRUE;
    GLint previousProgram = 0;
    GLint previousVAO = 0;
    GLint previousArrayBuffer = 0;
    GLint previousBlendSourceRGB = 0;
    GLint previousBlendDestinationRGB = 0;
    GLint previousBlendSourceAlpha = 0;
    GLint previousBlendDestinationAlpha = 0;

    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);
    glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousArrayBuffer);
    glGetIntegerv(GL_BLEND_SRC_RGB, &previousBlendSourceRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &previousBlendDestinationRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &previousBlendSourceAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &previousBlendDestinationAlpha);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(m_overlayShader);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"),
                      1, GL_FALSE, &identity[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"),
                      1, GL_FALSE, &identity[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"),
                      1, GL_FALSE, &uiProjection[0][0]);

    glBindVertexArray(m_menuVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_menuVBO);

    auto drawBatch = [&](const std::vector<float>& vertices, const glm::vec4& color)
    {
        if (vertices.empty())
        {
            return;
        }

        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(),
                     GL_STREAM_DRAW);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"),
                    color.r, color.g, color.b, color.a);
        glDrawArrays(GL_TRIANGLES,
                     0,
                     static_cast<GLsizei>(vertices.size() / UI_VERTEX_COMPONENTS));
    };

    // Use nearly the full aspect-aware viewport while retaining a narrow blue
    // frame. Because these values are projection units rather than pixels, the
    // panel remains proportional when the window or framebuffer is resized.
    constexpr float PANEL_TOP = 0.92f;
    constexpr float PANEL_BOTTOM = -0.92f;
    constexpr float PANEL_HORIZONTAL_MARGIN = 0.07f;
    const float panelHalfWidth =
        std::max(0.30f, aspect - PANEL_HORIZONTAL_MARGIN);
    const float panelLeft = -panelHalfWidth;
    const float panelRight = panelHalfWidth;
    const float panelInnerWidth = panelRight - panelLeft - 0.18f;

    std::vector<float> vertices;
    vertices.reserve(4096);

    // A gentle full-screen dim makes the centered panel readable without
    // overpowering the existing blue clear color.
    appendUIRectangle(vertices, -aspect, 1.0f, aspect, -1.0f);
    drawBatch(vertices, glm::vec4(0.02f, 0.03f, 0.05f, 0.28f));

    vertices.clear();
    appendUIRectangle(vertices, panelLeft, PANEL_TOP, panelRight, PANEL_BOTTOM);
    drawBatch(vertices, glm::vec4(0.07f, 0.09f, 0.13f, 0.93f));

    constexpr std::size_t MAX_VISIBLE_ROWS = 5;
    constexpr float FIRST_ROW_TOP = 0.42f;
    constexpr float ROW_HEIGHT = 0.17f;
    constexpr float ROW_STEP = 0.20f;
    constexpr float ROW_SIDE_MARGIN = 0.12f;
    const std::size_t visibleRowCount = std::min(rows.size(), MAX_VISIBLE_ROWS);

    // Draw every normal row in one gray batch, then draw the selected row in
    // a second color batch on top.
    vertices.clear();
    for (std::size_t rowIndex = 0; rowIndex < visibleRowCount; ++rowIndex)
    {
        const float rowTop = FIRST_ROW_TOP - static_cast<float>(rowIndex) * ROW_STEP;
        appendUIRectangle(vertices,
                          panelLeft + ROW_SIDE_MARGIN,
                          rowTop,
                          panelRight - ROW_SIDE_MARGIN,
                          rowTop - ROW_HEIGHT);
    }
    drawBatch(vertices, glm::vec4(0.14f, 0.16f, 0.20f, 0.88f));

    // The caller supplies the full list size because Renderer receives only
    // the five visible labels. The thumb size shows how much of the list is
    // visible, while its position follows the first visible row.
    if (visibleRowCount > 0 && totalRowCount > visibleRowCount)
    {
        constexpr float SCROLLBAR_WIDTH = 0.025f;
        const float trackRight = panelRight - 0.045f;
        const float trackLeft = trackRight - SCROLLBAR_WIDTH;
        const float trackTop = FIRST_ROW_TOP;
        const float trackBottom =
            FIRST_ROW_TOP - static_cast<float>(visibleRowCount - 1) * ROW_STEP -
            ROW_HEIGHT;
        const float trackHeight = trackTop - trackBottom;

        vertices.clear();
        appendUIRectangle(
            vertices, trackLeft, trackTop, trackRight, trackBottom);
        drawBatch(vertices, glm::vec4(0.20f, 0.23f, 0.29f, 0.95f));

        const float visibleFraction = static_cast<float>(visibleRowCount) /
                                      static_cast<float>(totalRowCount);
        const float thumbHeight = std::max(0.10f, trackHeight * visibleFraction);
        const std::size_t maximumFirstVisible = totalRowCount - visibleRowCount;
        const float scrollProgress = maximumFirstVisible > 0
            ? static_cast<float>(std::min(firstVisibleRow, maximumFirstVisible)) /
                  static_cast<float>(maximumFirstVisible)
            : 0.0f;
        const float thumbTop =
            trackTop - scrollProgress * (trackHeight - thumbHeight);

        vertices.clear();
        appendUIRectangle(vertices,
                          trackLeft,
                          thumbTop,
                          trackRight,
                          thumbTop - thumbHeight);
        drawBatch(vertices, glm::vec4(0.64f, 0.76f, 0.92f, 1.0f));
    }

    if (selectedRow >= 0 &&
        static_cast<std::size_t>(selectedRow) < visibleRowCount)
    {
        const float selectedTop =
            FIRST_ROW_TOP - static_cast<float>(selectedRow) * ROW_STEP;
        vertices.clear();
        appendUIRectangle(vertices,
                          panelLeft + ROW_SIDE_MARGIN,
                          selectedTop,
                          panelRight - ROW_SIDE_MARGIN,
                          selectedTop - ROW_HEIGHT);
        drawBatch(vertices, glm::vec4(0.22f, 0.43f, 0.70f, 0.96f));
    }

    constexpr float TITLE_PIXEL_SIZE = 0.024f;
    const std::string fittedTitle = fitBitmapText(
        title, TITLE_PIXEL_SIZE, panelInnerWidth);
    const float titleLeft = -measureBitmapText(fittedTitle, TITLE_PIXEL_SIZE) * 0.5f;
    vertices.clear();
    appendBitmapText(vertices, fittedTitle, titleLeft, 0.80f, TITLE_PIXEL_SIZE);
    drawBatch(vertices, glm::vec4(0.96f, 0.90f, 0.65f, 1.0f));

    constexpr float ROW_PIXEL_SIZE = 0.0145f;
    vertices.clear();
    for (std::size_t rowIndex = 0; rowIndex < visibleRowCount; ++rowIndex)
    {
        const float rowTop = FIRST_ROW_TOP - static_cast<float>(rowIndex) * ROW_STEP;
        const float textHeight = BitmapFont5x7::GLYPH_HEIGHT * ROW_PIXEL_SIZE;
        const float textTop = rowTop - (ROW_HEIGHT - textHeight) * 0.5f;
        const std::string fittedRow = fitBitmapText(
            rows[rowIndex], ROW_PIXEL_SIZE, panelInnerWidth - 0.08f);
        const float textLeft =
            -measureBitmapText(fittedRow, ROW_PIXEL_SIZE) * 0.5f;
        appendBitmapText(vertices,
                         fittedRow,
                         textLeft,
                         textTop,
                         ROW_PIXEL_SIZE);
    }
    drawBatch(vertices, glm::vec4(0.94f, 0.96f, 1.0f, 1.0f));

    if (!statusMessage.empty())
    {
        constexpr float STATUS_PIXEL_SIZE = 0.0095f;
        const std::string fittedStatus = fitBitmapText(
            statusMessage, STATUS_PIXEL_SIZE, panelInnerWidth);
        const float statusLeft =
            -measureBitmapText(fittedStatus, STATUS_PIXEL_SIZE) * 0.5f;
        vertices.clear();
        appendBitmapText(vertices,
                         fittedStatus,
                         statusLeft,
                         -0.80f,
                         STATUS_PIXEL_SIZE);
        drawBatch(vertices, glm::vec4(0.68f, 0.73f, 0.82f, 1.0f));
    }

    // Restore the exact state that was active before the menu draw.
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<unsigned int>(previousArrayBuffer));
    glBindVertexArray(static_cast<unsigned int>(previousVAO));
    glUseProgram(static_cast<unsigned int>(previousProgram));
    glBlendFuncSeparate(static_cast<GLenum>(previousBlendSourceRGB),
                        static_cast<GLenum>(previousBlendDestinationRGB),
                        static_cast<GLenum>(previousBlendSourceAlpha),
                        static_cast<GLenum>(previousBlendDestinationAlpha));
    glDepthMask(previousDepthMask);

    if (depthTestWasEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (cullFaceWasEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (blendWasEnabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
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

void Renderer::renderFaceHighlight(int blockX, int blockY, int blockZ, const glm::ivec3& faceNormal, float breakIntensity)
{
    if (m_overlayShader == 0)
    {
        return;  // Overlay shader not initialized
    }

    // --- Save current state ---
    GLint previousVAO;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVAO);
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);

    // --- Ensure UI rendering state ---
    // Face highlight is an overlay — disable depth test so it's always visible
    // on top of world geometry, and disable face culling so it's visible from
    // both sides.
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Determine the face quad vertices ---
    constexpr float OFFSET = 0.001f;

    float fx = static_cast<float>(blockX);
    float fy = static_cast<float>(blockY);
    float fz = static_cast<float>(blockZ);

    int axis1, axis2;
    if (faceNormal.x != 0) { axis1 = 1; axis2 = 2; }
    else if (faceNormal.y != 0) { axis1 = 0; axis2 = 2; }
    else { axis1 = 0; axis2 = 1; }

    glm::vec3 basePos(
        fx + (faceNormal.x > 0 ? 1.0f : 0.0f) + static_cast<float>(faceNormal.x) * OFFSET,
        fy + (faceNormal.y > 0 ? 1.0f : 0.0f) + static_cast<float>(faceNormal.y) * OFFSET,
        fz + (faceNormal.z > 0 ? 1.0f : 0.0f) + static_cast<float>(faceNormal.z) * OFFSET
    );

    glm::vec3 axis1Vec(0.0f), axis2Vec(0.0f);
    axis1Vec[axis1] = 1.0f;
    axis2Vec[axis2] = 1.0f;

    glm::vec3 c0 = basePos;
    glm::vec3 c1 = basePos + axis1Vec;
    glm::vec3 c2 = basePos + axis1Vec + axis2Vec;
    glm::vec3 c3 = basePos + axis2Vec;

    float quadVertices[] = {
        c0.x, c0.y, c0.z, c1.x, c1.y, c1.z, c2.x, c2.y, c2.z,
        c0.x, c0.y, c0.z, c2.x, c2.y, c2.z, c3.x, c3.y, c3.z
    };

    // --- Use the overlay shader ---
    glUseProgram(m_overlayShader);

    // --- Set up MVP matrices ---
    glm::mat4 model = glm::mat4(1.0f);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &m_lastView[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &m_lastProjection[0][0]);

    // --- Set the highlight color based on break progress ---
    float r, g, b;
    if (breakIntensity < 0.25f) { r = 0.0f; g = 1.0f; b = 1.0f; }
    else if (breakIntensity < 0.50f) { r = 1.0f; g = 1.0f; b = 0.0f; }
    else if (breakIntensity < 0.75f) { r = 1.0f; g = 0.6f; b = 0.0f; }
    else { r = 1.0f; g = 0.0f; b = 0.0f; }
    float alpha = 0.4f + breakIntensity * 0.4f;
    glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), r, g, b, alpha);

    // --- Create temporary VAO/VBO for the face quad ---
    unsigned int faceVAO, faceVBO;
    glGenVertexArrays(1, &faceVAO);
    glGenBuffers(1, &faceVBO);
    glBindVertexArray(faceVAO);
    glBindBuffer(GL_ARRAY_BUFFER, faceVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glDrawArrays(GL_TRIANGLES, 0, 6);

    glDeleteBuffers(1, &faceVBO);
    glDeleteVertexArrays(1, &faceVAO);

    // --- Restore state ---
    if (depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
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
// Entity Rendering
// =============================================================================

void Renderer::renderEntity(const glm::vec3& position, const glm::vec3& color)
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
    // Entity positions are bottom-center. The shared cube mesh spans 0..1 on
    // each axis, so offset X/Z by half a block to match the entity contract.
    glm::vec3 renderPosition = position + glm::vec3(-0.5f, 0.0f, -0.5f);
    glm::mat4 model = glm::translate(glm::mat4(1.0f), renderPosition);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &m_lastView[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &m_lastProjection[0][0]);

    // --- Set the entity color ---
    glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), color.r, color.g, color.b, 1.0f);

    // --- Enable depth writing so entities occlude each other and world geometry ---
    glDepthMask(GL_TRUE);

    // --- Disable face culling so the entity is visible from all angles ---
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Bind the ghost block VAO ---
    glBindVertexArray(m_ghostVAO);

    // --- Draw the entity ---
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(m_ghostIndexCount), GL_UNSIGNED_INT, (void*)0);

    // --- Restore face culling ---
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);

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

    // --- Restore world shader for subsequent rendering ---
    // After all UI overlay rendering (hotbar, crosshair, FPS, etc.), we must
    // restore the world shader so that any subsequent world rendering calls
    // (e.g., entity rendering) use the correct shader program.
    // Without this, the overlay shader or FPS shader may remain bound, causing
    // incorrect rendering of world geometry.
    if (m_shader != nullptr)
    {
        m_shader->use();
    }

    // --- Reset GL state changed by UI rendering ---
    // UI rendering may have enabled blending, disabled depth test, etc.
    // Restore to world rendering defaults:
    //   - Depth test: ON (world geometry needs depth testing)
    //   - Face culling: ON (world geometry uses back-face culling)
    //   - Blend: OFF (world geometry is opaque)
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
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
// Reusable Menu UI Buffers
// =============================================================================

void Renderer::initMenuUI()
{
    glGenVertexArrays(1, &m_menuVAO);
    glGenBuffers(1, &m_menuVBO);

    glBindVertexArray(m_menuVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_menuVBO);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STREAM_DRAW);
    glVertexAttribPointer(0,
                          UI_VERTEX_COMPONENTS,
                          GL_FLOAT,
                          GL_FALSE,
                          UI_VERTEX_COMPONENTS * sizeof(float),
                          nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

void Renderer::destroyMenuUI()
{
    if (m_menuVBO != 0)
    {
        glDeleteBuffers(1, &m_menuVBO);
        m_menuVBO = 0;
    }
    if (m_menuVAO != 0)
    {
        glDeleteVertexArrays(1, &m_menuVAO);
        m_menuVAO = 0;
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

    // --- Restore world shader for subsequent rendering ---
    // After all UI overlay rendering (hotbar, crosshair, FPS, etc.), we must
    // restore the world shader so that any subsequent world rendering calls
    // (e.g., entity rendering) use the correct shader program.
    // Without this, the overlay shader or FPS shader may remain bound, causing
    // incorrect rendering of world geometry.
    if (m_shader != nullptr)
    {
        m_shader->use();
    }

    // --- Reset GL state changed by UI rendering ---
    // UI rendering may have enabled blending, disabled depth test, etc.
    // Restore to world rendering defaults:
    //   - Depth test: ON (world geometry needs depth testing)
    //   - Face culling: ON (world geometry uses back-face culling)
    //   - Blend: OFF (world geometry is opaque)
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}


// =============================================================================
// Health Bar Overlay
// =============================================================================

void Renderer::renderHealthBar(float currentHealth, float maxHealth)
{
    if (m_overlayShader == 0)
    {
        return;
    }

    // --- Save current OpenGL state ---
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // --- Build a UI projection that keeps geometry aspect-correct ---
    int fbWidth, fbHeight;
    m_window->getFramebufferSize(fbWidth, fbHeight);
    float aspect = (fbHeight > 0) ? static_cast<float>(fbWidth) / static_cast<float>(fbHeight) : 1.0f;
    glm::mat4 uiProjection = glm::ortho(-aspect, aspect, -1.0f, 1.0f, -1.0f, 1.0f);

    // --- Clamp health ratio to a safe 0..1 range ---
    float healthRatio = 0.0f;
    if (maxHealth > 0.0f)
    {
        healthRatio = glm::clamp(currentHealth / maxHealth, 0.0f, 1.0f);
    }

    // --- Simple top-left health bar layout ---
    // The UI projection spans [-aspect, aspect], so the true left edge is
    // -aspect rather than -1.0. Anchor with a small margin from that edge.
    constexpr float BAR_LEFT_MARGIN = 0.03f;
    constexpr float BAR_TOP         = 0.72f;
    constexpr float BAR_WIDTH       = 0.34f;
    constexpr float BAR_HEIGHT      = 0.03f;
    constexpr float BORDER_PAD      = 0.004f;
    const float BAR_LEFT = -aspect + BAR_LEFT_MARGIN;

    glm::mat4 identity(1.0f);
    glUseProgram(m_overlayShader);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &identity[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &identity[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &uiProjection[0][0]);

    auto drawRect = [&](float left, float top, float right, float bottom, const glm::vec4& color)
    {
        float verts[] = {
            left,  bottom, 0.0f,
            right, bottom, 0.0f,
            right, top,    0.0f,
            left,  bottom, 0.0f,
            right, top,    0.0f,
            left,  top,    0.0f
        };

        unsigned int vao, vbo;
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), color.r, color.g, color.b, color.a);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
    };

    // Background bar
    drawRect(
        BAR_LEFT,
        BAR_TOP,
        BAR_LEFT + BAR_WIDTH,
        BAR_TOP - BAR_HEIGHT,
        glm::vec4(0.15f, 0.15f, 0.15f, 0.75f)
    );

    // Filled health portion
    float fillRight = BAR_LEFT + BAR_WIDTH * healthRatio;
    if (fillRight > BAR_LEFT + BORDER_PAD)
    {
        drawRect(
            BAR_LEFT + BORDER_PAD,
            BAR_TOP - BORDER_PAD,
            fillRight - BORDER_PAD,
            BAR_TOP - BAR_HEIGHT + BORDER_PAD,
            glm::vec4(0.2f, 0.8f, 0.2f, 0.95f)
        );
    }

    // --- Restore OpenGL state ---
    if (depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    // Match the existing renderer pattern so later world rendering remains safe.
    if (m_shader != nullptr)
    {
        m_shader->use();
    }
}


// =============================================================================
// Death / Respawn Prompt Overlay
// =============================================================================

void Renderer::renderDeathPrompt()
{
    if (m_overlayShader == 0)
    {
        return;
    }

    // --- Save current OpenGL state ---
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    int fbWidth, fbHeight;
    m_window->getFramebufferSize(fbWidth, fbHeight);
    float aspect = (fbHeight > 0) ? static_cast<float>(fbWidth) / static_cast<float>(fbHeight) : 1.0f;
    glm::mat4 uiProjection = glm::ortho(-aspect, aspect, -1.0f, 1.0f, -1.0f, 1.0f);
    glm::mat4 identity(1.0f);

    glUseProgram(m_overlayShader);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &identity[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &identity[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &uiProjection[0][0]);

    auto drawRect = [&](float left, float top, float right, float bottom, const glm::vec4& color)
    {
        float verts[] = {
            left,  bottom, 0.0f,
            right, bottom, 0.0f,
            right, top,    0.0f,
            left,  bottom, 0.0f,
            right, top,    0.0f,
            left,  top,    0.0f
        };

        unsigned int vao, vbo;
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), color.r, color.g, color.b, color.a);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
    };

    // Readable 5x7 block glyph for a capital R.
    // We use a grid of small quads so the shape stays legible without a text system.
    constexpr const char* R_GLYPH[7] = {
        "11110",
        "10001",
        "10001",
        "11110",
        "10100",
        "10010",
        "10001"
    };

    constexpr int GLYPH_COLS = 5;
    constexpr int GLYPH_ROWS = 7;
    constexpr float CELL_H = 0.026f;
    const float CELL_W = CELL_H * aspect;  // keep cells visually square on widescreen
    constexpr float CELL_GAP = 0.005f;

    const float glyphWidth  = GLYPH_COLS * CELL_W + (GLYPH_COLS - 1) * CELL_GAP;
    const float glyphHeight = GLYPH_ROWS * CELL_H + (GLYPH_ROWS - 1) * CELL_GAP;
    constexpr float PANEL_PAD_X = 0.06f;
    constexpr float PANEL_PAD_Y = 0.04f;
    constexpr float PANEL_CENTER_Y = 0.19f;

    const float panelLeft   = -glyphWidth * 0.5f - PANEL_PAD_X;
    const float panelRight  =  glyphWidth * 0.5f + PANEL_PAD_X;
    const float panelTop    =  PANEL_CENTER_Y + glyphHeight * 0.5f + PANEL_PAD_Y;
    const float panelBottom =  PANEL_CENTER_Y - glyphHeight * 0.5f - PANEL_PAD_Y;

    // Background panel sized from the glyph dimensions so the R fits cleanly.
    drawRect(panelLeft, panelTop, panelRight, panelBottom, glm::vec4(0.05f, 0.05f, 0.05f, 0.72f));

    const float glyphLeft = -glyphWidth * 0.5f;
    const float glyphTop  =  PANEL_CENTER_Y + glyphHeight * 0.5f;

    for (int row = 0; row < GLYPH_ROWS; ++row)
    {
        for (int col = 0; col < GLYPH_COLS; ++col)
        {
            if (R_GLYPH[row][col] != '1')
            {
                continue;
            }

            float left = glyphLeft + col * (CELL_W + CELL_GAP);
            float top = glyphTop - row * (CELL_H + CELL_GAP);
            drawRect(
                left,
                top,
                left + CELL_W,
                top - CELL_H,
                glm::vec4(0.92f, 0.20f, 0.20f, 0.98f)
            );
        }
    }


    // Restore OpenGL state.
    if (depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    if (m_shader != nullptr)
    {
        m_shader->use();
    }
}


// =============================================================================
// Tool Debug Overlay
// =============================================================================

void Renderer::renderToolDebug()
{
    if (m_fpsShader == 0 || m_fpsVAO == 0 || m_fpsFontTexture == 0)
    {
        return;
    }

    // --- Save current OpenGL state ---
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Use the FPS shader ---
    glUseProgram(m_fpsShader);

    // --- Bind the font texture ---
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_fpsFontTexture);
    glUniform1i(glGetUniformLocation(m_fpsShader, "uFontTexture"), 0);

    // --- Layout constants ---
    constexpr float CHAR_WIDTH   = 0.028f;
    constexpr float CHAR_HEIGHT  = 0.048f;
    constexpr float CHAR_SPACING = 0.001f;
    constexpr float LINE_HEIGHT  = 0.055f;
    constexpr float START_X      = 0.55f;   // Right side of screen
    constexpr float START_Y      = 0.94f;   // Top margin
    constexpr float TEX_DIGIT_WIDTH = 1.0f / 10.0f;

    // --- Tool speed data ---
    // Format: [DEBUG TOOL SPEED] (line 0)
    //         Pickaxe: 4.0x   (line 1)
    //         Shovel:  2.5x   (line 2)
    //         Axe:     3.0x   (line 3)
    // We render each line as a series of digit quads.
    // Since the font only has digits, we encode the label text using
    // a simple scheme: each character maps to a font atlas column.
    // For simplicity, we render the numeric values only and use
    // position to imply meaning.

    // Build vertex data for 4 lines of text
    // Each line: up to 20 chars * 6 verts * 4 floats = 480 floats
    // 4 lines = 1920 floats max
    float vertexData[1920];
    int vertOffset = 0;

    // Helper lambda: render a string of characters using font atlas
    auto renderString = [&](const char* str, float lineY) {
        int len = static_cast<int>(strlen(str));
        if (len > 20) len = 20;

        for (int i = 0; i < len; ++i)
        {
            char c = str[i];
            int charIndex = -1;

            if (c >= '0' && c <= '9')
            {
                charIndex = c - '0';
            }
            else if (c >= 'A' && c <= 'Z')
            {
                // Map A-Z to font columns 0-9 (wrap around)
                charIndex = (c - 'A') % 10;
            }
            else if (c >= 'a' && c <= 'z')
            {
                charIndex = (c - 'a') % 10;
            }
            else if (c == ':')
            {
                charIndex = 0;  // Colon maps to digit 0
            }
            else if (c == '.')
            {
                charIndex = 0;  // Period maps to digit 0
            }
            else if (c == 'x')
            {
                charIndex = 9;  // 'x' maps to digit 9
            }
            else if (c == '[' || c == ']')
            {
                charIndex = 0;  // Brackets map to digit 0
            }
            else if (c == ' ')
            {
                charIndex = -1;  // Space — skip
            }
            else
            {
                charIndex = 0;  // Default
            }

            float xPos = START_X + i * (CHAR_WIDTH + CHAR_SPACING);
            float yPos = lineY;

            if (charIndex >= 0)
            {
                float texLeft   = static_cast<float>(charIndex) * TEX_DIGIT_WIDTH;
                float texRight  = texLeft + TEX_DIGIT_WIDTH;
                float texTop    = 0.0f;
                float texBottom = 1.0f;

                int vi = vertOffset;

                // Bottom-left
                vertexData[vi + 0] = xPos;
                vertexData[vi + 1] = yPos - CHAR_HEIGHT;
                vertexData[vi + 2] = texLeft;
                vertexData[vi + 3] = texBottom;
                // Bottom-right
                vertexData[vi + 4] = xPos + CHAR_WIDTH;
                vertexData[vi + 5] = yPos - CHAR_HEIGHT;
                vertexData[vi + 6] = texRight;
                vertexData[vi + 7] = texBottom;
                // Top-right
                vertexData[vi + 8] = xPos + CHAR_WIDTH;
                vertexData[vi + 9] = yPos;
                vertexData[vi + 10] = texRight;
                vertexData[vi + 11] = texTop;
                // Bottom-left (dup)
                vertexData[vi + 12] = xPos;
                vertexData[vi + 13] = yPos - CHAR_HEIGHT;
                vertexData[vi + 14] = texLeft;
                vertexData[vi + 15] = texBottom;
                // Top-right (dup)
                vertexData[vi + 16] = xPos + CHAR_WIDTH;
                vertexData[vi + 17] = yPos;
                vertexData[vi + 18] = texRight;
                vertexData[vi + 19] = texTop;
                // Top-left
                vertexData[vi + 20] = xPos;
                vertexData[vi + 21] = yPos;
                vertexData[vi + 22] = texLeft;
                vertexData[vi + 23] = texTop;

                vertOffset += 6 * 4;
            }
            else
            {
                // Space — zero-area quad
                for (int j = 0; j < 6 * 4; ++j)
                    vertexData[vertOffset + j] = 0.0f;
                vertOffset += 6 * 4;
            }
        }
    };

    // Render 4 lines
    renderString("[DEBUG TOOL SPEED]", START_Y);
    renderString("Pickaxe: 4.0x", START_Y - LINE_HEIGHT);
    renderString("Shovel:  2.5x", START_Y - 2.0f * LINE_HEIGHT);
    renderString("Axe:     3.0x", START_Y - 3.0f * LINE_HEIGHT);

    // --- Upload vertex data ---
    glBindBuffer(GL_ARRAY_BUFFER, m_fpsVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertOffset * sizeof(float), vertexData);

    // --- Bind the VAO ---
    glBindVertexArray(m_fpsVAO);

    // --- Draw all character quads ---
    glDrawArrays(GL_TRIANGLES, 0, vertOffset / 4);

    // --- Unbind VAO ---
    glBindVertexArray(0);

    // --- Restore OpenGL state ---
    if (depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
}

// =============================================================================
// Target Wireframe Rendering
// =============================================================================

void Renderer::renderTargetWireframe(int blockX, int blockY, int blockZ)
{
    if (m_overlayShader == 0 || m_ghostVAO == 0)
    {
        return;
    }

    // --- Save current state ---
    GLint previousVAO;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVAO);
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);

    // --- Ensure depth test is ON so wireframe is occluded by world geometry ---
    if (!depthTestEnabled) glEnable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // --- Use the overlay shader ---
    glUseProgram(m_overlayShader);

    // --- Set up the Model matrix ---
    // Translate the unit cube to the block position, with a slight expansion
    // (+0.01f on all sides) to avoid z-fighting with the block face.
    constexpr float EXPAND = 0.01f;
    glm::mat4 model = glm::translate(glm::mat4(1.0f),
        glm::vec3(static_cast<float>(blockX) - EXPAND,
                  static_cast<float>(blockY) - EXPAND,
                  static_cast<float>(blockZ) - EXPAND));
    model = glm::scale(model, glm::vec3(1.0f + 2.0f * EXPAND));

    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &m_lastView[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &m_lastProjection[0][0]);

    // --- Set the wireframe color ---
    // Bright cyan for visibility
    glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 0.0f, 1.0f, 1.0f, 1.0f);

    // --- Switch to line rendering mode ---
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    // --- Bind the ghost block VAO ---
    glBindVertexArray(m_ghostVAO);

    // --- Draw the wireframe cube ---
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(m_ghostIndexCount), GL_UNSIGNED_INT, (void*)0);

    // --- Restore polygon mode to filled ---
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    // --- Restore state ---
    if (!depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glEnable(GL_CULL_FACE);
    glBindVertexArray(static_cast<unsigned int>(previousVAO));
}

// =============================================================================
// Hotbar UI Rendering
// =============================================================================

void Renderer::renderHotbar(const HotbarSlot* hotbar, int selectedSlot, float breakProgress)
{
    if (m_shader == 0 || m_atlasTexture == 0)
    {
        return;  // Need the main shader and atlas texture
    }

    // --- Save current OpenGL state ---
    GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    if (depthTestEnabled) glDisable(GL_DEPTH_TEST);
    if (cullFaceEnabled) glDisable(GL_CULL_FACE);

    // =========================================================================
    // Hotbar layout constants (single source of truth)
    // =========================================================================
    // All hotbar geometry derives from SLOT_SIZE_NDC. No hardcoded pixel
    // assumptions. The orthographic projection accounts for aspect ratio,
    // so slots are perfectly square on any screen.
    //
    //   SLOT_SIZE_NDC = 0.08f  →  square slot, 8% of half-screen-height
    //   SLOT_GAP_NDC  = 0.005f →  uniform spacing between slots
    //
    // Derived values:
    //   ICON_FRACTION = 0.70f  →  icon fills 70% of slot (centered)
    //   TEXT_SCALE    = 0.20f  →  text height = slot height * 0.20
    // =========================================================================
    constexpr int    NUM_SLOTS      = 9;
    constexpr float  SLOT_SIZE_NDC  = 0.08f;   // Slot width AND height (square)
    constexpr float  SLOT_GAP_NDC   = 0.005f;  // Gap between slots
    constexpr float  TOTAL_WIDTH    = NUM_SLOTS * SLOT_SIZE_NDC + (NUM_SLOTS - 1) * SLOT_GAP_NDC;
    constexpr float  START_X        = -TOTAL_WIDTH / 2.0f;  // Centered horizontally
    constexpr float  START_Y        = -0.88f;   // Near bottom of screen
    constexpr float  ICON_FRACTION  = 0.70f;    // Icon = 70% of slot size
    constexpr float  TEXT_SCALE     = 0.20f;    // Text height = slot height * 0.20

    // Build an orthographic projection that corrects for aspect ratio.
    // This ensures square geometry in our coordinate system renders as
    // square pixels on screen, regardless of the framebuffer dimensions.
    int fbWidth, fbHeight;
    m_window->getFramebufferSize(fbWidth, fbHeight);
    float aspect = (fbHeight > 0) ? static_cast<float>(fbWidth) / static_cast<float>(fbHeight) : 1.0f;
    glm::mat4 uiProjection = glm::ortho(-aspect, aspect, -1.0f, 1.0f, -1.0f, 1.0f);

    // =========================================================================
    // Pass 1: Slot backgrounds using overlay shader
    // =========================================================================
    if (m_overlayShader != 0)
    {
        glUseProgram(m_overlayShader);

        glm::mat4 identity(1.0f);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &identity[0][0]);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &identity[0][0]);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &uiProjection[0][0]);

        for (int i = 0; i < NUM_SLOTS; ++i)
        {
            float sx = START_X + i * (SLOT_SIZE_NDC + SLOT_GAP_NDC);
            float sy = START_Y;

            float slotVerts[] = {
                sx,          sy - SLOT_SIZE_NDC, 0.0f,
                sx + SLOT_SIZE_NDC, sy - SLOT_SIZE_NDC, 0.0f,
                sx + SLOT_SIZE_NDC, sy,              0.0f,
                sx,          sy - SLOT_SIZE_NDC, 0.0f,
                sx + SLOT_SIZE_NDC, sy,              0.0f,
                sx,          sy,              0.0f
            };

            unsigned int slotVAO, slotVBO;
            glGenVertexArrays(1, &slotVAO);
            glGenBuffers(1, &slotVBO);
            glBindVertexArray(slotVAO);
            glBindBuffer(GL_ARRAY_BUFFER, slotVBO);
            glBufferData(GL_ARRAY_BUFFER, sizeof(slotVerts), slotVerts, GL_STREAM_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
            glEnableVertexAttribArray(0);

            // Default slot background
            glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 0.3f, 0.3f, 0.3f, 0.6f);
            glDrawArrays(GL_TRIANGLES, 0, 6);

            glDeleteBuffers(1, &slotVBO);
            glDeleteVertexArrays(1, &slotVAO);
        }
    }

    // =========================================================================
    // Pass 2: Block icons using the main shader (texture atlas)
    // =========================================================================
    // Each slot renders a textured quad using the block's atlas tile.
    // The main shader expects:
    //   location 0: vec3 aPosition
    //   location 1: vec2 aUV (block-local UV, [0,1] for a single block)
    //   location 2: vec2 aTileUV (tile column/row in atlas grid)
    //
    // We use identity view/projection so vertices are in NDC.
    // The atlas texture is already bound to unit 0 by the main shader.
    // =========================================================================

    // Use the main shader
    m_shader->use();

    // Use the orthographic UI projection for correct aspect ratio.
    // Model and View are identity (vertices are in UI coordinate space).
    glm::mat4 identity(1.0f);
    m_shader->setMat4("uModel", identity);
    m_shader->setMat4("uView", identity);
    m_shader->setMat4("uProjection", uiProjection);

    // Bind the atlas texture to unit 0
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_atlasTexture);
    m_shader->setInt("uAtlas", 0);

    // Set fog to zero so icons are fully visible
    m_shader->setVec3("uFogColor", glm::vec3(0.0f, 0.0f, 0.0f));
    m_shader->setFloat("uFogDensity", 0.0f);
    m_shader->setVec3("uCameraPos", glm::vec3(0.0f, 0.0f, 0.0f));

    // Each icon quad: 6 vertices, each with pos(vec3) + uv(vec2) + tileUV(vec2) = 7 floats
    // 9 slots * 6 verts * 7 floats = 378 floats max
    float iconVerts[9 * 6 * 7];
    int vertOffset = 0;

    // Icon fills ICON_FRACTION of the slot (centered, equal padding on all sides)
    float ICON_W = SLOT_SIZE_NDC * ICON_FRACTION;
    float ICON_H = SLOT_SIZE_NDC * ICON_FRACTION;
    float ICON_PAD_X = (SLOT_SIZE_NDC - ICON_W) / 2.0f;
    float ICON_PAD_Y = (SLOT_SIZE_NDC - ICON_H) / 2.0f;

    for (int i = 0; i < NUM_SLOTS; ++i)
    {
        // Only render block icons for block-type slots
        if (hotbar[i].type != HotbarSlot::SlotType::Block) continue;
        BlockType bt = hotbar[i].getBlock();
        if (bt == BlockType::Air) continue;

        // Get the atlas tile coordinates for this block type (use face 0 = POS_X)
        int col, row;
        getBlockTileCoords(bt, 0, col, row);

        float tileColF = static_cast<float>(col);
        float tileRowF = static_cast<float>(row);

        float ix = START_X + i * (SLOT_SIZE_NDC + SLOT_GAP_NDC) + ICON_PAD_X;
        float iy = START_Y - ICON_PAD_Y;

        // 6 vertices (2 triangles) for the icon quad
        // Format: posX, posY, posZ, uvX, uvY, tileCol, tileRow
        //
        // UV convention: uvY=0 at top of quad maps to top of atlas tile (row),
        // uvY=1 at bottom of quad maps to bottom of atlas tile (row+1).
        // This matches the fragment shader's convention where
        // atlasV = (tileRow + fract(vUV.y)) * ATLAS_TILE_SIZE.
        // Bottom-left
        iconVerts[vertOffset + 0]  = ix;
        iconVerts[vertOffset + 1]  = iy - ICON_H;
        iconVerts[vertOffset + 2]  = 0.0f;
        iconVerts[vertOffset + 3]  = 0.0f;
        iconVerts[vertOffset + 4]  = 1.0f;  // uvY=1 at bottom → atlas bottom
        iconVerts[vertOffset + 5]  = tileColF;
        iconVerts[vertOffset + 6]  = tileRowF;

        // Bottom-right
        iconVerts[vertOffset + 7]  = ix + ICON_W;
        iconVerts[vertOffset + 8]  = iy - ICON_H;
        iconVerts[vertOffset + 9]  = 0.0f;
        iconVerts[vertOffset + 10] = 1.0f;
        iconVerts[vertOffset + 11] = 1.0f;  // uvY=1 at bottom → atlas bottom
        iconVerts[vertOffset + 12] = tileColF;
        iconVerts[vertOffset + 13] = tileRowF;

        // Top-right
        iconVerts[vertOffset + 14] = ix + ICON_W;
        iconVerts[vertOffset + 15] = iy;
        iconVerts[vertOffset + 16] = 0.0f;
        iconVerts[vertOffset + 17] = 1.0f;
        iconVerts[vertOffset + 18] = 0.0f;  // uvY=0 at top → atlas top
        iconVerts[vertOffset + 19] = tileColF;
        iconVerts[vertOffset + 20] = tileRowF;

        // Bottom-left (dup)
        iconVerts[vertOffset + 21] = ix;
        iconVerts[vertOffset + 22] = iy - ICON_H;
        iconVerts[vertOffset + 23] = 0.0f;
        iconVerts[vertOffset + 24] = 0.0f;
        iconVerts[vertOffset + 25] = 1.0f;  // uvY=1 at bottom → atlas bottom
        iconVerts[vertOffset + 26] = tileColF;
        iconVerts[vertOffset + 27] = tileRowF;

        // Top-right (dup)
        iconVerts[vertOffset + 28] = ix + ICON_W;
        iconVerts[vertOffset + 29] = iy;
        iconVerts[vertOffset + 30] = 0.0f;
        iconVerts[vertOffset + 31] = 1.0f;
        iconVerts[vertOffset + 32] = 0.0f;  // uvY=0 at top → atlas top
        iconVerts[vertOffset + 33] = tileColF;
        iconVerts[vertOffset + 34] = tileRowF;

        // Top-left
        iconVerts[vertOffset + 35] = ix;
        iconVerts[vertOffset + 36] = iy;
        iconVerts[vertOffset + 37] = 0.0f;
        iconVerts[vertOffset + 38] = 0.0f;
        iconVerts[vertOffset + 39] = 0.0f;  // uvY=0 at top → atlas top
        iconVerts[vertOffset + 40] = tileColF;
        iconVerts[vertOffset + 41] = tileRowF;

        vertOffset += 6 * 7;
    }

    if (vertOffset > 0)
    {
        // Create temporary VAO/VBO for icon quads
        unsigned int iconVAO, iconVBO;
        glGenVertexArrays(1, &iconVAO);
        glGenBuffers(1, &iconVBO);
        glBindVertexArray(iconVAO);
        glBindBuffer(GL_ARRAY_BUFFER, iconVBO);
        glBufferData(GL_ARRAY_BUFFER, vertOffset * sizeof(float), iconVerts, GL_STREAM_DRAW);

        // Position (location 0) - vec3
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        // UV (location 1) - vec2
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);

        // TileUV (location 2) - vec2
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(5 * sizeof(float)));
        glEnableVertexAttribArray(2);

        glDrawArrays(GL_TRIANGLES, 0, vertOffset / 7);

        glDeleteBuffers(1, &iconVBO);
        glDeleteVertexArrays(1, &iconVAO);
    }

    // =========================================================================
    // Pass 2b: Tool slot icons (colored quad + letter label)
    // =========================================================================
    // For tool slots, draw a colored square with a single-character label
    // (P = Pickaxe, S = Shovel, A = Axe) using the FPS font.
    // Uses the overlay shader for the colored background quad, then the FPS
    // shader for the letter.
    {
        // Tool slot background colors (distinct per tool type)
        constexpr glm::vec3 PICKAXE_COLOR(0.6f, 0.4f, 0.2f);  // brown
        constexpr glm::vec3 SHOVEL_COLOR(0.3f, 0.5f, 0.3f);   // green
        constexpr glm::vec3 AXE_COLOR(0.5f, 0.3f, 0.5f);      // purple

        // Tool letter labels
        constexpr char PICKAXE_LABEL = 'P';
        constexpr char SHOVEL_LABEL  = 'S';
        constexpr char AXE_LABEL     = 'A';

        // Reuse the overlay shader for colored quads
        if (m_overlayShader != 0)
        {
            glUseProgram(m_overlayShader);
            glm::mat4 identity2(1.0f);
            glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &identity2[0][0]);
            glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &identity2[0][0]);
            glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &uiProjection[0][0]);

            // Enable blending for the colored quad
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            // Build colored quad vertices for tool slots
            // Each tool slot gets a colored square at the icon position
            float toolVerts[9 * 6 * 3];  // 9 slots * 6 verts * 3 floats (pos only)
            int toolVertOffset = 0;

            for (int i = 0; i < NUM_SLOTS; ++i)
            {
                if (hotbar[i].type != HotbarSlot::SlotType::Tool) continue;

                glm::vec3 color;
                switch (hotbar[i].getToolType())
                {
                    case ToolType::Pickaxe: color = PICKAXE_COLOR; break;
                    case ToolType::Shovel:  color = SHOVEL_COLOR;  break;
                    case ToolType::Axe:     color = AXE_COLOR;     break;
                    default:                color = glm::vec3(0.5f); break;
                }

                float ix = START_X + i * (SLOT_SIZE_NDC + SLOT_GAP_NDC) + ICON_PAD_X;
                float iy = START_Y - ICON_PAD_Y;

                // 6 vertices (2 triangles) for the colored quad
                // Bottom-left
                toolVerts[toolVertOffset + 0]  = ix;
                toolVerts[toolVertOffset + 1]  = iy - ICON_H;
                toolVerts[toolVertOffset + 2]  = 0.0f;
                // Bottom-right
                toolVerts[toolVertOffset + 3]  = ix + ICON_W;
                toolVerts[toolVertOffset + 4]  = iy - ICON_H;
                toolVerts[toolVertOffset + 5]  = 0.0f;
                // Top-right
                toolVerts[toolVertOffset + 6]  = ix + ICON_W;
                toolVerts[toolVertOffset + 7]  = iy;
                toolVerts[toolVertOffset + 8]  = 0.0f;
                // Bottom-left (dup)
                toolVerts[toolVertOffset + 9]  = ix;
                toolVerts[toolVertOffset + 10] = iy - ICON_H;
                toolVerts[toolVertOffset + 11] = 0.0f;
                // Top-right (dup)
                toolVerts[toolVertOffset + 12] = ix + ICON_W;
                toolVerts[toolVertOffset + 13] = iy;
                toolVerts[toolVertOffset + 14] = 0.0f;
                // Top-left
                toolVerts[toolVertOffset + 15] = ix;
                toolVerts[toolVertOffset + 16] = iy;
                toolVerts[toolVertOffset + 17] = 0.0f;

                toolVertOffset += 6 * 3;
            }

            if (toolVertOffset > 0)
            {
                unsigned int toolVAO, toolVBO;
                glGenVertexArrays(1, &toolVAO);
                glGenBuffers(1, &toolVBO);
                glBindVertexArray(toolVAO);
                glBindBuffer(GL_ARRAY_BUFFER, toolVBO);
                glBufferData(GL_ARRAY_BUFFER, toolVertOffset * sizeof(float), toolVerts, GL_STREAM_DRAW);

                // Position (location 0) - vec3
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
                glEnableVertexAttribArray(0);

                // Set color uniform for each tool type (we batch all tools with one color)
                // Since tools have different colors, we draw each tool slot individually
                // Reset and draw per-slot
                glBindBuffer(GL_ARRAY_BUFFER, toolVBO);

                int toolSlotIndex = 0;
                for (int i = 0; i < NUM_SLOTS; ++i)
                {
                    if (hotbar[i].type != HotbarSlot::SlotType::Tool) continue;

                    glm::vec3 color;
                    switch (hotbar[i].getToolType())
                    {
                        case ToolType::Pickaxe: color = PICKAXE_COLOR; break;
                        case ToolType::Shovel:  color = SHOVEL_COLOR;  break;
                        case ToolType::Axe:     color = AXE_COLOR;     break;
                        default:                color = glm::vec3(0.5f); break;
                    }

                    glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), color.r, color.g, color.b, 0.8f);

                    // Draw 6 vertices (2 triangles) for this tool slot
                    glDrawArrays(GL_TRIANGLES, toolSlotIndex * 6, 6);
                    ++toolSlotIndex;
                }

                glDeleteBuffers(1, &toolVBO);
                glDeleteVertexArrays(1, &toolVAO);
            }

            glDisable(GL_BLEND);
        }

        // (No letter labels — colored quad is sufficient visual distinction)
    }

    // =========================================================================
    // Pass 3: Selection highlight overlay (bright border on selected slot)
    // =========================================================================
    if (m_overlayShader != 0)
    {
        glUseProgram(m_overlayShader);

        glm::mat4 identity2(1.0f);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &identity2[0][0]);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &identity2[0][0]);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &uiProjection[0][0]);

        // Draw a bright border around the selected slot
        float sx = START_X + selectedSlot * (SLOT_SIZE_NDC + SLOT_GAP_NDC);
        float sy = START_Y;

        // Border thickness (fraction of slot size)
        constexpr float BORDER = 0.002f;

        // We draw 4 thin rectangles (top, bottom, left, right borders)
        // Top border
        float topVerts[] = {
            sx,              sy, 0.0f,
            sx + SLOT_SIZE_NDC, sy, 0.0f,
            sx + SLOT_SIZE_NDC, sy + BORDER, 0.0f,
            sx,              sy, 0.0f,
            sx + SLOT_SIZE_NDC, sy + BORDER, 0.0f,
            sx,              sy + BORDER, 0.0f
        };
        unsigned int topVAO, topVBO;
        glGenVertexArrays(1, &topVAO);
        glGenBuffers(1, &topVBO);
        glBindVertexArray(topVAO);
        glBindBuffer(GL_ARRAY_BUFFER, topVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(topVerts), topVerts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 1.0f, 1.0f, 1.0f, 0.9f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDeleteBuffers(1, &topVBO);
        glDeleteVertexArrays(1, &topVAO);

        // Bottom border
        float botVerts[] = {
            sx,              sy - SLOT_SIZE_NDC - BORDER, 0.0f,
            sx + SLOT_SIZE_NDC, sy - SLOT_SIZE_NDC - BORDER, 0.0f,
            sx + SLOT_SIZE_NDC, sy - SLOT_SIZE_NDC, 0.0f,
            sx,              sy - SLOT_SIZE_NDC - BORDER, 0.0f,
            sx + SLOT_SIZE_NDC, sy - SLOT_SIZE_NDC, 0.0f,
            sx,              sy - SLOT_SIZE_NDC, 0.0f
        };
        unsigned int botVAO, botVBO;
        glGenVertexArrays(1, &botVAO);
        glGenBuffers(1, &botVBO);
        glBindVertexArray(botVAO);
        glBindBuffer(GL_ARRAY_BUFFER, botVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(botVerts), botVerts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 1.0f, 1.0f, 1.0f, 0.9f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDeleteBuffers(1, &botVBO);
        glDeleteVertexArrays(1, &botVAO);

        // Left border
        float leftVerts[] = {
            sx,              sy, 0.0f,
            sx + BORDER,     sy, 0.0f,
            sx + BORDER,     sy - SLOT_SIZE_NDC, 0.0f,
            sx,              sy, 0.0f,
            sx + BORDER,     sy - SLOT_SIZE_NDC, 0.0f,
            sx,              sy - SLOT_SIZE_NDC, 0.0f
        };
        unsigned int leftVAO, leftVBO;
        glGenVertexArrays(1, &leftVAO);
        glGenBuffers(1, &leftVBO);
        glBindVertexArray(leftVAO);
        glBindBuffer(GL_ARRAY_BUFFER, leftVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(leftVerts), leftVerts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 1.0f, 1.0f, 1.0f, 0.9f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDeleteBuffers(1, &leftVBO);
        glDeleteVertexArrays(1, &leftVAO);

        // Right border
        float rightVerts[] = {
            sx + SLOT_SIZE_NDC - BORDER, sy, 0.0f,
            sx + SLOT_SIZE_NDC,          sy, 0.0f,
            sx + SLOT_SIZE_NDC,          sy - SLOT_SIZE_NDC, 0.0f,
            sx + SLOT_SIZE_NDC - BORDER, sy, 0.0f,
            sx + SLOT_SIZE_NDC,          sy - SLOT_SIZE_NDC, 0.0f,
            sx + SLOT_SIZE_NDC - BORDER, sy - SLOT_SIZE_NDC, 0.0f
        };
        unsigned int rightVAO, rightVBO;
        glGenVertexArrays(1, &rightVAO);
        glGenBuffers(1, &rightVBO);
        glBindVertexArray(rightVAO);
        glBindBuffer(GL_ARRAY_BUFFER, rightVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(rightVerts), rightVerts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 1.0f, 1.0f, 1.0f, 0.9f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDeleteBuffers(1, &rightVBO);
        glDeleteVertexArrays(1, &rightVAO);
    }

    // =========================================================================
    // Pass 4: Mining progress bar (above hotbar, visible only when mining)
    // =========================================================================
    if (breakProgress > 0.0f && m_overlayShader != 0)
    {
        glUseProgram(m_overlayShader);

        glm::mat4 progIdentity(1.0f);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uModel"), 1, GL_FALSE, &progIdentity[0][0]);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uView"), 1, GL_FALSE, &progIdentity[0][0]);
        glUniformMatrix4fv(glGetUniformLocation(m_overlayShader, "uProjection"), 1, GL_FALSE, &uiProjection[0][0]);

        // Progress bar dimensions: spans the hotbar width, sits just above it
        constexpr float BAR_HEIGHT = 0.008f;
        float barY = START_Y + 0.005f;  // Just above the hotbar slots
        float barLeft = START_X;
        float barRight = START_X + TOTAL_WIDTH;
        float filledRight = barLeft + (barRight - barLeft) * breakProgress;

        // Background bar (dark)
        float bgVerts[] = {
            barLeft,  barY, 0.0f,
            barRight, barY, 0.0f,
            barRight, barY + BAR_HEIGHT, 0.0f,
            barLeft,  barY, 0.0f,
            barRight, barY + BAR_HEIGHT, 0.0f,
            barLeft,  barY + BAR_HEIGHT, 0.0f
        };
        unsigned int bgVAO, bgVBO;
        glGenVertexArrays(1, &bgVAO);
        glGenBuffers(1, &bgVBO);
        glBindVertexArray(bgVAO);
        glBindBuffer(GL_ARRAY_BUFFER, bgVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(bgVerts), bgVerts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 0.2f, 0.2f, 0.2f, 0.7f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDeleteBuffers(1, &bgVBO);
        glDeleteVertexArrays(1, &bgVAO);

        // Filled bar (white, width = breakProgress * totalWidth)
        float fillVerts[] = {
            barLeft,  barY, 0.0f,
            filledRight, barY, 0.0f,
            filledRight, barY + BAR_HEIGHT, 0.0f,
            barLeft,  barY, 0.0f,
            filledRight, barY + BAR_HEIGHT, 0.0f,
            barLeft,  barY + BAR_HEIGHT, 0.0f
        };
        unsigned int fillVAO, fillVBO;
        glGenVertexArrays(1, &fillVAO);
        glGenBuffers(1, &fillVBO);
        glBindVertexArray(fillVAO);
        glBindBuffer(GL_ARRAY_BUFFER, fillVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(fillVerts), fillVerts, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glUniform4f(glGetUniformLocation(m_overlayShader, "uColor"), 1.0f, 1.0f, 1.0f, 0.9f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDeleteBuffers(1, &fillVBO);
        glDeleteVertexArrays(1, &fillVAO);
    }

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


