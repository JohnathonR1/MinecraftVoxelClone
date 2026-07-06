// =============================================================================
// ChunkPosition.h
// =============================================================================
// Purpose: Defines the ChunkPosition struct used to identify chunks in the
//          world coordinate system.
//
// A ChunkPosition represents the position of a chunk in chunk-coordinate space.
// Chunk coordinates are different from block coordinates:
//   - Chunk (0, 0, 0) contains blocks from (0, 0, 0) to (15, 15, 15)
//   - Chunk (1, 0, 0) contains blocks from (16, 0, 0) to (31, 15, 15)
//   - Chunk (-1, 0, 0) contains blocks from (-16, 0, 0) to (-1, 15, 15)
//
// The struct provides:
//   1. Simple (x, y, z) storage for chunk coordinates
//   2. Equality comparison for use in hash maps
//   3. A hash function specialization for std::unordered_map
//   4. Utility methods for converting between chunk and block coordinates
// =============================================================================

#pragma once

#include "ChunkConstants.h"

#include <cstddef>
#include <functional>

/**
 * @struct ChunkPosition
 * @brief Identifies a chunk's position in the world grid.
 *
 * Each chunk in the world is uniquely identified by its (cx, cy, cz)
 * position in chunk-coordinate space. A chunk at (cx, cy, cz) contains
 * blocks with world coordinates:
 *   x: [cx * CHUNK_WIDTH,  (cx + 1) * CHUNK_WIDTH)
 *   y: [cy * CHUNK_HEIGHT, (cy + 1) * CHUNK_HEIGHT)
 *   z: [cz * CHUNK_DEPTH,  (cz + 1) * CHUNK_DEPTH)
 */
struct ChunkPosition
{
    int cx;  ///< Chunk X coordinate
    int cy;  ///< Chunk Y coordinate
    int cz;  ///< Chunk Z coordinate

    /**
     * @brief Construct a new ChunkPosition.
     *
     * @param x Chunk X coordinate (default: 0).
     * @param y Chunk Y coordinate (default: 0).
     * @param z Chunk Z coordinate (default: 0).
     */
    constexpr ChunkPosition(int x = 0, int y = 0, int z = 0) noexcept
        : cx(x), cy(y), cz(z)
    {
    }

    /**
     * @brief Equality comparison for ChunkPosition.
     *
     * Two positions are equal if all three coordinates match.
     *
     * @param other The other position to compare with.
     * @return true if all coordinates are equal.
     */
    constexpr bool operator==(const ChunkPosition& other) const noexcept
    {
        return cx == other.cx && cy == other.cy && cz == other.cz;
    }

    /**
     * @brief Inequality comparison for ChunkPosition.
     *
     * @param other The other position to compare with.
     * @return true if any coordinate differs.
     */
    constexpr bool operator!=(const ChunkPosition& other) const noexcept
    {
        return !(*this == other);
    }

    // =========================================================================
    // Coordinate Conversion Utilities
    // =========================================================================

    /**
     * @brief Convert a world block position to a chunk position.
     *
     * Uses floor division to handle negative coordinates correctly.
     * For example, block at x=-1 is in chunk at cx=-1 (not cx=0).
     *
     * @param worldX World X coordinate of a block.
     * @return int The chunk X coordinate containing that block.
     */
    static constexpr int worldToChunkX(int worldX) noexcept
    {
        // Floor division for negative numbers:
        // In C++, integer division truncates toward zero.
        // For negative numbers, we need to round toward negative infinity.
        if (worldX >= 0)
            return worldX / CHUNK_WIDTH;
        else
            return (worldX - CHUNK_WIDTH + 1) / CHUNK_WIDTH;
    }

    /**
     * @brief Convert a world block position to a chunk position.
     *
     * @param worldY World Y coordinate of a block.
     * @return int The chunk Y coordinate containing that block.
     */
    static constexpr int worldToChunkY(int worldY) noexcept
    {
        if (worldY >= 0)
            return worldY / CHUNK_HEIGHT;
        else
            return (worldY - CHUNK_HEIGHT + 1) / CHUNK_HEIGHT;
    }

    /**
     * @brief Convert a world block position to a chunk position.
     *
     * @param worldZ World Z coordinate of a block.
     * @return int The chunk Z coordinate containing that block.
     */
    static constexpr int worldToChunkZ(int worldZ) noexcept
    {
        if (worldZ >= 0)
            return worldZ / CHUNK_DEPTH;
        else
            return (worldZ - CHUNK_DEPTH + 1) / CHUNK_DEPTH;
    }

    /**
     * @brief Convert a world block position to a local block position within
     *        its containing chunk.
     *
     * Uses modular arithmetic with proper handling of negative coordinates.
     * For example, block at x=-1 has local x=15 (the last block in chunk -1).
     *
     * @param worldX World X coordinate of a block.
     * @return int The local X coordinate within the chunk [0, CHUNK_WIDTH).
     */
    static constexpr int worldToLocalX(int worldX) noexcept
    {
        int local = worldX % CHUNK_WIDTH;
        if (local < 0) local += CHUNK_WIDTH;
        return local;
    }

    /**
     * @brief Convert a world block position to a local block position within
     *        its containing chunk.
     *
     * @param worldY World Y coordinate of a block.
     * @return int The local Y coordinate within the chunk [0, CHUNK_HEIGHT).
     */
    static constexpr int worldToLocalY(int worldY) noexcept
    {
        int local = worldY % CHUNK_HEIGHT;
        if (local < 0) local += CHUNK_HEIGHT;
        return local;
    }

    /**
     * @brief Convert a world block position to a local block position within
     *        its containing chunk.
     *
     * @param worldZ World Z coordinate of a block.
     * @return int The local Z coordinate within the chunk [0, CHUNK_DEPTH).
     */
    static constexpr int worldToLocalZ(int worldZ) noexcept
    {
        int local = worldZ % CHUNK_DEPTH;
        if (local < 0) local += CHUNK_DEPTH;
        return local;
    }
};

// =============================================================================
// Hash Function Specialization for std::unordered_map
// =============================================================================

/**
 * @brief Hash function for ChunkPosition.
 *
 * Combines the three coordinates into a single hash value using a
 * bit-mixing approach that provides good distribution for voxel world
 * coordinates. Uses the standard hash combine technique from boost.
 *
 * The hash is designed to:
 *   - Produce unique values for nearby chunk positions
 *   - Avoid collisions in common patterns (e.g., (1,0,0), (0,1,0), (0,0,1))
 *   - Be fast to compute (just a few integer operations)
 */
namespace std
{
    template<>
    struct hash<ChunkPosition>
    {
        /**
         * @brief Compute a hash value for a ChunkPosition.
         *
         * Uses a simple but effective hash combining technique:
         *   hash = cx * 73856093 ^ cy * 19349663 ^ cz * 83492791
         *
         * These are large prime numbers chosen to provide good bit mixing
         * for 3D coordinates. This is a well-known hash for spatial hashing.
         *
         * @param pos The ChunkPosition to hash.
         * @return size_t The hash value.
         */
        size_t operator()(const ChunkPosition& pos) const noexcept
        {
            // Use large primes for good bit mixing in 3D
            constexpr size_t PRIME1 = 73856093;
            constexpr size_t PRIME2 = 19349663;
            constexpr size_t PRIME3 = 83492791;

            return static_cast<size_t>(pos.cx) * PRIME1 ^
                   static_cast<size_t>(pos.cy) * PRIME2 ^
                   static_cast<size_t>(pos.cz) * PRIME3;
        }
    };
}
