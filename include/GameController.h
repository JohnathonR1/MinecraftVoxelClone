// =============================================================================
// GameController.h
// =============================================================================
// Purpose: Centralizes gameplay actions (block interaction, hotbar selection)
//          that were previously scattered inline in main.cpp.
//
// This class is responsible for:
//   1. Raycasting to determine which block the player is looking at
//   2. Hold-to-break block mechanic (with progress tracking)
//   3. Block placement (with player-intersection safety check)
//   4. Hotbar slot selection (number keys + scroll wheel)
//   5. Providing selected block state for rendering (highlight, ghost block)
//
// Why this class exists:
//   - Extracts block interaction logic from main.cpp into a clean interface
//   - Separates input interpretation (what the player wants to do) from
//     raw input state (what keys/mouse are doing)
//   - Provides a single source of truth for selected block and break state
//   - Makes it easy to add new gameplay actions without bloating main.cpp
//   - Future entity/mob systems can use the same pattern
//
// How it communicates with other systems:
//   - InputManager: reads raw input state (keys, mouse buttons, scroll)
//   - World: performs block queries and modifications via setBlock/getBlockTypeAt
//   - PlayerController: queries player position for placement safety checks
//   - Camera: provides position/direction for raycasting
//   - Renderer: (indirectly) the main loop reads selectedBlock state to
//     decide what to render (highlight, ghost block)
//
// Data Flow:
// ==========
//   main.cpp calls updateBlockInteraction() each frame (PHASE 6)
//     |
//     v
//   GameController performs raycast → updates selectedBlock
//     |
//     v
//   GameController processes hotbar input → updates selectedSlot
//     |
//     v
//   GameController processes hold-to-break → modifies world blocks
//     |
//     v
//   GameController processes block placement → modifies world blocks
//     |
//     v
//   main.cpp reads selectedBlock state for rendering
// =============================================================================

#pragma once

#include "Block.h"
#include "Raycast.h"

#include <glm/glm.hpp>

#include <array>

// Forward declarations
class InputManager;
class World;
class PlayerController;
class Camera;

/**
 * @struct SelectedBlock
 * @brief Contains the result of the current frame's raycast for block
 *        interaction.
 *
 * This is the single source of truth for what block the player is looking at.
 * It is used by:
 *   - Block breaking (left click)
 *   - Block placement (right click)
 *   - Face highlight rendering
 *   - Ghost block rendering
 */
struct SelectedBlock
{
    bool hit = false;              ///< Whether a block is currently targeted
    glm::ivec3 position;           ///< World coordinates of the targeted block
    glm::ivec3 adjacentPosition;   ///< World coordinates of the empty space before the hit
    glm::ivec3 hitNormal;          ///< Normal of the face being looked at
    float distance = 0.0f;         ///< Distance from camera to hit point
};

/**
 * @class GameController
 * @brief Centralizes gameplay actions and block interaction logic.
 *
 * Handles raycasting, block breaking (hold-to-break), block placement,
 * and hotbar selection. Provides clean accessors for rendering state.
 */
class GameController
{
public:
    /**
     * @brief Construct a new GameController.
     *
     * @param inputManager    Reference to the input system.
     * @param world           Reference to the world for block operations.
     * @param playerController Reference to the player for position queries.
     * @param camera          Reference to the camera for raycasting.
     */
    GameController(InputManager& inputManager,
                   World& world,
                   PlayerController& playerController,
                   Camera& camera);

    /**
     * @brief Destroy the GameController.
     */
    ~GameController() = default;

    // Delete copy semantics (manages unique breaking state)
    GameController(const GameController&) = delete;
    GameController& operator=(const GameController&) = delete;

    // =========================================================================
    // Per-Frame Update
    // =========================================================================

    /**
     * @brief Update all gameplay actions for one frame.
     *
     * Must be called once per frame in the main game loop, AFTER chunk
     * streaming (PHASE 5) but BEFORE rendering (PHASE 7).
     *
     * Performs:
     *   1. Raycast to find targeted block
     *   2. Hotbar slot selection (number keys + scroll wheel)
     *   3. Hold-to-break block mining
     *   4. Block placement (right click)
     *
     * @param deltaTime Time elapsed since the last frame in seconds.
     */
    void update(float deltaTime);

    // =========================================================================
    // State Accessors (for rendering)
    // =========================================================================

    /**
     * @brief Get the currently selected block (targeted by crosshair).
     *
     * @return const SelectedBlock& The current selection state.
     */
    const SelectedBlock& getSelectedBlock() const { return m_selectedBlock; }

    /**
     * @brief Get the current mining progress ratio for the hotbar progress bar.
     *
     * @return float Mining progress in [0.0, 1.0], or 0.0 if not mining.
     */
    float getBreakRatio() const { return m_breakRatio; }

    /**
     * @brief Get the break charge intensity for visual feedback (highlight alpha).
     *
     * This is a purely cosmetic value that ramps up while holding left click
     * on a block and decays rapidly when released.
     *
     * @return float Break intensity in [0.0, 1.0].
     */
    float getBreakIntensity() const { return m_breakIntensity; }

    // =========================================================================
    // Hotbar Accessors
    // =========================================================================

    /**
     * @brief Get the hotbar block type array.
     *
     * @return const BlockType* Pointer to the 9-element hotbar array.
     */
    const BlockType* getHotbar() const { return m_hotbar.data(); }

    /**
     * @brief Get the currently selected hotbar slot index.
     *
     * @return int 0-based slot index [0, 8].
     */
    int getSelectedSlot() const { return m_selectedSlot; }

private:
    // =========================================================================
    // Internal Methods
    // =========================================================================

    /**
     * @brief Perform a raycast and update the selected block state.
     *
     * Casts a ray from the camera position in the camera's forward direction.
     * If a solid block is hit within REACH_DISTANCE, m_selectedBlock is updated.
     * Otherwise, m_selectedBlock.hit is set to false.
     */
    void updateRaycast();

    /**
     * @brief Process hotbar slot selection input.
     *
     * Handles number keys 1-9 and scroll wheel for slot selection.
     */
    void handleHotbarInput();

    /**
     * @brief Process hold-to-break block mining.
     *
     * Accumulates break progress while left click is held on the same block.
     * Resets progress if the target changes or the button is released.
     *
     * @param deltaTime Time elapsed since the last frame in seconds.
     */
    void handleBlockBreaking(float deltaTime);

    /**
     * @brief Process block placement on right click.
     *
     * Places the currently selected hotbar block at the adjacent position.
     * Includes a safety check to prevent placing blocks inside the player.
     */
    void handleBlockPlacement();

    /**
     * @brief Check if a block at the given position intersects the player's AABB.
     *
     * Used as a safety check for block placement to prevent self-trapping.
     *
     * @param blockX World X coordinate of the block.
     * @param blockY World Y coordinate of the block.
     * @param blockZ World Z coordinate of the block.
     * @return true if the block intersects the player's bounding box.
     */
    bool blockIntersectsPlayer(int blockX, int blockY, int blockZ) const;

    // =========================================================================
    // Dependencies (non-owning references)
    // =========================================================================

    InputManager&    m_inputManager;
    World&           m_world;
    PlayerController& m_playerController;
    Camera&          m_camera;

    // =========================================================================
    // Block Interaction State
    // =========================================================================

    SelectedBlock    m_selectedBlock;     ///< Current frame's raycast result
    glm::ivec3       m_breakingPos;       ///< Position of the block being broken
    float            m_breakProgress;     ///< Accumulated break time in seconds
    float            m_breakRatio;        ///< Mining progress ratio [0, 1] for UI
    float            m_breakHoldTime;     ///< Time holding left click (cosmetic)
    float            m_breakIntensity;    ///< Break visual intensity [0, 1]

    // =========================================================================
    // Hotbar State
    // =========================================================================

    /**
     * @brief 9-slot hotbar with block types.
     *
     * Slot 0 is selected by default (Stone).
     * Number keys 1-9 select the corresponding slot.
     */
    std::array<BlockType, 9> m_hotbar;

    int m_selectedSlot;  ///< 0-based index of the currently selected slot
};
