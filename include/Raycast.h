// =============================================================================
// Raycast.h
// =============================================================================
// Purpose: Provides voxel raycasting using the DDA (Digital Differential
//          Analyzer) algorithm for block interaction (mining/placement).
//
// The DDA algorithm is the standard approach for voxel raycasting. It steps
// through the voxel grid along a ray, visiting each block the ray passes
// through, until it hits a solid block or exceeds the maximum distance.
//
// Why DDA instead of simple stepping:
//   - DDA is O(n) where n is the number of blocks visited, not the step count
//   - It guarantees we visit every block the ray passes through, even at
//     glancing angles where small step sizes would miss blocks
//   - It's the same algorithm used by Minecraft for block picking
//   - It's numerically robust and handles edge cases correctly
//
// How it works:
//   1. Start at the camera position (ray origin)
//   2. Determine which voxel grid cell the origin is in
//   3. Calculate the distance along the ray to the next grid boundary
//      in each axis (tMaxX, tMaxY, tMaxZ)
//   4. Step to the next grid cell by moving in the axis with the smallest tMax
//   5. Check if the new cell contains a solid block
//   6. Repeat until we hit a block or exceed max distance
//
// Data Flow:
// ==========
//   Camera (position + forward direction)
//     |
//     v
//   Raycast::cast() - DDA algorithm
//     |
//     v
//   RaycastResult { hitPos, previousPos, blockType, hitNormal }
//     |
//     v
//   World::setBlock() - Modify the block
//     |
//     v
//   World::buildMesh() - Rebuild affected chunk mesh
// =============================================================================

#pragma once

#include "Block.h"
#include "ChunkConstants.h"

#include <glm/glm.hpp>

#include <functional>

// Forward declarations
class World;

/**
 * @struct RaycastResult
 * @brief Contains the result of a raycast operation.
 *
 * If a block was hit, hitBlockType will not be Air, and hitPos will contain
 * the world coordinates of the face that was hit. previousPos contains the
 * coordinates of the empty space just before the hit (used for block placement).
 */
struct RaycastResult
{
    bool hit = false;              ///< Whether a solid block was hit
    glm::ivec3 hitPos;             ///< World coordinates of the hit block
    glm::ivec3 previousPos;        ///< World coordinates of the empty space before the hit
    glm::ivec3 hitNormal;          ///< Normal of the face that was hit (e.g., (0, 1, 0) for top)
    BlockType hitBlockType = BlockType::Air;  ///< Type of the block that was hit
    float distance = 0.0f;         ///< Distance from ray origin to hit point
};

/**
 * @class Raycast
 * @brief Static class providing voxel raycasting via the DDA algorithm.
 *
 * Casts a ray through the voxel grid and returns information about the
 * first solid block intersected. Used for block mining (left-click) and
 * block placement (right-click).
 */
class Raycast
{
public:
    /**
     * @brief Maximum raycast distance in world units (unlimited fallback).
     *
     * This is the hard upper limit for the DDA algorithm to prevent infinite
     * loops. The actual interaction reach distance is controlled by the
     * REACH_DISTANCE constant below, which is enforced by the caller.
     */
    static constexpr float MAX_DISTANCE = 128.0f;

    /**
     * @brief Maximum reach distance for player block interaction.
     *
     * Blocks farther than this distance from the camera cannot be:
     *   - Broken (left click)
     *   - Placed (right click)
     *   - Highlighted (selection outline)
     *
     * This is enforced in the raycast result processing (the caller checks
     * result.distance <= REACH_DISTANCE before allowing interaction).
     */
    static constexpr float REACH_DISTANCE = 8.0f;

    /**
     * @brief Cast a ray through the voxel world using the DDA algorithm.
     *
     * Steps through the voxel grid along the ray direction, checking each
     * block position for solid blocks. Returns the first solid block hit,
     * or a result with hit=false if no block is found within MAX_DISTANCE.
     *
     * @param origin    The ray origin in world space (camera position).
     * @param direction The ray direction (normalized, camera forward).
     * @param world     Reference to the World for block queries.
     * @return RaycastResult Information about the hit, or hit=false if none.
     */
    static RaycastResult cast(const glm::vec3& origin,
                              const glm::vec3& direction,
                              const World& world);

private:
    /**
     * @brief Convert a floating-point position to integer grid coordinates.
     *
     * Uses floor to handle negative coordinates correctly.
     * For example, position -0.5 maps to grid cell -1.
     *
     * @param pos The floating-point position.
     * @return int The integer grid coordinate.
     */
    static int floorToInt(float pos);
};
