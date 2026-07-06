// =============================================================================
// Raycast.cpp
// =============================================================================
// Implementation of the DDA (Digital Differential Analyzer) voxel raycasting
// algorithm for block interaction.
//
// The DDA Algorithm:
// ==================
// The DDA algorithm efficiently steps through a 3D voxel grid along a ray.
// Instead of taking small fixed steps (which can miss blocks), it calculates
// exactly which grid cell boundaries the ray crosses and in what order.
//
// Key concepts:
//   - tMaxX, tMaxY, tMaxZ: The distance along the ray to the next grid
//     boundary in each axis. The smallest tMax determines which axis we
//     step in next.
//   - tDeltaX, tDeltaY, tDeltaZ: The distance between consecutive grid
//     boundaries in each axis (constant for a given ray direction).
//   - stepX, stepY, stepZ: The direction of stepping (+1 or -1) in each
//     axis, determined by the sign of the ray direction components.
//
// Pseudocode:
//   1. Start at the voxel containing the ray origin
//   2. Calculate tMax and tDelta for each axis
//   3. Loop:
//      a. Find the axis with the smallest tMax
//      b. Step one voxel in that axis direction
//      c. Add tDelta to tMax for that axis
//      d. Check if the new voxel contains a solid block
//      e. If yes, return hit result
//      f. If distance exceeds MAX_DISTANCE, return no hit
//
// This algorithm guarantees we visit every voxel the ray passes through,
// in the correct order, with no missed blocks.
// =============================================================================

#include "Raycast.h"
#include "World.h"

#include <glm/glm.hpp>

#include <iostream>
#include <cmath>
#include <algorithm>
#include <limits>

// =============================================================================
// DDA Raycasting Implementation
// =============================================================================

RaycastResult Raycast::cast(const glm::vec3& origin,
                            const glm::vec3& direction,
                            const World& world)
{
    RaycastResult result;

    // --- Step 1: Determine the starting voxel ---
    // The ray origin may be inside a block (e.g., the player's head).
    // We start from the voxel containing the origin.
    int voxelX = floorToInt(origin.x);
    int voxelY = floorToInt(origin.y);
    int voxelZ = floorToInt(origin.z);

    // --- Step 2: Determine step direction and tDelta for each axis ---
    // step: +1 if moving in positive direction, -1 if negative
    // tDelta: distance along ray to cross one full voxel in this axis
    //   tDelta = abs(1.0 / direction.component)
    //   If direction is 0, set tDelta to infinity (we never step in that axis)

    int stepX = (direction.x > 0.0f) ? 1 : ((direction.x < 0.0f) ? -1 : 0);
    int stepY = (direction.y > 0.0f) ? 1 : ((direction.y < 0.0f) ? -1 : 0);
    int stepZ = (direction.z > 0.0f) ? 1 : ((direction.z < 0.0f) ? -1 : 0);

    // tDelta: distance to travel one full voxel in each axis
    // Use a large value (infinity) for zero-direction components to prevent
    // division by zero and ensure we never step in that axis
    constexpr float INF = std::numeric_limits<float>::max();

    float tDeltaX = (direction.x != 0.0f) ? std::abs(1.0f / direction.x) : INF;
    float tDeltaY = (direction.y != 0.0f) ? std::abs(1.0f / direction.y) : INF;
    float tDeltaZ = (direction.z != 0.0f) ? std::abs(1.0f / direction.z) : INF;

    // --- Step 3: Calculate tMax for each axis ---
    // tMax is the distance along the ray to the FIRST grid boundary in each axis.
    // It's calculated as the distance from the origin to the next integer boundary
    // in the step direction, divided by the direction component.
    //
    // For positive direction: tMax = (ceil(origin) - origin) / direction
    // For negative direction: tMax = (origin - floor(origin)) / direction
    //
    // Simplified: tMax = (nextBoundary - origin) / direction
    //   where nextBoundary = floor(origin) + 1 for positive direction
    //         nextBoundary = floor(origin)     for negative direction

    float tMaxX, tMaxY, tMaxZ;

    if (stepX > 0)
    {
        tMaxX = (static_cast<float>(voxelX) + 1.0f - origin.x) / direction.x;
    }
    else if (stepX < 0)
    {
        tMaxX = (origin.x - static_cast<float>(voxelX)) / -direction.x;
    }
    else
    {
        tMaxX = INF;  // Not moving in X axis
    }

    if (stepY > 0)
    {
        tMaxY = (static_cast<float>(voxelY) + 1.0f - origin.y) / direction.y;
    }
    else if (stepY < 0)
    {
        tMaxY = (origin.y - static_cast<float>(voxelY)) / -direction.y;
    }
    else
    {
        tMaxY = INF;  // Not moving in Y axis
    }

    if (stepZ > 0)
    {
        tMaxZ = (static_cast<float>(voxelZ) + 1.0f - origin.z) / direction.z;
    }
    else if (stepZ < 0)
    {
        tMaxZ = (origin.z - static_cast<float>(voxelZ)) / -direction.z;
    }
    else
    {
        tMaxZ = INF;  // Not moving in Z axis
    }

    // --- Step 4: Walk through the voxel grid ---
    // We keep track of the previous voxel position so we can report it
    // for block placement (the empty space just before the hit block).
    int prevVoxelX = voxelX;
    int prevVoxelY = voxelY;
    int prevVoxelZ = voxelZ;

    // Track which axis we last stepped in (for computing the hit normal)
    int lastAxis = -1;  // 0=X, 1=Y, 2=Z
    int lastStepDir = 0;  // +1 or -1

    // The current distance traveled along the ray
    float distance = 0.0f;

    // Maximum number of iterations to prevent infinite loops
    // In practice, we should never hit this with MAX_DISTANCE = 128
    constexpr int MAX_ITERATIONS = 256;

    for (int i = 0; i < MAX_ITERATIONS; ++i)
    {
        // --- Check if we've exceeded the maximum distance ---
        // The distance is the minimum of tMax values (the next boundary we'll cross)
        float nextBoundaryDist = std::min({tMaxX, tMaxY, tMaxZ});
        if (nextBoundaryDist > MAX_DISTANCE)
        {
            // No block found within range
            break;
        }

        // --- Step to the next voxel ---
        // Move in the axis with the smallest tMax value.
        // This is the next grid boundary the ray will cross.
        if (tMaxX < tMaxY)
        {
            if (tMaxX < tMaxZ)
            {
                // Step in X axis
                distance = tMaxX;
                prevVoxelX = voxelX;
                prevVoxelY = voxelY;
                prevVoxelZ = voxelZ;
                voxelX += stepX;
                tMaxX += tDeltaX;
                lastAxis = 0;
                lastStepDir = stepX;
            }
            else
            {
                // Step in Z axis
                distance = tMaxZ;
                prevVoxelX = voxelX;
                prevVoxelY = voxelY;
                prevVoxelZ = voxelZ;
                voxelZ += stepZ;
                tMaxZ += tDeltaZ;
                lastAxis = 2;
                lastStepDir = stepZ;
            }
        }
        else
        {
            if (tMaxY < tMaxZ)
            {
                // Step in Y axis
                distance = tMaxY;
                prevVoxelX = voxelX;
                prevVoxelY = voxelY;
                prevVoxelZ = voxelZ;
                voxelY += stepY;
                tMaxY += tDeltaY;
                lastAxis = 1;
                lastStepDir = stepY;
            }
            else
            {
                // Step in Z axis
                distance = tMaxZ;
                prevVoxelX = voxelX;
                prevVoxelY = voxelY;
                prevVoxelZ = voxelZ;
                voxelZ += stepZ;
                tMaxZ += tDeltaZ;
                lastAxis = 2;
                lastStepDir = stepZ;
            }
        }

        // --- Check if the current voxel contains a solid block ---
        // We use the World's isBlockSolidAt method which handles cross-chunk
        // lookups correctly.
        if (world.isBlockSolidAt(voxelX, voxelY, voxelZ))
        {
            // We hit a solid block!
            result.hit = true;
            result.hitPos = glm::ivec3(voxelX, voxelY, voxelZ);
            result.previousPos = glm::ivec3(prevVoxelX, prevVoxelY, prevVoxelZ);
            result.distance = distance;

            // Compute the hit normal based on which axis we stepped in
            // and the direction of the step
            glm::ivec3 normal(0, 0, 0);
            if (lastAxis == 0) normal.x = -lastStepDir;  // Opposite of step direction
            if (lastAxis == 1) normal.y = -lastStepDir;
            if (lastAxis == 2) normal.z = -lastStepDir;
            result.hitNormal = normal;

            // Get the block type from the world
            result.hitBlockType = world.getBlockTypeAt(voxelX, voxelY, voxelZ);

            break;
        }
    }

    return result;
}

// =============================================================================
// Helper Functions
// =============================================================================

int Raycast::floorToInt(float pos)
{
    // C++ casts truncate toward zero, which is wrong for negative numbers.
    // For example, -0.5 should floor to -1, but (int)(-0.5) gives 0.
    // We use floorf() to get the correct result.
    return static_cast<int>(std::floor(pos));
}
