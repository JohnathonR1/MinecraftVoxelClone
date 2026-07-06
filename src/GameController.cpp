// =============================================================================
// GameController.cpp
// =============================================================================
// Implementation of the GameController class.
//
// This file implements all gameplay actions that were previously inline
// in main.cpp's game loop. The logic is identical — only the structure
// has changed.
//
// Extracted from main.cpp:
//   - Raycast + reach distance enforcement
//   - Hotbar slot selection (number keys + scroll wheel)
//   - Hold-to-break block mining
//   - Block placement with player-intersection safety check
//   - Break charge visual tracking (cosmetic highlight intensity)
// =============================================================================

#include "GameController.h"
#include "InputManager.h"
#include "World.h"
#include "PlayerController.h"
#include "Camera.h"
#include "Raycast.h"

#include <GLFW/glfw3.h>

#include <iostream>
#include <cmath>

// =============================================================================
// Constructor
// =============================================================================

GameController::GameController(InputManager& inputManager,
                               World& world,
                               PlayerController& playerController,
                               Camera& camera)
    : m_inputManager(inputManager)
    , m_world(world)
    , m_playerController(playerController)
    , m_camera(camera)
    , m_breakingPos(-999, -999, -999)
    , m_breakProgress(0.0f)
    , m_breakRatio(0.0f)
    , m_breakHoldTime(0.0f)
    , m_breakIntensity(0.0f)
    , m_selectedSlot(0)
{
    // Initialize hotbar with default block types
    m_hotbar = {
        BlockType::Stone,  // Slot 1 (key 1)
        BlockType::Dirt,   // Slot 2 (key 2)
        BlockType::Grass,  // Slot 3 (key 3)
        BlockType::Wood,   // Slot 4 (key 4)
        BlockType::Leaves, // Slot 5 (key 5)
        BlockType::Stone,  // Slot 6 (key 6)
        BlockType::Stone,  // Slot 7 (key 7)
        BlockType::Stone,  // Slot 8 (key 8)
        BlockType::Stone   // Slot 9 (key 9)
    };
}

// =============================================================================
// Per-Frame Update
// =============================================================================

void GameController::update(float deltaTime)
{
    // Step 1: Raycast to find the targeted block
    updateRaycast();

    // Step 2: Process hotbar slot selection
    handleHotbarInput();

    // Step 3: Process hold-to-break block mining
    handleBlockBreaking(deltaTime);

    // Step 4: Process block placement
    handleBlockPlacement();

    // Step 5: Update break charge visual (cosmetic highlight intensity)
    // Accumulate hold time while targeting a block and holding left click.
    // Decays rapidly when not holding or not targeting.
    if (m_selectedBlock.hit &&
        m_inputManager.isMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT) &&
        m_inputManager.isCursorCaptured())
    {
        m_breakHoldTime += deltaTime;
        if (m_breakHoldTime > 0.6f) m_breakHoldTime = 0.6f;
    }
    else
    {
        m_breakHoldTime -= deltaTime * 2.0f;
        if (m_breakHoldTime < 0.0f) m_breakHoldTime = 0.0f;
    }
    m_breakIntensity = m_breakHoldTime / 0.6f;  // 0.0 to 1.0
}

// =============================================================================
// Private Methods
// =============================================================================

void GameController::updateRaycast()
{
    // Get camera position and forward direction
    glm::vec3 camPos = m_camera.getPosition();
    glm::vec3 camFwd = m_camera.getForward();

    // [SAFETY] Check for NaN in camera position
    if (std::isnan(camPos.x) || std::isnan(camPos.y) || std::isnan(camPos.z))
    {
        static bool nanWarningPrinted = false;
        if (!nanWarningPrinted)
        {
            std::cerr << "[ERROR] Camera position contains NaN! "
                      << "Skipping block interaction this frame." << std::endl;
            nanWarningPrinted = true;
        }
        m_selectedBlock.hit = false;
        return;
    }

    // Verify raycast direction is normalized
    float fwdLen = glm::length(camFwd);
    if (std::abs(fwdLen - 1.0f) > 0.001f)
    {
        static bool fwdWarningPrinted = false;
        if (!fwdWarningPrinted)
        {
            std::cout << "[WARNING] Camera forward direction length is "
                      << fwdLen << " (expected 1.0). Raycast may be inaccurate."
                      << std::endl;
            fwdWarningPrinted = true;
        }
    }

    // Perform raycast
    RaycastResult result = Raycast::cast(camPos, camFwd, m_world);

    // Enforce reach distance
    bool withinReach = result.hit && (result.distance <= Raycast::REACH_DISTANCE);

    if (withinReach)
    {
        m_selectedBlock.hit = true;
        m_selectedBlock.position = result.hitPos;
        m_selectedBlock.adjacentPosition = result.previousPos;
        m_selectedBlock.hitNormal = result.hitNormal;
        m_selectedBlock.distance = result.distance;
    }
    else
    {
        m_selectedBlock.hit = false;
    }
}

void GameController::handleHotbarInput()
{
    // Number key selection (keys 1-9)
    for (int key = GLFW_KEY_1; key <= GLFW_KEY_9; ++key)
    {
        if (m_inputManager.isKeyJustPressed(key))
        {
            m_selectedSlot = key - GLFW_KEY_1;
        }
    }

    // Scroll wheel selection (only when cursor is captured)
    if (m_inputManager.isCursorCaptured())
    {
        float scrollOffset = m_inputManager.consumeScrollOffset();
        if (scrollOffset != 0.0f)
        {
            if (scrollOffset > 0.0f)
            {
                // Scroll up → next slot
                m_selectedSlot = (m_selectedSlot + 1) % 9;
            }
            else
            {
                // Scroll down → previous slot (with wrap-around)
                m_selectedSlot = (m_selectedSlot + 8) % 9;  // +8 ≡ -1 mod 9
            }
        }
    }
}

void GameController::handleBlockBreaking(float deltaTime)
{
    bool shouldBreak = m_selectedBlock.hit
                    && m_inputManager.isMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT)
                    && m_inputManager.isCursorCaptured();

    if (shouldBreak)
    {
        // Check if we're still targeting the same block
        if (m_breakingPos != m_selectedBlock.position)
        {
            // Started breaking a new block — reset progress
            m_breakingPos = m_selectedBlock.position;
            m_breakProgress = 0.0f;
        }

        // Get the block type at the target position
        BlockType targetType = m_world.getBlockTypeAt(m_breakingPos.x, m_breakingPos.y, m_breakingPos.z);
        float breakTime = getBlockBreakTime(targetType);

        if (breakTime > 0.0f)
        {
            m_breakProgress += deltaTime;
            m_breakRatio = m_breakProgress / breakTime;  // Expose for progress bar
            if (m_breakRatio >= 1.0f)
            {
                m_world.setBlock(m_breakingPos.x, m_breakingPos.y, m_breakingPos.z, BlockType::Air);
                m_breakProgress = 0.0f;
                m_breakRatio = 0.0f;
                m_breakingPos = glm::ivec3(-999, -999, -999);
            }
        }
        else
        {
            // Block is not breakable (e.g., Air) — reset
            m_breakProgress = 0.0f;
            m_breakingPos = glm::ivec3(-999, -999, -999);
        }
    }
    else
    {
        // Not holding left click, not targeting, or cursor released — reset
        m_breakProgress = 0.0f;
        m_breakingPos = glm::ivec3(-999, -999, -999);
    }
}

void GameController::handleBlockPlacement()
{
    // Right click placement (only when cursor is captured)
    if (m_inputManager.isMouseButtonJustPressed(GLFW_MOUSE_BUTTON_RIGHT) &&
        m_inputManager.isCursorCaptured())
    {
        if (m_selectedBlock.hit)
        {
            int placeX = m_selectedBlock.adjacentPosition.x;
            int placeY = m_selectedBlock.adjacentPosition.y;
            int placeZ = m_selectedBlock.adjacentPosition.z;

            // [SAFETY] Check if the target block would intersect the player's
            // bounding box. If so, cancel the placement to prevent self-trapping.
            if (!blockIntersectsPlayer(placeX, placeY, placeZ))
            {
                m_world.setBlock(placeX, placeY, placeZ, m_hotbar[m_selectedSlot]);
            }
            else
            {
                std::cout << "[SAFETY] Blocked placement at ("
                          << placeX << ", " << placeY << ", " << placeZ
                          << ") - would intersect player!" << std::endl;
            }
        }
    }
}

bool GameController::blockIntersectsPlayer(int blockX, int blockY, int blockZ) const
{
    glm::vec3 playerFeet = m_playerController.getFeetPosition();
    constexpr glm::vec3 HALF_EXTENTS(0.3f, 0.9f, 0.3f);

    // Player AABB: [playerMin, playerMax]
    glm::vec3 playerMin(
        playerFeet.x - HALF_EXTENTS.x,
        playerFeet.y,
        playerFeet.z - HALF_EXTENTS.z
    );
    glm::vec3 playerMax(
        playerFeet.x + HALF_EXTENTS.x,
        playerFeet.y + HALF_EXTENTS.y * 2.0f,
        playerFeet.z + HALF_EXTENTS.z
    );

    // Block AABB: [blockMin, blockMax] — a unit cube
    glm::vec3 blockMin(static_cast<float>(blockX),
                       static_cast<float>(blockY),
                       static_cast<float>(blockZ));
    glm::vec3 blockMax(static_cast<float>(blockX + 1),
                       static_cast<float>(blockY + 1),
                       static_cast<float>(blockZ + 1));

    // Check for overlap on all three axes (separating axis theorem)
    bool overlapX = (playerMin.x < blockMax.x) && (playerMax.x > blockMin.x);
    bool overlapY = (playerMin.y < blockMax.y) && (playerMax.y > blockMin.y);
    bool overlapZ = (playerMin.z < blockMax.z) && (playerMax.z > blockMin.z);

    return overlapX && overlapY && overlapZ;
}
