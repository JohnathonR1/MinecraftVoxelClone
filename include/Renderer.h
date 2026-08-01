// =============================================================================
// Renderer.h
// =============================================================================
// Purpose: Manages OpenGL state and 3D rendering.
//
// This class is responsible for:
//   1. Initializing OpenGL state (depth testing, face culling, viewport, clear color)
//   2. Managing the shader program used for rendering
//   3. Setting up the view and projection matrices each frame
//   4. Issuing draw calls to render geometry (chunk meshes)
//   5. Clearing the framebuffer each frame
//
// Why this class exists:
//   - Encapsulates all OpenGL rendering state and operations
//   - Provides a clean render() interface that the main loop calls
//   - Separates rendering concerns from game logic
//   - Makes it easy to add new rendering features (textures, lighting, etc.)
//   - Centralizes OpenGL resource creation and cleanup
//
// How it communicates with other systems:
//   - The main game loop calls render() each frame with the current Camera
//     and a ChunkMesh to draw
//   - Uses Window to get the framebuffer size for viewport and aspect ratio
//   - Uses Shader to set uniforms and bind the shader program
//   - Uses Camera to get view and projection matrices
// =============================================================================

#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>
#include "Block.h"
#include "Tool.h"

// Forward declarations
class Window;
class Camera;
class Shader;
class ChunkMesh;

/**
 * @class Renderer
 * @brief Manages all rendering operations and OpenGL state.
 *
 * Handles OpenGL initialization, shader management, matrix updates,
 * and draw call issuance for rendering chunk meshes.
 */
class Renderer
{
public:
    /**
     * @brief Construct a new Renderer.
     *
     * @param window Pointer to the Window for viewport and aspect ratio info.
     */
    Renderer(Window* window);

    /**
     * @brief Destroy the Renderer and free OpenGL resources.
     */
    ~Renderer();

    // Delete copy semantics (manages unique OpenGL resources)
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /**
     * @brief Initialize OpenGL state and create rendering resources.
     *
     * Must be called once after construction and after the OpenGL context
     * is current. Sets up:
     *   - Viewport
     *   - Depth testing
     *   - Face culling
     *   - Clear color
     *   - Shader program
     *
     * @return true if initialization succeeded.
     * @return false if initialization failed (e.g., shader compilation error).
     */
    bool initialize();

    /**
     * @brief Clear the framebuffer for a new frame.
     *
     * Must be called ONCE per frame before any renderMesh() calls.
     * Clears both the color buffer and depth buffer.
     */
    void clear();

    /**
     * @brief Set up view/projection matrices and render a single mesh.
     *
     * Called once per chunk mesh per frame.
     * Does NOT clear the screen - that's done by clear().
     *
     * The visualBobOffset is a purely visual camera offset (e.g., head bob)
     * that is applied to the camera position when computing the view matrix
     * and fog position. It does NOT modify the Camera's stored position.
     *
     * @param camera          Pointer to the Camera for view/projection matrices.
     * @param mesh            Pointer to the ChunkMesh to render (can be null).
     * @param visualBobOffset Visual offset to add to camera position (world space).
     */
    void renderMesh(const Camera* camera, const ChunkMesh* mesh, const glm::vec3& visualBobOffset = glm::vec3(0.0f));

    /**
     * @brief Render a highlighted quad on the face of a block being looked at.
     *
     * Draws a single quad aligned to the hit face normal, slightly offset
     * from the block face to prevent z-fighting. The quad is rendered with
     * a bright semi-transparent overlay (cyan/white with ~0.4 alpha).
     *
     * This is rendered AFTER the world geometry so it appears on top.
     * Depth testing is enabled so the highlight is hidden behind intervening
     * geometry.
     *
     * @param blockX   World X coordinate of the hit block.
     * @param blockY   World Y coordinate of the hit block.
     * @param blockZ   World Z coordinate of the hit block.
     * @param faceNormal The normal of the face being looked at (e.g., (0,1,0) for top).
     */
    void renderFaceHighlight(int blockX, int blockY, int blockZ, const glm::ivec3& faceNormal, float breakIntensity = 0.0f);

    /**
     * @brief Render a semi-transparent ghost block at the placement position.
     *
     * Draws a ghostly outline of a block at the position where a new block
     * would be placed. The ghost block is semi-transparent (alpha ~0.3)
     * and is rendered with depth testing enabled but depth writing disabled,
     * so it appears to float in place without affecting the depth buffer.
     *
     * Only rendered if:
     *   - A block is currently being looked at (within reach)
     *   - The placement position is empty (Air block)
     *
     * @param blockX   World X coordinate of the placement position.
     * @param blockY   World Y coordinate of the placement position.
     * @param blockZ   World Z coordinate of the placement position.
     */
    void renderGhostBlock(int blockX, int blockY, int blockZ);

    /**
     * @brief Render an entity as a colored cube at the given world position.
     *
     * Reuses the ghost block VAO (unit cube mesh) with the overlay shader.
     * The cube is rendered with a solid color and full opacity, with depth
     * testing enabled so it is occluded by world geometry.
     *
     * @param position  World-space center position of the entity cube.
     * @param color     RGB color of the entity (default: red).
     */
    void renderEntity(const glm::vec3& position, const glm::vec3& color = glm::vec3(1.0f, 0.2f, 0.2f));

    /**
     * @brief Render a 2D crosshair overlay at the center of the screen.
     *
     * Draws a simple crosshair using OpenGL lines. The crosshair consists of
     * two perpendicular lines (horizontal and vertical) centered on the screen.
     * This is rendered AFTER the 3D scene using an orthographic projection
     * that matches the screen dimensions.
     *
     * The crosshair is always visible regardless of world geometry and provides
     * a clear aiming reference for block interaction.
     */
    void renderCrosshair();

    /**
     * @brief Render the 9-slot hotbar UI at the bottom-center of the screen.
     *
     * Draws 9 rectangular slots with the selected slot highlighted. Each slot
     * shows a short label for the block type it contains. Rendered in NDC
     * space using the FPS font texture for text.
     *
     * @param hotbar         Array of 9 HotbarSlot values (one per slot).
     * @param selectedSlot   0-based index of the currently selected slot.
     * @param breakProgress  Mining progress ratio [0,1], or 0 if not mining.
     */
    void renderHotbar(const HotbarSlot* hotbar, int selectedSlot, float breakProgress = 0.0f);

    /**
     * @brief Render a simple health bar overlay.
     *
     * Draws a background bar and a filled portion representing current health.
     * Rendered in screen-space using the overlay shader.
     *
     * @param currentHealth Current player health value.
     * @param maxHealth     Maximum player health value.
     */
    void renderHealthBar(float currentHealth, float maxHealth);

    /**
     * @brief Render a simple death/respawn prompt overlay.
     *
     * Draws a centered translucent panel and a blocky "R" cue to indicate
     * the player is dead and can press R to respawn.
     */
    void renderDeathPrompt();

    /**
     * @brief Render one complete, non-interactive menu screen.
     *
     * Draws a dark backdrop, centered panel, title, up to five option rows,
     * a highlight behind the selected row, and an optional status message.
     * The method only renders the supplied state; input and menu behavior stay
     * outside Renderer.
     *
     * @param title         Heading displayed at the top of the panel.
     * @param rows          Option labels to display, up to five visible rows.
     * @param selectedRow   Zero-based highlighted row, or an invalid index for none.
     * @param statusMessage Optional message displayed along the panel bottom.
     * @param totalRowCount Total rows in the full list. When this is larger
     *                      than rows.size(), a proportional scrollbar appears.
     * @param firstVisibleRow Index of rows[0] in the full scrollable list.
     */
    void renderMenuScreen(const std::string& title,
                          const std::vector<std::string>& rows,
                          int selectedRow,
                          const std::string& statusMessage = "",
                          std::size_t totalRowCount = 0,
                          std::size_t firstVisibleRow = 0);

    /**
     * @brief Render statistics overlay in the top-left corner of the screen.
     *
     * Displays three values:
     *   - FPS: Frames per second (calculated by counting frames over 1 second)
     *   - Loaded Chunks: Number of chunks currently loaded in memory (m_chunks.size())
     *   - Rendered Chunks: Number of chunks actually submitted for rendering this frame
     *
     * All values are rendered as digit quads using a procedurally-generated
     * bitmap font texture. The overlay is rendered in NDC space (no 3D transforms)
     * and is always visible.
     *
     * All values should be updated once per second by the main loop for stability.
     *
     * @param fps            Current frames-per-second value.
     * @param loadedChunks   Number of chunks loaded in memory.
     * @param renderedChunks Number of chunks actually rendered this frame.
     */
    void renderFPS(int fps, int loadedChunks, int renderedChunks);

    /**
     * @brief Render a debug overlay showing tool speed multipliers.
     *
     * Displays in the top-right corner:
     *   [DEBUG TOOL SPEED]
     *   Pickaxe: 4.0x
     *   Shovel: 2.5x
     *   Axe: 3.0x
     *
     * Uses the FPS font shader for text rendering.
     */
    void renderToolDebug();

    /**
     * @brief Render a wireframe cube around the targeted block position.
     *
     * This replaces the old ghost block placement preview. It renders a
     * bright cyan/yellow wireframe cube slightly expanded (+0.01f) to
     * avoid z-fighting. Uses glPolygonMode(GL_LINE) and restores to FILL.
     *
     * @param blockX   World X coordinate of the targeted block.
     * @param blockY   World Y coordinate of the targeted block.
     * @param blockZ   World Z coordinate of the targeted block.
     */
    void renderTargetWireframe(int blockX, int blockY, int blockZ);

    /**
     * @brief Handle window resize events.
     *
     * Updates the OpenGL viewport to match the new framebuffer size.
     * Should be called when the window is resized.
     *
     * @param width  New framebuffer width in pixels.
     * @param height New framebuffer height in pixels.
     */
    void onResize(int width, int height);

    /**
     * @brief Get the shader program used by the renderer.
     *
     * @return Shader* Pointer to the shader (can be used to set uniforms).
     */
    Shader* getShader() const { return m_shader; }

private:
    /**
     * @brief Load the texture atlas image and create an OpenGL texture.
     *
     * Reads the atlas PNG file from disk, creates an OpenGL texture object,
     * uploads the image data, and sets up texture parameters (filtering, wrapping).
     * The texture is bound to texture unit 0 for use by the main shader.
     *
     * @return true if the texture was loaded successfully.
     */
    bool initTextureAtlas();

    /**
     * @brief Destroy the texture atlas OpenGL texture.
     */
    void destroyTextureAtlas();

    /**
     * @brief Initialize the crosshair VAO and VBO for line rendering.
     *
     * Creates a simple vertex buffer with the crosshair line endpoints.
     * The crosshair is rendered as two perpendicular lines centered at
     * the origin in NDC space.
     */
    void initCrosshair();

    /**
     * @brief Destroy the crosshair VAO and VBO.
     */
    void destroyCrosshair();

    /**
     * @brief Initialize the overlay shader for face highlight and ghost block.
     *
     * This shader supports alpha blending and takes a color uniform.
     * It uses the same view/projection matrices as the main shader.
     */
    void initOverlayShader();

    /**
     * @brief Destroy the overlay shader program.
     */
    void destroyOverlayShader();

    /** @brief Create the reusable VAO/VBO used by solid menu geometry. */
    void initMenuUI();

    /** @brief Destroy the reusable menu geometry buffers. */
    void destroyMenuUI();

    /**
     * @brief Initialize the ghost block VAO and VBO.
     *
     * Creates a unit cube mesh (12 triangles, 36 vertices) for the
     * ghost block rendering. The cube is centered at the origin and
     * will be translated to the placement position via the model matrix.
     */
    void initGhostBlock();

    /**
     * @brief Destroy the ghost block VAO and VBO.
     */
    void destroyGhostBlock();

    /**
     * @brief Initialize the FPS counter rendering resources.
     *
     * Generates a bitmap font texture with digits 0-9 and creates
     * the shader program and VAO/VBO for rendering digit quads.
     */
    void initFPS();

    /**
     * @brief Destroy the FPS counter rendering resources.
     */
    void destroyFPS();

    /**
     * @brief Generate a bitmap font texture with digits 0-9.
     *
     * Creates a simple 10-column grid texture where each column
     * contains a 7-segment-style digit rendered as white-on-black.
     * The texture is 80x12 pixels (10 digits x 8 pixels wide, 12 pixels tall).
     *
     * @return unsigned int OpenGL texture handle for the font atlas.
     */
    unsigned int createFontTexture();

    // =========================================================================
    // Rendering Resources
    // =========================================================================

    Shader* m_shader;       ///< The shader program used for rendering
    Window* m_window;       ///< Pointer to the window (not owned)

    // =========================================================================
    // Crosshair Resources
    // =========================================================================

    unsigned int m_crosshairVAO;    ///< VAO for crosshair line rendering
    unsigned int m_crosshairVBO;    ///< VBO for crosshair vertex data
    unsigned int m_crosshairShader; ///< Simple shader for crosshair rendering

    // =========================================================================
    // Overlay Shader Resources (face highlight + ghost block)
    // =========================================================================

    unsigned int m_overlayShader;   ///< Shader program for overlay rendering

    // Reusable dynamic buffers for menu panels, rows, and bitmap text.
    unsigned int m_menuVAO;
    unsigned int m_menuVBO;

    // =========================================================================
    // Ghost Block Resources
    // =========================================================================

    unsigned int m_ghostVAO;        ///< VAO for ghost block cube
    unsigned int m_ghostVBO;        ///< VBO for ghost block vertex data
    unsigned int m_ghostIndexCount; ///< Number of indices for ghost block

    // =========================================================================
    // Texture Atlas Resources
    // =========================================================================

    unsigned int m_atlasTexture;    ///< OpenGL texture handle for the atlas

    // =========================================================================
    // FPS Counter Resources
    // =========================================================================

    unsigned int m_fpsVAO;          ///< VAO for FPS digit quads
    unsigned int m_fpsVBO;          ///< VBO for FPS digit vertex data
    unsigned int m_fpsShader;       ///< Shader for FPS text rendering
    unsigned int m_fpsFontTexture;  ///< Bitmap font texture (digits 0-9)

    // =========================================================================
    // Cached Matrices (for overlay rendering)
    // =========================================================================
    // These matrices are stored from the last renderMesh() call so they can
    // be reused by the face highlight and ghost block overlay renderers,
    // which use a separate shader program and need to set their own uniforms.

    glm::mat4 m_lastView;           ///< Last view matrix from renderMesh()
    glm::mat4 m_lastProjection;     ///< Last projection matrix from renderMesh()

};
