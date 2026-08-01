// =============================================================================
// main.cpp
// =============================================================================
// Entry point for the Minecraft-style Voxel Engine.
//
// This file implements the main game loop and ties all engine systems together.
//
// Architecture Overview:
// ======================
//
//   main.cpp (Game Loop)
//     |
//     |-- Window         (GLFW window + OpenGL context management)
//     |-- InputManager   (Keyboard/mouse input state)
//     |-- Camera         (First-person camera with WASD + mouse look)
//     |-- Renderer       (OpenGL state + draw calls)
//     |   |-- Shader     (Shader program compilation + uniform management)
//     |
//     |-- World          (Multi-chunk world management + dynamic streaming)
//     |   |-- Chunk      (Voxel data storage per chunk)
//     |   |-- ChunkMesh  (GPU resources per chunk)
//     |   |-- GreedyMeshBuilder (Optimized mesh generation with neighbor awareness)
//     |
//     |-- PlayerController (Player physics: gravity, collision, jumping)
//         |-- Camera&    (updates camera position each frame)
//         |-- World&     (queries isBlockSolidAt for collision)
//
// Data Flow (each frame):
// =======================
//
//   1. Window::pollEvents() - Process window events (MUST be first!)
//   2. Calculate delta time (frame-rate independent timing)
//   3. InputManager::update() - Poll input state (after pollEvents!)
//   4. PlayerController::processKeyboard() - Handle WASD movement
//   5. PlayerController::jump() - Handle jumping
//   6. Camera::processMouse() - Handle mouse look
//   7. PlayerController::update() - Apply physics, resolve collision
//   8. World::updateStreaming() - Load/unload chunks based on player position
//   9. Block interaction (raycast + block editing with collision safety)
//   10. World::render() - Render all chunk meshes
//   11. Window::swapBuffers() - Display the rendered frame
//
// Controls:
// =========
//   W A S D    - Move forward/left/backward/right
//   Space       - Jump
//   Mouse       - Look around (when cursor is captured)
//   Escape      - Release cursor (toggle cursor capture)
//   Left Click  - Break block
//   Right Click - Place block (blocked if inside player)
// =============================================================================

#include "Window.h"
#include "InputManager.h"
#include "Camera.h"
#include "Renderer.h"
#include "World.h"
#include "Raycast.h"
#include "PlayerController.h"
#include "WorldConfig.h"
#include "ChunkSerializer.h"
#include "WorldManager.h"
#include "EntityManager.h"
#include "TestMob.h"
#include "HostileMob.h"
#include "Tool.h"
#include "MiningSystem.h"

#include <GLFW/glfw3.h>

#include <iostream>
#include <memory>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <vector>
#include <random>
#include <sstream>
#include <string>
#include <array>
#include <thread>

// =============================================================================
// Constants
// =============================================================================

// Window configuration
constexpr int   WINDOW_WIDTH  = 1280;   ///< Initial window width in pixels
constexpr int   WINDOW_HEIGHT = 720;    ///< Initial window height in pixels
constexpr const char* WINDOW_TITLE  = "Milestone 14 - Vegetation Step 1 (Trees)";

// Camera configuration
constexpr float MOUSE_SENSITIVITY = 0.1f;    ///< Mouse sensitivity (degrees/pixel)

// Player configuration
constexpr float PLAYER_SPEED      = 5.0f;    ///< Player movement speed (units/second)
constexpr float PLAYER_GRAVITY    = -25.0f;  ///< Gravity acceleration (units/sec^2)
constexpr float PLAYER_JUMP       = 8.0f;    ///< Jump strength (units/sec upward)

// World configuration
constexpr int RENDER_DISTANCE_CHUNKS = 8;    ///< Default render distance in chunks

// Spawn configuration
constexpr float SPAWN_RAYCAST_START_Y = 200.0f;  ///< Y position to start raycasting downward for ground
constexpr float SPAWN_SAFE_HEIGHT     = 2.5f;    ///< Height above ground to place the player's feet

// =============================================================================
// Helper: Check if a block position intersects the player's AABB
// =============================================================================

/**
 * @brief Check if a block at the given world position intersects the player's
 *        bounding box.
 *
 * This is used to prevent the player from placing blocks inside themselves
 * (self-trapping). The player's AABB is defined by:
 *   - Half-extents: (0.3, 0.9, 0.3) — width 0.6, height 1.8, depth 0.6
 *   - Position: feet position (center-bottom of the AABB)
 *
 * A block at world position (bx, by, bz) occupies the unit cube from
 * (bx, by, bz) to (bx+1, by+1, bz+1). We check if this cube overlaps
 * the player's AABB.
 *
 * @param playerFeet  The player's feet position (center-bottom of AABB).
 * @param halfExtents The player's AABB half-extents.
 * @param blockX      World X coordinate of the block.
 * @param blockY      World Y coordinate of the block.
 * @param blockZ      World Z coordinate of the block.
 * @return true if the block intersects the player's AABB.
 */
static bool blockIntersectsPlayer(const glm::vec3& playerFeet,
                                   const glm::vec3& halfExtents,
                                   int blockX, int blockY, int blockZ)
{
    // Player AABB: [playerMin, playerMax]
    glm::vec3 playerMin(
        playerFeet.x - halfExtents.x,
        playerFeet.y,
        playerFeet.z - halfExtents.z
    );
    glm::vec3 playerMax(
        playerFeet.x + halfExtents.x,
        playerFeet.y + halfExtents.y * 2.0f,
        playerFeet.z + halfExtents.z
    );

    // Block AABB: [blockMin, blockMax] — a unit cube
    glm::vec3 blockMin(static_cast<float>(blockX),
                       static_cast<float>(blockY),
                       static_cast<float>(blockZ));
    glm::vec3 blockMax(static_cast<float>(blockX + 1),
                       static_cast<float>(blockY + 1),
                       static_cast<float>(blockZ + 1));

    // Check for overlap on all three axes (separating axis theorem)
    // If the ranges overlap on all axes, the AABBs intersect.
    bool overlapX = (playerMin.x < blockMax.x) && (playerMax.x > blockMin.x);
    bool overlapY = (playerMin.y < blockMax.y) && (playerMax.y > blockMin.y);
    bool overlapZ = (playerMin.z < blockMax.z) && (playerMax.z > blockMin.z);

    return overlapX && overlapY && overlapZ;
}

// =============================================================================
// Helper: Find terrain-aware spawn position
// =============================================================================

/**
 * @brief Find a safe spawn position above the terrain at the given XZ
 *        coordinates.
 *
 * This function raycasts downward from a high Y position to find the first
 * solid block, then places the player safely above it. This prevents the
 * player from spawning inside terrain.
 *
 * Algorithm:
 *   1. Start at (spawnX, SPAWN_RAYCAST_START_Y, spawnZ)
 *   2. Step downward one block at a time
 *   3. When a solid block is found, set spawn Y = hitY + SPAWN_SAFE_HEIGHT
 *   4. If no ground is found (shouldn't happen with flat terrain), use a
 *      default fallback Y
 *
 * @param world   Reference to the World for block queries.
 * @param spawnX  Desired spawn X coordinate.
 * @param spawnZ  Desired spawn Z coordinate.
 * @return glm::vec3 Safe spawn position (feet position).
 */
static glm::vec3 findSafeSpawnPosition(const World& world, float spawnX, float spawnZ)
{
    // Step 1: Raycast downward from high Y to find ground
    int startY = static_cast<int>(SPAWN_RAYCAST_START_Y);
    int groundY = startY;  // Fallback if no ground found

    for (int y = startY; y >= 0; --y)
    {
        // Check the block at (spawnX, y, spawnZ)
        // We check a 3x1x3 area around the spawn point to handle edge cases
        // where the player might be on a narrow column
        bool foundSolid = false;
        for (int dx = -1; dx <= 1 && !foundSolid; ++dx)
        {
            for (int dz = -1; dz <= 1 && !foundSolid; ++dz)
            {
                int bx = static_cast<int>(std::floor(spawnX)) + dx;
                int bz = static_cast<int>(std::floor(spawnZ)) + dz;

                if (world.isBlockSolidAt(bx, y, bz))
                {
                    groundY = y;
                    foundSolid = true;
                }
            }
        }

        if (foundSolid)
        {
            break;
        }
    }

    std::cout << "[SPAWN] Ground found at Y = " << groundY << std::endl;

    // Step 2: Calculate safe spawn position
    // Place the player's feet at groundY + SPAWN_SAFE_HEIGHT
    float spawnY = static_cast<float>(groundY) + SPAWN_SAFE_HEIGHT;

    // Step 3: Verify the spawn position is safe (no blocks intersecting AABB)
    // If the player's AABB intersects any solid block, move upward until clear
    constexpr float PLAYER_HALF_WIDTH = 0.3f;
    constexpr float PLAYER_HEIGHT = 1.8f;

    int maxSafetyIterations = 10;
    for (int iter = 0; iter < maxSafetyIterations; ++iter)
    {
        // Check if any block in the player's AABB area is solid
        bool collision = false;

        int feetBlockY = static_cast<int>(std::floor(spawnY));
        int headBlockY = static_cast<int>(std::floor(spawnY + PLAYER_HEIGHT));

        for (int by = feetBlockY; by <= headBlockY && !collision; ++by)
        {
            for (int dx = -1; dx <= 1 && !collision; ++dx)
            {
                for (int dz = -1; dz <= 1 && !collision; ++dz)
                {
                    int bx = static_cast<int>(std::floor(spawnX)) + dx;
                    int bz = static_cast<int>(std::floor(spawnZ)) + dz;

                    if (world.isBlockSolidAt(bx, by, bz))
                    {
                        collision = true;
                    }
                }
            }
        }

        if (!collision)
        {
            break;  // Safe position found
        }

        // Move upward by 0.5 blocks and try again
        spawnY += 0.5f;
    }

    std::cout << "[SPAWN] Player initialized at safe position ("
              << spawnX << ", " << spawnY << ", " << spawnZ << ")" << std::endl;

    return glm::vec3(spawnX, spawnY, spawnZ);
}

/**
 * @brief Check whether a HostileMob feet position is clear of solid blocks.
 *
 * The mob's spawn position is treated as its feet / surface contact point.
 * We validate the body volume above that point, but we intentionally do not
 * query the block directly below the feet so a solid ground block is allowed.
 *
 * @param world         Reference to the World for block queries.
 * @param feetPosition   Candidate feet position for the mob.
 * @return true if the candidate position does not overlap any solid block.
 */
static bool hostileMobSpawnIsClear(const World& world, const glm::vec3& feetPosition)
{
    constexpr float MOB_HALF_WIDTH = 0.5f;
    constexpr float MOB_BODY_HEIGHT = 1.0f;
    constexpr float AABB_MAX_EPSILON = 0.0001f;

    int minBX = static_cast<int>(std::floor(feetPosition.x - MOB_HALF_WIDTH));
    int maxBX = static_cast<int>(std::floor(feetPosition.x + MOB_HALF_WIDTH - AABB_MAX_EPSILON));
    int minBZ = static_cast<int>(std::floor(feetPosition.z - MOB_HALF_WIDTH));
    int maxBZ = static_cast<int>(std::floor(feetPosition.z + MOB_HALF_WIDTH - AABB_MAX_EPSILON));
    int minBY = static_cast<int>(std::floor(feetPosition.y));
    int maxBY = static_cast<int>(std::floor(feetPosition.y + MOB_BODY_HEIGHT - AABB_MAX_EPSILON));

    for (int by = minBY; by <= maxBY; ++by)
    {
        for (int bx = minBX; bx <= maxBX; ++bx)
        {
            for (int bz = minBZ; bz <= maxBZ; ++bz)
            {
                if (world.isBlockSolidAt(bx, by, bz))
                {
                    return false;
                }
            }
        }
    }

    return true;
}

/**
 * @brief Find a safe HostileMob spawn position near the intended location.
 *
 * The search begins at the requested point and expands outward in small
 * offsets until a clear location is found. If none is found, the mob is not
 * spawned.
 *
 * @param world            Reference to the World for block queries.
 * @param intendedSpawn    Initial intended feet position.
 * @param outSpawnPosition  [out] Safe feet position if one is found.
 * @return true if a safe position was found.
 */
static bool findSafeHostileMobSpawnPosition(const World& world,
                                            const glm::vec3& intendedSpawn,
                                            glm::vec3& outSpawnPosition)
{
    constexpr int SEARCH_RADIUS = 4;

    for (int radius = 0; radius <= SEARCH_RADIUS; ++radius)
    {
        for (int dx = -radius; dx <= radius; ++dx)
        {
            for (int dz = -radius; dz <= radius; ++dz)
            {
                if (std::max(std::abs(dx), std::abs(dz)) != radius)
                {
                    continue;
                }

                float candidateX = intendedSpawn.x + static_cast<float>(dx);
                float candidateZ = intendedSpawn.z + static_cast<float>(dz);

                int blockX = static_cast<int>(std::floor(candidateX));
                int blockZ = static_cast<int>(std::floor(candidateZ));
                int surfaceY = world.getHighestSolidBlockAt(blockX, blockZ);

                if (surfaceY <= MIN_WORLD_Y - 1)
                {
                    continue;
                }

                glm::vec3 candidateSpawn(candidateX, static_cast<float>(surfaceY), candidateZ);
                if (hostileMobSpawnIsClear(world, candidateSpawn))
                {
                    outSpawnPosition = candidateSpawn;
                    return true;
                }
            }
        }
    }

    return false;
}

// =============================================================================
// Helper: Load player data from disk
// =============================================================================

/**
 * @brief Load player data from disk if it exists.
 *
 * If player.dat exists for the given world, loads the position and rotation.
 * Also ensures surrounding chunks are loaded before restoring the position.
 *
 * @param world       Reference to the World.
 * @param camera      Reference to the Camera (position and rotation will be set).
 * @param playerFeet  [out] The player's feet position.
 * @return true if player data was loaded successfully.
 */
static bool loadPlayerData(World& world, Camera& camera, glm::vec3& playerFeet)
{
    const std::string& worldName = world.getWorldName();

    if (!ChunkSerializer::playerDataExists(worldName))
    {
        return false;
    }

    float posX, posY, posZ;
    float yaw, pitch;

    if (!ChunkSerializer::loadPlayerData(worldName, posX, posY, posZ, yaw, pitch))
    {
        std::cerr << "[PLAYER] Failed to load player data" << std::endl;
        return false;
    }

    std::cout << "[PLAYER] Loaded player data: pos=("
              << posX << ", " << posY << ", " << posZ
              << ") yaw=" << yaw << " pitch=" << pitch << std::endl;

    // =========================================================================
    // Ensure surrounding chunks are loaded before restoring position
    // =========================================================================
    // We need to load chunks around the saved position so the player doesn't
    // fall through unloaded terrain. We load a 5x5 area of chunks at the
    // player's Y level.
    int playerChunkX = ChunkPosition::worldToChunkX(static_cast<int>(std::floor(posX)));
    int playerChunkY = ChunkPosition::worldToChunkY(static_cast<int>(std::floor(posY)));
    int playerChunkZ = ChunkPosition::worldToChunkZ(static_cast<int>(std::floor(posZ)));

    for (int cz = playerChunkZ - 2; cz <= playerChunkZ + 2; ++cz)
    {
        for (int cx = playerChunkX - 2; cx <= playerChunkX + 2; ++cx)
        {
            world.getOrCreateChunk(cx, playerChunkY, cz);
        }
    }

    // =========================================================================
    // Restore player position
    // =========================================================================
    playerFeet = glm::vec3(posX, posY, posZ);

    // =========================================================================
    // Verify player is not inside solid blocks
    // =========================================================================
    // If the player's AABB intersects any solid block, move upward until safe.
    constexpr float PLAYER_HALF_WIDTH = 0.3f;
    constexpr float PLAYER_HEIGHT = 1.8f;

    bool collisionDetected = false;
    int maxSafetyIterations = 10;
    for (int iter = 0; iter < maxSafetyIterations; ++iter)
    {
        bool collision = false;

        int feetBlockY = static_cast<int>(std::floor(playerFeet.y));
        int headBlockY = static_cast<int>(std::floor(playerFeet.y + PLAYER_HEIGHT));

        for (int by = feetBlockY; by <= headBlockY && !collision; ++by)
        {
            for (int dx = -1; dx <= 1 && !collision; ++dx)
            {
                for (int dz = -1; dz <= 1 && !collision; ++dz)
                {
                    int bx = static_cast<int>(std::floor(playerFeet.x)) + dx;
                    int bz = static_cast<int>(std::floor(playerFeet.z)) + dz;

                    if (world.isBlockSolidAt(bx, by, bz))
                    {
                        collision = true;
                    }
                }
            }
        }

        if (!collision)
        {
            break;
        }

        // Move upward by 0.5 blocks and try again
        playerFeet.y += 0.5f;
        collisionDetected = true;
    }

    if (collisionDetected)
    {
        std::cout << "[PLAYER] Adjusted to safe position: ("
                  << playerFeet.x << ", " << playerFeet.y << ", " << playerFeet.z << ")" << std::endl;
    }
    else
    {
        std::cout << "[PLAYER] Loaded position" << std::endl;
    }

    // =========================================================================
    // Restore camera position and rotation
    // =========================================================================
    // The camera eye is at playerFeet + eyeHeight (1.6 units above feet).
    camera.setPosition(glm::vec3(playerFeet.x, playerFeet.y + 1.6f, playerFeet.z));
    camera.setYaw(yaw);
    camera.setPitch(pitch);

    return true;
}

// =============================================================================
// Helper: Save player data to disk
// =============================================================================

/**
 * @brief Save player data to disk.
 *
 * Saves the player's position (feet position) and rotation (yaw, pitch)
 * to the world's player.dat file.
 *
 * @param world       Reference to the World.
 * @param camera      Reference to the Camera.
 * @param playerFeet  The player's feet position.
 */
static void savePlayerData(const World& world, const Camera& camera, const glm::vec3& playerFeet)
{
    const std::string& worldName = world.getWorldName();

    float yaw = camera.getYaw();
    float pitch = camera.getPitch();

    if (ChunkSerializer::savePlayerData(worldName, playerFeet.x, playerFeet.y, playerFeet.z, yaw, pitch))
    {
        std::cout << "[PLAYER] Saved player data" << std::endl;
    }
    else
    {
        std::cerr << "[PLAYER] Failed to save player data" << std::endl;
    }
}

// =============================================================================
// Helper: Keyboard-only startup menu
// =============================================================================

namespace
{
constexpr std::size_t MENU_VISIBLE_WORLD_ROWS = 5;

enum class MenuState
{
    MainMenu,
    WorldSelect,
    CreateWorld,
    ConfirmDelete
};

bool isAllowedWorldNameCharacter(unsigned int codepoint)
{
    const bool isLetter =
        (codepoint >= static_cast<unsigned int>('A') &&
         codepoint <= static_cast<unsigned int>('Z')) ||
        (codepoint >= static_cast<unsigned int>('a') &&
         codepoint <= static_cast<unsigned int>('z'));
    const bool isDigit =
        codepoint >= static_cast<unsigned int>('0') &&
        codepoint <= static_cast<unsigned int>('9');

    return isLetter || isDigit || codepoint == static_cast<unsigned int>(' ') ||
           codepoint == static_cast<unsigned int>('_') ||
           codepoint == static_cast<unsigned int>('-');
}

int generateRandomWorldSeed()
{
    static std::random_device seedSource;
    static std::mt19937 generator(seedSource());
    static std::uniform_int_distribution<int> distribution(1, 2147483647);
    return distribution(generator);
}

void clampWorldSelection(const std::vector<WorldInfo>& worlds,
                         std::size_t& selectedIndex,
                         std::size_t& firstVisibleIndex)
{
    if (worlds.empty())
    {
        selectedIndex = 0;
        firstVisibleIndex = 0;
        return;
    }

    selectedIndex = std::min(selectedIndex, worlds.size() - 1);

    // Move the five-row window only when the selection would leave it.
    if (selectedIndex < firstVisibleIndex)
    {
        firstVisibleIndex = selectedIndex;
    }
    else if (selectedIndex >= firstVisibleIndex + MENU_VISIBLE_WORLD_ROWS)
    {
        firstVisibleIndex = selectedIndex - MENU_VISIBLE_WORLD_ROWS + 1;
    }

    const std::size_t largestFirstVisible =
        worlds.size() > MENU_VISIBLE_WORLD_ROWS
            ? worlds.size() - MENU_VISIBLE_WORLD_ROWS
            : 0;
    firstVisibleIndex = std::min(firstVisibleIndex, largestFirstVisible);
}

/**
 * @brief Run the startup menu and return one safe world folder name.
 *
 * This loop owns only pre-game choices. Once a world has been selected, main()
 * continues through the existing metadata, World, player, and gameplay setup.
 */
bool runWorldSelectionMenu(Window& window,
                           InputManager& input,
                           Renderer& renderer,
                           std::string& selectedWorldName)
{
    MenuState state = MenuState::MainMenu;
    std::vector<WorldInfo> worlds;
    std::size_t selectedIndex = 0;
    std::size_t firstVisibleIndex = 0;
    std::string createWorldName;
    std::string pendingDeleteWorldName;
    std::string statusMessage;
    bool worldChosen = false;

    auto refreshWorlds = [&]()
    {
        // WorldManager already returns the list with the most recent world first.
        worlds = WorldManager::getAvailableWorlds();
        clampWorldSelection(worlds, selectedIndex, firstVisibleIndex);
    };

    // InputManager is constructed in gameplay mode, so explicitly release the
    // cursor before showing any menu screen.
    input.setCursorCaptured(false);

    while (!window.shouldClose() && !worldChosen)
    {
        window.pollEvents();
        input.update();

        // Always drain this queue. For example, the N used to open Create World
        // must not become the first character in the editable name next frame.
        const std::vector<unsigned int> typedCharacters =
            input.consumeTypedCharacters();

        switch (state)
        {
            case MenuState::MainMenu:
            {
                if (input.isKeyJustPressed(GLFW_KEY_ENTER))
                {
                    refreshWorlds();
                    statusMessage.clear();
                    state = MenuState::WorldSelect;
                }
                break;
            }

            case MenuState::WorldSelect:
            {
                if (input.isKeyJustPressed(GLFW_KEY_ESCAPE))
                {
                    statusMessage.clear();
                    state = MenuState::MainMenu;
                }
                else if (input.isKeyJustPressed(GLFW_KEY_N))
                {
                    createWorldName.clear();
                    statusMessage.clear();
                    state = MenuState::CreateWorld;
                }
                else if (input.isKeyJustPressed(GLFW_KEY_UP))
                {
                    if (!worlds.empty() && selectedIndex > 0)
                    {
                        --selectedIndex;
                    }
                    clampWorldSelection(worlds, selectedIndex, firstVisibleIndex);
                    statusMessage.clear();
                }
                else if (input.isKeyJustPressed(GLFW_KEY_DOWN))
                {
                    if (!worlds.empty() && selectedIndex + 1 < worlds.size())
                    {
                        ++selectedIndex;
                    }
                    clampWorldSelection(worlds, selectedIndex, firstVisibleIndex);
                    statusMessage.clear();
                }
                else if (input.isKeyJustPressed(GLFW_KEY_BACKSPACE))
                {
                    if (!worlds.empty())
                    {
                        pendingDeleteWorldName = worlds[selectedIndex].name;
                        statusMessage.clear();
                        state = MenuState::ConfirmDelete;
                    }
                }
                else if (input.isKeyJustPressed(GLFW_KEY_ENTER))
                {
                    if (!worlds.empty())
                    {
                        selectedWorldName = worlds[selectedIndex].name;
                        worldChosen = true;
                        std::cout << "[WORLD] Selected world: "
                                  << selectedWorldName << std::endl;
                    }
                    else
                    {
                        statusMessage = "NO WORLD SELECTED - PRESS N";
                    }
                }
                break;
            }

            case MenuState::CreateWorld:
            {
                if (input.isKeyJustPressed(GLFW_KEY_ESCAPE))
                {
                    createWorldName.clear();
                    statusMessage.clear();
                    state = MenuState::WorldSelect;
                    break;
                }

                for (unsigned int codepoint : typedCharacters)
                {
                    if (isAllowedWorldNameCharacter(codepoint))
                    {
                        if (createWorldName.size() < WorldManager::MAX_WORLD_NAME_LENGTH)
                        {
                            createWorldName.push_back(static_cast<char>(codepoint));
                            statusMessage.clear();
                        }
                        else
                        {
                            statusMessage = "WORLD NAME IS TOO LONG";
                        }
                    }
                    else
                    {
                        statusMessage = "USE LETTERS DIGITS SPACE _ -";
                    }
                }

                if (input.isKeyJustPressed(GLFW_KEY_BACKSPACE) &&
                    !createWorldName.empty())
                {
                    createWorldName.pop_back();
                    statusMessage.clear();
                }

                if (input.isKeyJustPressed(GLFW_KEY_ENTER))
                {
                    std::string normalizedWorldName;
                    if (!WorldManager::validateWorldName(
                            createWorldName, normalizedWorldName))
                    {
                        statusMessage = "INVALID WORLD NAME";
                    }
                    else if (WorldManager::isValidWorld(normalizedWorldName))
                    {
                        statusMessage = "WORLD ALREADY EXISTS";
                    }
                    else
                    {
                        const int worldSeed = generateRandomWorldSeed();
                        if (WorldManager::createWorld(normalizedWorldName, worldSeed))
                        {
                            selectedWorldName = normalizedWorldName;
                            worldChosen = true;
                            std::cout << "[WORLD] Selected new world: "
                                      << selectedWorldName << std::endl;
                            std::cout << "[WORLD] Generated random seed: "
                                      << worldSeed << std::endl;
                        }
                        else
                        {
                            statusMessage = "FAILED TO CREATE WORLD";
                        }
                    }
                }
                break;
            }

            case MenuState::ConfirmDelete:
            {
                if (input.isKeyJustPressed(GLFW_KEY_N) ||
                    input.isKeyJustPressed(GLFW_KEY_ESCAPE))
                {
                    pendingDeleteWorldName.clear();
                    statusMessage.clear();
                    state = MenuState::WorldSelect;
                }
                else if (input.isKeyJustPressed(GLFW_KEY_Y))
                {
                    if (WorldManager::deleteWorld(pendingDeleteWorldName))
                    {
                        statusMessage = "WORLD DELETED";
                    }
                    else
                    {
                        statusMessage = "FAILED TO DELETE WORLD";
                    }

                    pendingDeleteWorldName.clear();
                    refreshWorlds();
                    state = MenuState::WorldSelect;
                }
                break;
            }
        }

        if (worldChosen)
        {
            break;
        }

        renderer.clear();

        if (state == MenuState::MainMenu)
        {
            renderer.renderMenuScreen(
                "MAIN MENU", {"SINGLE PLAYER"}, 0, "ENTER SELECT");
        }
        else if (state == MenuState::WorldSelect)
        {
            std::vector<std::string> visibleWorldNames;
            if (worlds.empty())
            {
                visibleWorldNames.push_back("NO WORLDS FOUND");
            }
            else
            {
                const std::size_t endIndex = std::min(
                    worlds.size(), firstVisibleIndex + MENU_VISIBLE_WORLD_ROWS);
                for (std::size_t index = firstVisibleIndex;
                     index < endIndex;
                     ++index)
                {
                    visibleWorldNames.push_back(worlds[index].name);
                }
            }

            const int visibleSelection = worlds.empty()
                ? -1
                : static_cast<int>(selectedIndex - firstVisibleIndex);
            const std::string displayedStatus = statusMessage.empty()
                ? (worlds.empty()
                       ? "N: NEW WORLD  ESC: BACK"
                       : "N: NEW WORLD  ENTER: LOAD  BACKSPACE: DELETE  ESC: BACK")
                : statusMessage;
            renderer.renderMenuScreen(
                "SINGLE PLAYER",
                visibleWorldNames,
                visibleSelection,
                displayedStatus,
                worlds.size(),
                firstVisibleIndex);
        }
        else if (state == MenuState::CreateWorld)
        {
            const std::string displayedStatus = statusMessage.empty()
                ? "BACKSPACE: DELETE  ENTER: CREATE  ESC: BACK"
                : statusMessage;
            renderer.renderMenuScreen(
                "CREATE WORLD",
                {"NAME: " + createWorldName},
                0,
                displayedStatus);
        }
        else
        {
            renderer.renderMenuScreen(
                "DELETE WORLD?",
                {pendingDeleteWorldName},
                0,
                "Y: DELETE  N: CANCEL  ESC: CANCEL");
        }

        window.swapBuffers();

        // The gameplay loop is intentionally uncapped, but a static menu does
        // not need to consume a full CPU core while waiting for keyboard input.
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

    if (!worldChosen)
    {
        return false;
    }

    // Restore first-person input before the unchanged gameplay setup begins.
    input.setCursorCaptured(true);
    return true;
}
} // namespace

// =============================================================================
// Main Entry Point
// =============================================================================

int main()
{
    std::cout << "==========================================" << std::endl;
    std::cout << "  Minecraft Voxel Engine - Milestone 11.5" << std::endl;
    std::cout << "  World Save + Player Persistence" << std::endl;
    std::cout << "==========================================" << std::endl;
    std::cout << std::endl;

    // =========================================================================
    // Terrain Configuration Debug Output
    // =========================================================================
    std::cout << "[WORLD GEN]" << std::endl;
    std::cout << "  Base Height: " << BASE_TERRAIN_HEIGHT << std::endl;
    std::cout << "  Variation: " << TERRAIN_HEIGHT_VARIATION << std::endl;
    std::cout << "  Noise Scale: " << NOISE_SCALE << std::endl;
    std::cout << std::endl;

    // =========================================================================
    // System Initialization
    // =========================================================================

    // --- Create the Window ---
    // The Window class handles GLFW initialization, OpenGL context creation,
    // and GLAD loading. If this fails, there's no point continuing.
    std::unique_ptr<Window> window;
    try
    {
        window = std::make_unique<Window>(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    }
    catch (const std::exception& e)
    {
        std::cerr << "FATAL: " << e.what() << std::endl;
        return -1;
    }

    // --- Create the InputManager ---
    // Handles keyboard and mouse input state tracking.
    // Needs the GLFWwindow pointer from the Window class.
    InputManager inputManager(window->getGLFWWindow());

    // --- Create the Renderer ---
    // Manages OpenGL state, shaders, and draw calls.
    Renderer renderer(window.get());

    // --- Initialize the Renderer ---
    // This creates the OpenGL resources (VAO, VBO, EBO, shaders).
    if (!renderer.initialize())
    {
        std::cerr << "FATAL: Renderer initialization failed!" << std::endl;
        return -1;
    }

    // =========================================================================
    // World Discovery & Selection
    // =========================================================================
    // Scan the saves/ directory for existing worlds and display them.
    // The user can select an existing world or create a new one.
    // =========================================================================

    std::string selectedWorldName;
    if (!runWorldSelectionMenu(
            *window, inputManager, renderer, selectedWorldName))
    {
        // Closing the GLFW window from any menu state is a normal clean exit.
        return 0;
    }

    // Reload the selected world's metadata after selection. This gives both
    // newly created and existing worlds one authoritative path for their seed.
    WorldInfo selectedWorldInfo{};
    if (!WorldManager::loadWorldMetadata(selectedWorldName, selectedWorldInfo))
    {
        std::cerr << "[WORLD] Failed to load metadata for: "
                  << selectedWorldName << std::endl;
        return -1;
    }

    std::cout << std::endl;
    std::cout << "[WORLD] Loading world: " << selectedWorldName << std::endl;
    std::cout << "[WORLD] Seed: " << selectedWorldInfo.seed << std::endl;
    std::cout << std::endl;

    // =========================================================================
    // World Creation
    // =========================================================================
    // The World now uses dynamic chunk streaming. Instead of creating a fixed
    // grid of chunks, we create an empty world and let the streaming system
    // load chunks as needed based on the player's position.
    //
    // The initial seed chunks will be loaded on the first frame of the game
    // loop when updateStreaming() is called.
    // =========================================================================

    std::cout << "==========================================" << std::endl;
    std::cout << "  Creating Dynamic World" << std::endl;
    std::cout << "==========================================" << std::endl;
    std::cout << std::endl;

    World world(selectedWorldName, selectedWorldInfo.seed);

    // Set the render distance (configurable, not hardcoded in the update loop)
    world.setRenderDistance(RENDER_DISTANCE_CHUNKS);

    std::cout << "[Main] Render distance set to " << RENDER_DISTANCE_CHUNKS << " chunks." << std::endl;
    std::cout << "[Main] World will stream chunks dynamically based on player position." << std::endl;

    // =========================================================================
    // Player Spawn / Load
    // =========================================================================
    // If player.dat exists, load the saved position and rotation.
    // Otherwise, find a safe spawn position above the terrain.
    //
    // The spawn XZ is at the center of the world (chunk 0, 0 center).
    // Chunk (0, 0) spans from (0, 0, 0) to (CHUNK_WIDTH-1, CHUNK_HEIGHT-1,
    // CHUNK_DEPTH-1). The center of this chunk is at (CHUNK_WIDTH/2, 0,
    // CHUNK_DEPTH/2).
    //
    // We need to ensure the spawn chunk is loaded before we can raycast.
    // We load a small area around the spawn point first.

    float spawnX = static_cast<float>(CHUNK_WIDTH) / 2.0f;   // Center of chunk 0 on X
    float spawnZ = static_cast<float>(CHUNK_DEPTH) / 2.0f;   // Center of chunk 0 on Z

    // Load the spawn chunk and its neighbors so we can find the ground
    // The terrain is at Y ~ BASE_TERRAIN_HEIGHT (8), which is within chunk Y=0
    // (chunk Y=0 spans Y=0 to Y=CHUNK_HEIGHT-1=15).
    world.getOrCreateChunk(0, 0, 0);
    world.getOrCreateChunk(-1, 0, 0);
    world.getOrCreateChunk(1, 0, 0);
    world.getOrCreateChunk(0, 0, -1);
    world.getOrCreateChunk(0, 0, 1);

    // =========================================================================
    // Camera Setup
    // =========================================================================
    // Create the camera at the terrain-aware spawn position or loaded position.
    // The camera eye is at playerFeet + eyeHeight (1.6 units above feet).
    //
    // NOTE: The camera's position is now managed by the PlayerController.
    // The initial position here is just a starting point — the PlayerController
    // will override it on the first physics update.

    // Create the camera with default position/rotation first.
    // It will be properly positioned below.
    Camera camera(glm::vec3(0.0f, 0.0f, 0.0f), -45.0f, -30.0f);
    camera.setMouseSensitivity(MOUSE_SENSITIVITY);

    // Try to load player data first
    glm::vec3 playerFeet;
    bool playerDataLoaded = loadPlayerData(world, camera, playerFeet);

    if (!playerDataLoaded)
    {
        // No saved player data — find a safe spawn position
        playerFeet = findSafeSpawnPosition(world, spawnX, spawnZ);

        // Set the camera position for a fresh spawn
        camera.setPosition(glm::vec3(playerFeet.x, playerFeet.y + 1.6f, playerFeet.z));
    }

    // =========================================================================
    // Player Controller
    // =========================================================================
    // The PlayerController manages player physics (gravity, collision, jumping)
    // and overrides the camera's position each frame. It takes a reference to
    // the Camera and World, and updates the camera position after physics.
    //
    // The PlayerController replaces the old Camera::processKeyboard() for
    // WASD movement. Mouse look still goes through Camera::processMouse().
    // Vertical movement (Space/Shift fly) is removed — gravity handles it.
    PlayerController playerController(camera, world);
    playerController.setMovementSpeed(PLAYER_SPEED);
    playerController.setGravity(PLAYER_GRAVITY);
    playerController.setJumpStrength(PLAYER_JUMP);

    // =========================================================================
    // Entity Manager
    // =========================================================================
    // Manages all entities in the world. Currently inert — no mobs, no AI,
    // no spawning. Provides update/render hooks for future entity systems.
    EntityManager entityManager(world, &renderer);

    // Temporary combat-stub health. This state is not persisted yet.
    const float maxPlayerHealth = 20.0f;
    float playerHealth = 20.0f;
    bool playerDown = false;
    bool playerDead = false;
    float playerDamageThisFrame = 0.0f;
    entityManager.setPlayerDamageAccumulator(&playerDamageThisFrame);

    // Spawn a HostileMob near the player for detection + pursuit validation.
    // V1 capabilities only: idle when player is far, chase when player is close.
    // Renders as a green cube. No full combat, health system, or pathfinding.
    //
    // NOTE: Entities are NOT persisted. This mob is manually spawned every run.
    //       On world reload, the mob respawns at the same offset from the
    //       player's saved position. Entity persistence is not implemented.
    {
        glm::vec3 intendedMobSpawn = playerFeet + glm::vec3(5.0f, 0.0f, 0.0f);
        glm::vec3 mobSpawn;
        if (findSafeHostileMobSpawnPosition(world, intendedMobSpawn, mobSpawn))
        {
            entityManager.addEntity(std::make_unique<HostileMob>(mobSpawn, 10.0f, 3.0f));
            std::cout << "[ENTITY] Spawned HostileMob (detection=10, speed=3) at ("
                      << mobSpawn.x << ", " << mobSpawn.y << ", " << mobSpawn.z << ")" << std::endl;
        }
        else
        {
            std::cout << "[ENTITY] Warning: no safe HostileMob spawn position found near ("
                      << intendedMobSpawn.x << ", " << intendedMobSpawn.y << ", "
                      << intendedMobSpawn.z << "); skipping spawn." << std::endl;
        }
    }

    // =========================================================================
    // Hotbar Data Structure
    // =========================================================================
    // 9-slot hotbar. Number keys 1-9 select the active slot.
    // Slot 0 is selected by default (Stone).
    // Slots can hold either a BlockType (for placement) or a Tool (for mining).
    std::array<HotbarSlot, 9> hotbar = {
        HotbarSlot::block(BlockType::Stone),  // Slot 1 (key 1)
        HotbarSlot::block(BlockType::Dirt),   // Slot 2 (key 2)
        HotbarSlot::block(BlockType::Grass),  // Slot 3 (key 3)
        HotbarSlot::block(BlockType::Wood),   // Slot 4 (key 4)
        HotbarSlot::block(BlockType::Leaves), // Slot 5 (key 5)
        HotbarSlot::tool(ToolType::Pickaxe),  // Slot 6 (key 6) — Wood Pickaxe
        HotbarSlot::tool(ToolType::Shovel),   // Slot 7 (key 7) — Wood Shovel
        HotbarSlot::tool(ToolType::Axe),      // Slot 8 (key 8) — Wood Axe
        HotbarSlot::block(BlockType::Stone)   // Slot 9 (key 9)
    };
    int selectedSlot = 0;  // 0-based index into hotbar

    // =========================================================================
    // Main Game Loop
    // =========================================================================

    std::cout << "[Main] Entering main loop." << std::endl;
    std::cout << "[Main] Controls: WASD=Move, Space=Jump, Mouse=Look, ESC=Release cursor" << std::endl;
    std::cout << "[Main] Left Click=Break block (hold), Right Click=Place block" << std::endl;
    std::cout << "[Main] Keys 1-9 select hotbar slot. Current: "
              << (selectedSlot + 1) << " = "
              << (hotbar[selectedSlot].type == HotbarSlot::SlotType::Block
                  ? blockTypeToString(hotbar[selectedSlot].getBlock())
                  : "Tool") << std::endl;
    std::cout << std::endl;

    // Timing variables for delta time calculation
    using Clock = std::chrono::high_resolution_clock;
    auto lastFrameTime = Clock::now();

    // =========================================================================
    // Statistics Display Variables
    // =========================================================================
    // FPS is calculated by counting frames over a 1-second interval.
    // Each frame, we increment fpsFrameCount. When 1 second has elapsed,
    // we store the count in fpsDisplayValue and reset the counter.
    //
    // Loaded Chunks is read from world.getChunkCount() once per second.
    //   - This is the number of chunks currently in memory (m_chunks.size()).
    //
    // Rendered Chunks is counted during world.render() once per second.
    //   - This is the number of chunks actually submitted for rendering
    //     (meshes that pass the isValid() check in the render loop).
    //
    // This approach:
    //   - Updates all displayed values once per second (smooth, not jittery)
    //   - Has negligible performance impact (one clock query per frame)
    //   - Avoids per-frame string formatting (only formats once per second)
    // =========================================================================
    int fpsFrameCount = 0;          ///< Frames accumulated in the current second
    int fpsDisplayValue = 0;        ///< FPS value to display (updated once per second)
    int loadedChunksDisplay = 0;    ///< Loaded chunk count to display (updated once per second)
    int renderedChunksDisplay = 0;  ///< Rendered chunk count to display (updated once per second)
    auto fpsTimer = Clock::now();   ///< Timer to track 1-second intervals



    // =========================================================================
    // ENGINE LOOP (DO NOT MODIFY ORDER)
    // =========================================================================
    // The order of operations below is CRITICAL for correct behavior.
    //
    //   PHASE 1: Event Processing
    //     glfwPollEvents() must come first to update window state
    //
    //   PHASE 2: Timing
    //     Delta time must be calculated before any frame-rate-dependent code
    //
    //   PHASE 3: Input State
    //     inputManager.update() must be called BEFORE any input queries
    //
    //   PHASE 4: Player Physics + Camera Update
    //     PlayerController::update() applies gravity, resolves collision,
    //     and updates the camera position. Mouse look depends on fresh input.
    //
    //   PHASE 5: Chunk Streaming
    //     World::updateStreaming() loads/unloads chunks based on player position.
    //     Must happen AFTER camera position is updated but BEFORE block interaction.
    //
    //   PHASE 6: Game Logic
    //     Block interaction depends on camera position/direction
    //
    //   PHASE 7: Rendering
    //     Render must happen AFTER all game state is updated
    //
    //   PHASE 8: Buffer Swap
    //     swapBuffers() must be the LAST operation each frame
    //
    // VIOLATING THIS ORDER WILL CAUSE:
    //   - Input lag or missed inputs
    //   - Camera jitter or inverted controls
    //   - Block interaction targeting wrong positions
    //   - Rendering with stale game state
    // =========================================================================

    // Main loop: runs until the window close button is pressed
    while (!window->shouldClose())
    {
        // =====================================================================
        // PHASE 1: Event Processing
        // =====================================================================
        // GLFW processes input events (keyboard, mouse) during glfwPollEvents().
        // This must be called every frame to keep the window responsive.
        window->pollEvents();

        // =====================================================================
        // PHASE 2: Timing
        // =====================================================================
        auto currentFrameTime = Clock::now();
        float deltaTime = std::chrono::duration<float>(currentFrameTime - lastFrameTime).count();
        lastFrameTime = currentFrameTime;
        // Clamp delta time to prevent large jumps (e.g., after a debugger breakpoint)
        if (deltaTime > 0.1f) deltaTime = 0.1f;

        // =====================================================================
        // PHASE 3: Input State
        // =====================================================================
        // Polls GLFW for current key/mouse states and calculates mouse delta.
        // Must be called every frame before any input queries.
        inputManager.update();

        // =====================================================================
        // PHASE 4: Player Physics + Camera Update
        // =====================================================================

        // --- 4a. Player Keyboard Movement ---
        // Process WASD keyboard movement for XZ-plane movement.
        // Vertical movement is handled by gravity and jumping.
        // GLFW key codes: W=87, A=65, S=83, D=68
        if (!playerDead && inputManager.isKeyPressed(87))  // W
        {
            playerController.processKeyboard(CameraMovement::FORWARD, deltaTime);
        }
        if (!playerDead && inputManager.isKeyPressed(83))  // S
        {
            playerController.processKeyboard(CameraMovement::BACKWARD, deltaTime);
        }
        if (!playerDead && inputManager.isKeyPressed(65))  // A
        {
            playerController.processKeyboard(CameraMovement::LEFT, deltaTime);
        }
        if (!playerDead && inputManager.isKeyPressed(68))  // D
        {
            playerController.processKeyboard(CameraMovement::RIGHT, deltaTime);
        }

        // --- 4b. Jump ---
        // Space triggers a jump (only when grounded).
        if (!playerDead && inputManager.isKeyJustPressed(GLFW_KEY_SPACE))
        {
            playerController.jump();
        }

        // --- 4c. Mouse Look ---
        // Process mouse look (only when cursor is captured)
        if (!playerDead && inputManager.isCursorCaptured())
        {
            glm::vec2 mouseDelta = inputManager.getMouseDelta();

            // [SAFETY] Warn if mouse delta is extreme (likely a glitch or alt-tab)
            if (std::abs(mouseDelta.x) > 50.0f || std::abs(mouseDelta.y) > 50.0f)
            {
                static bool mouseWarningPrinted = false;
                if (!mouseWarningPrinted)
                {
                    std::cout << "[WARNING] Extreme mouse delta detected: ("
                              << mouseDelta.x << ", " << mouseDelta.y
                              << "). Ignoring this frame." << std::endl;
                    mouseWarningPrinted = true;
                }
            }
            else
            {
                // Negate yoffset because GLFW's screen coordinate system has Y
                // increasing downward, but our camera treats positive yoffset
                // as "look up". Without this negation, mouse look is inverted.
                camera.processMouse(mouseDelta.x, -mouseDelta.y);
            }
        }

        // --- 4d. Cursor Toggle ---
        // Toggle cursor capture with Escape key
        if (inputManager.isKeyJustPressed(GLFW_KEY_ESCAPE))
        {
            inputManager.setCursorCaptured(!inputManager.isCursorCaptured());
        }

        // --- 4e. Physics Update ---
        // Apply gravity, resolve collision, update camera position.
        // This must happen AFTER keyboard input is accumulated and AFTER
        // mouse look updates the camera orientation (so movement direction
        // is correct), but BEFORE block interaction (so the camera position
        // is correct for raycasting).
        if (!playerDead)
        {
            playerController.update(deltaTime);
        }

        // =====================================================================
        // PHASE 5: Chunk Streaming
        // =====================================================================
        // Load/unload chunks based on the player's current position.
        // This ensures that chunks within the render distance are always
        // loaded, and chunks outside the render distance are unloaded.
        //
        // The player's chunk position is calculated from their feet position.
        // We use the feet position (not the camera position) because the
        // camera is at eye level, and we want the streaming to be centered
        // on the player's body.

        glm::vec3 currentPlayerFeet = playerController.getFeetPosition();
        int playerChunkX = ChunkPosition::worldToChunkX(static_cast<int>(std::floor(currentPlayerFeet.x)));
        int playerChunkY = ChunkPosition::worldToChunkY(static_cast<int>(std::floor(currentPlayerFeet.y)));
        int playerChunkZ = ChunkPosition::worldToChunkZ(static_cast<int>(std::floor(currentPlayerFeet.z)));

        world.updateStreaming(playerChunkX, playerChunkY, playerChunkZ);

        // =====================================================================
        // PHASE 5b: Entity Update
        // =====================================================================
        // Update all entities (mob AI, physics, etc.) after chunk streaming
        // but before game logic and rendering.
        // First, propagate the player's current position to the entity system.
        playerDamageThisFrame = 0.0f;
        entityManager.setPlayerPosition(playerController.getFeetPosition());
        entityManager.updateEntities(deltaTime);

        if (!playerDead && !playerDown && playerDamageThisFrame > 0.0f)
        {
            float previousHealth = playerHealth;
            playerHealth -= playerDamageThisFrame;
            if (playerHealth < 0.0f)
            {
                playerHealth = 0.0f;
            }

            std::cout << "[PLAYER DAMAGE] took " << playerDamageThisFrame
                      << " damage, health = " << playerHealth
                      << "/" << maxPlayerHealth << std::endl;

            if (previousHealth > 0.0f && playerHealth == 0.0f)
            {
                std::cout << "[PLAYER DOWN] health reached 0" << std::endl;
                playerDead = true;
                playerDown = true;
            }
        }
        else if (playerDead && inputManager.isKeyJustPressed(GLFW_KEY_R))
        {
            glm::vec3 respawnPlayerFeet = findSafeSpawnPosition(world, spawnX, spawnZ);
            playerController.resetForRespawn(respawnPlayerFeet);
            playerHealth = maxPlayerHealth;
            playerDead = false;
            playerDown = false;
            std::cout << "[PLAYER RESPAWN] respawned with 20/20 health" << std::endl;
        }

        // =====================================================================
        // PHASE 6: Game Logic (Block Interaction + Selection)
        // =====================================================================

        // [SAFETY] Validate camera state before raycasting
        glm::vec3 camPos = camera.getPosition();
        glm::vec3 camFwd = camera.getForward();

        // --- Selected Block State ---
        // Each frame, we raycast to determine which block the player is
        // looking at. The result is stored and used for:
        //   1. Block selection highlight (wireframe outline)
        //   2. Block breaking (left click)
        //   3. Block placement (right click)
        //
        // The reach distance (REACH_DISTANCE) is enforced here: if the
        // raycast hits a block beyond REACH_DISTANCE, it is treated as
        // "no hit" for ALL interaction types.
        struct SelectedBlock {
            bool hit = false;
            glm::ivec3 position;
            glm::ivec3 adjacentPosition;
            glm::ivec3 hitNormal;
            float distance = 0.0f;
        };
        SelectedBlock selectedBlock;

        // --- Break charge visual state (purely cosmetic) ---
        // Tracks how long the player has been holding left click on a block.
        // Used to modulate the highlight alpha for break feedback.
        float breakHoldTime = 0.0f;

        // --- Mining progress ratio for hotbar progress bar ---
        float breakRatio = 0.0f;

        // Check for NaN in camera position (indicates corrupted state)
        bool camPosValid = !std::isnan(camPos.x) && !std::isnan(camPos.y) && !std::isnan(camPos.z);
        if (!camPosValid)
        {
            static bool nanWarningPrinted = false;
            if (!nanWarningPrinted)
            {
                std::cerr << "[ERROR] Camera position contains NaN! "
                          << "Skipping block interaction this frame." << std::endl;
                nanWarningPrinted = true;
            }
        }
        else
        {
            // Verify raycast direction is normalized (length should be ~1.0)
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

            // --- Perform raycast for selection + interaction ---
            RaycastResult result = Raycast::cast(camPos, camFwd, world);

            // --- Enforce reach distance ---
            // If the hit is beyond REACH_DISTANCE, treat it as no hit.
            // This applies to ALL interactions: breaking, placing, and highlighting.
            bool withinReach = result.hit && (result.distance <= Raycast::REACH_DISTANCE);

            if (withinReach)
            {
                selectedBlock.hit = true;
                selectedBlock.position = result.hitPos;
                selectedBlock.adjacentPosition = result.previousPos;
                selectedBlock.hitNormal = result.hitNormal;
                selectedBlock.distance = result.distance;
            }

            // --- 6a. Hotbar Slot Selection (Number Keys 1-9 + Scroll Wheel) ---
            // Keys 1-9 select the corresponding hotbar slot (0-8).
            // Mouse wheel scrolls through slots with wrap-around.
            {
                // Number key selection
                for (int key = GLFW_KEY_1; key <= GLFW_KEY_9; ++key)
                {
                    if (inputManager.isKeyJustPressed(key))
                    {
                        selectedSlot = key - GLFW_KEY_1;
                    }
                }

                // Scroll wheel selection (only when cursor is captured)
                // Scroll up → previous slot, Scroll down → next slot (inverted from default)
                if (inputManager.isCursorCaptured())
                {
                    float scrollOffset = inputManager.consumeScrollOffset();
                    if (scrollOffset != 0.0f)
                    {
                        if (scrollOffset > 0.0f)
                        {
                            // Scroll up → previous slot (with wrap-around)
                            selectedSlot = (selectedSlot + 8) % 9;  // +8 ≡ -1 mod 9
                        }
                        else
                        {
                            // Scroll down → next slot
                            selectedSlot = (selectedSlot + 1) % 9;
                        }
                    }
                }
            }

            // --- 6b. Block Breaking (Hold-to-Break) ---
            // Hold left click to break blocks. Progress resets if:
            //   - The player looks at a different block
            //   - The player releases the mouse button
            //   - The cursor is not captured
            // Continuous hold on the same block continues progress.
            {
                static glm::ivec3 breakingPos(-999, -999, -999);
                static float breakProgress = 0.0f;

                bool shouldBreak = selectedBlock.hit
                                && inputManager.isMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT)
                                && inputManager.isCursorCaptured();

                // [MINING START] Single-line log flag — prints once per mining session
                // Reset when breakingPos changes (new block targeted).
                static bool miningLogged = false;

                if (shouldBreak)
                {
                    // Check if we're still targeting the same block
                    if (breakingPos != selectedBlock.position)
                    {
                        // Started breaking a new block — reset progress and log flag
                        breakingPos = selectedBlock.position;
                        breakProgress = 0.0f;
                        miningLogged = false;  // Reset log flag for new mining session
                    }

                    // Get the block type at the target position
                    BlockType targetType = world.getBlockTypeAt(breakingPos.x, breakingPos.y, breakingPos.z);

                    // Compute effective mining time using MiningSystem (SINGLE canonical source).
                    // main.cpp contains NO mining math — all break time logic is in MiningSystem.
                    Tool activeTool = (hotbar[selectedSlot].type == HotbarSlot::SlotType::Tool)
                        ? hotbar[selectedSlot].getTool()
                        : ToolDefaults::HAND;
                    float breakTime = getEffectiveMiningTime(targetType, activeTool);

                    if (breakTime > 0.0f)
                    {
                        breakProgress += deltaTime;
                        breakRatio = breakProgress / breakTime;  // Expose for progress bar
                        if (breakRatio >= 1.0f)
                        {
                            world.setBlock(breakingPos.x, breakingPos.y, breakingPos.z, BlockType::Air);
                            breakProgress = 0.0f;
                            breakRatio = 0.0f;
                            breakingPos = glm::ivec3(-999, -999, -999);
                        }
                    }
                    else
                    {
                        // Block is not breakable (e.g., Air) — reset
                        breakProgress = 0.0f;
                        breakingPos = glm::ivec3(-999, -999, -999);
                    }
                }
                else
                {
                    // Not holding left click, not targeting, or cursor released — reset
                    breakProgress = 0.0f;
                    breakingPos = glm::ivec3(-999, -999, -999);
                }
            }

            // --- 6c. Block Placement (Right Click) ---
            // =================================================================
            // WORLD OCCUPANCY RULE (NON-NEGOTIABLE)
            // =================================================================
            // Only BLOCKS define world occupancy. Entities are visual-only and
            // are NEVER checked during block placement. The only validation
            // rules are:
            //
            //   1. Target block must be replaceable (Air or non-solid)
            //   2. Placement must not intersect the PLAYER AABB
            //
            // Entities (TestMob, future mobs) do NOT affect placement rules.
            // They can overlap with placed blocks freely — this is intentional.
            // =================================================================
            //
            // NOTE: setBlock() internally rebuilds the affected chunk's mesh
            // AND all 6 adjacent chunks' meshes. We do NOT need to call
            // buildMesh() manually here.
            if (inputManager.isMouseButtonJustPressed(GLFW_MOUSE_BUTTON_RIGHT) && inputManager.isCursorCaptured())
            {
                if (selectedBlock.hit)
                {
                    // [SAFETY] Check if the target block would intersect the player's
                    // bounding box. If so, cancel the placement to prevent self-trapping.
                    int placeX = selectedBlock.adjacentPosition.x;
                    int placeY = selectedBlock.adjacentPosition.y;
                    int placeZ = selectedBlock.adjacentPosition.z;

                    glm::vec3 placePlayerFeet = playerController.getFeetPosition();
                    constexpr glm::vec3 PLAYER_HALF_EXTENTS(0.3f, 0.9f, 0.3f);

                    // Only place blocks if the selected slot holds a BlockType
                    // If the slot holds a tool, right-click does nothing
                    if (hotbar[selectedSlot].type == HotbarSlot::SlotType::Block)
                    {
                        if (!blockIntersectsPlayer(placePlayerFeet, PLAYER_HALF_EXTENTS, placeX, placeY, placeZ))
                        {
                            world.setBlock(placeX, placeY, placeZ, hotbar[selectedSlot].getBlock());
                        }
                    }
                }
            }
        }

        // --- Break charge visual (purely cosmetic) ---
        // Accumulate hold time while targeting a block and holding left click.
        // Decays rapidly when not holding or not targeting.
        if (selectedBlock.hit && inputManager.isMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT) && inputManager.isCursorCaptured())
        {
            breakHoldTime += deltaTime;
            if (breakHoldTime > 0.6f) breakHoldTime = 0.6f;
        }
        else
        {
            breakHoldTime -= deltaTime * 2.0f;
            if (breakHoldTime < 0.0f) breakHoldTime = 0.0f;
        }
        float breakIntensity = breakHoldTime / 0.6f;  // 0.0 to 1.0

        // =====================================================================
        // PHASE 7: Rendering
        // =====================================================================
        // Render all chunk meshes using the camera's view and projection matrices.
        // The renderer handles shader binding, uniform uploads, and draw calls.
        //
        // The visualBobOffset is a purely visual camera offset (e.g., head bob)
        // that is applied to the camera position when computing the view matrix.
        // It does NOT modify the Camera's stored position.
        //
        // Rendering is done inline here (not via World::render()) to decouple
        // World from Renderer and Camera. World exposes getMeshes() which returns
        // the mesh map; we iterate it directly.
        //
        // Behind-camera culling: Before rendering each chunk, we compute the
        // vector from the camera to the chunk center. If the chunk center is
        // more than one half-diagonal behind the camera plane, we skip it.
        // The half-diagonal of a 16x16x16 chunk is sqrt(7.5^2+7.5^2+7.5^2) ≈ 13.0.
        int renderedChunksThisFrame = 0;
        renderer.clear();

        {
            glm::vec3 renderCamPos = camera.getPosition() + playerController.getVisualBobOffset();
            glm::vec3 renderCamFwd = glm::normalize(camera.getForward());

            const auto& meshes = world.getMeshes();
            for (const auto& [pos, mesh] : meshes)
            {
                if (!mesh.isValid())
                    continue;

                // Compute chunk world-space AABB center
                float minX = static_cast<float>(pos.cx * CHUNK_WIDTH);
                float minY = static_cast<float>(pos.cy * CHUNK_HEIGHT);
                float minZ = static_cast<float>(pos.cz * CHUNK_DEPTH);
                float maxX = static_cast<float>((pos.cx + 1) * CHUNK_WIDTH - 1);
                float maxY = static_cast<float>((pos.cy + 1) * CHUNK_HEIGHT - 1);
                float maxZ = static_cast<float>((pos.cz + 1) * CHUNK_DEPTH - 1);

                glm::vec3 center(
                    (minX + maxX) * 0.5f,
                    (minY + maxY) * 0.5f,
                    (minZ + maxZ) * 0.5f
                );

                glm::vec3 toChunk = center - renderCamPos;
                float dist = glm::dot(toChunk, renderCamFwd);
                if (dist < -13.0f)
                    continue;

                renderer.renderMesh(&camera, &mesh, playerController.getVisualBobOffset());
                ++renderedChunksThisFrame;
            }
        }


        // --- Render all entities ---
        // Entities are rendered AFTER world geometry but BEFORE UI overlays
        // (face highlight, ghost block, crosshair, hotbar).
        entityManager.renderEntities();

        // --- Render block selection highlight ---
        // If the player is looking at a block within reach, render a face
        // highlight overlay on the targeted block face.
        if (selectedBlock.hit)
        {
            renderer.renderFaceHighlight(
                selectedBlock.position.x,
                selectedBlock.position.y,
                selectedBlock.position.z,
                selectedBlock.hitNormal,
                breakIntensity
            );

            // --- Render target wireframe around the hit block ---
            // This replaces the old ghost block placement preview.
            // It renders a bright cyan wireframe cube around the targeted
            // block position, slightly expanded to avoid z-fighting.
            // This is purely a visualization of the raycast hit — it does
            // NOT affect block placement logic.
            renderer.renderTargetWireframe(
                selectedBlock.position.x,
                selectedBlock.position.y,
                selectedBlock.position.z
            );
        }

        // --- Render crosshair overlay ---
        renderer.renderCrosshair();

        // --- Render health and death-state overlays ---
        renderer.renderHealthBar(playerHealth, maxPlayerHealth);
        if (playerDead)
        {
            renderer.renderDeathPrompt();
        }

        // --- Render hotbar UI ---
        renderer.renderHotbar(hotbar.data(), selectedSlot, breakRatio);

        // =====================================================================
        // FPS Counter Update
        // =====================================================================
        // Count frames and update the displayed FPS value once per second.
        //
        // fpsFrameCount is incremented every frame. When 1 second has elapsed
        // since the last update, fpsDisplayValue is set to the accumulated
        // frame count and fpsFrameCount is reset to 0.
        //
        // This means the FPS display updates once per second and shows the
        // average FPS over the last second. This is smoother and more readable
        // than per-frame updates which would flicker rapidly.
        // =========================================================================
        fpsFrameCount++;
        auto fpsNow = Clock::now();
        auto fpsElapsed = std::chrono::duration<float>(fpsNow - fpsTimer).count();
        if (fpsElapsed >= 1.0f)
        {
            // Update all display values once per second for stability.
            // FPS: accumulated frame count over the last second.
            // Loaded Chunks: number of chunks in memory (m_chunks.size()).
            // Rendered Chunks: number of chunks actually submitted for rendering.
            fpsDisplayValue = fpsFrameCount;
            loadedChunksDisplay = static_cast<int>(world.getChunkCount());
            renderedChunksDisplay = renderedChunksThisFrame;
            fpsFrameCount = 0;
            fpsTimer = fpsNow;
        }

        // --- Render statistics overlay in top-left corner ---
        // Displays FPS, Loaded Chunks, and Rendered Chunks as three rows
        // of digit quads. Values are updated once per second.
        renderer.renderFPS(fpsDisplayValue, loadedChunksDisplay, renderedChunksDisplay);


        // =====================================================================
        // PHASE 8: Buffer Swap
        // =====================================================================
        // Swap the front and back buffers to display the rendered frame.
        // This must be the LAST operation each frame.
        window->swapBuffers();

    }

    // =========================================================================
    // Shutdown
    // =========================================================================
    // Save player data and all dirty chunks before exiting.
    std::cout << std::endl;
    std::cout << "[Main] Shutting down..." << std::endl;

    // Save player data
    glm::vec3 finalPlayerFeet = playerController.getFeetPosition();
    savePlayerData(world, camera, finalPlayerFeet);

    // Save all dirty chunks
    world.saveAllDirtyChunks();

    std::cout << "[Main] Goodbye!" << std::endl;

    return 0;
}
