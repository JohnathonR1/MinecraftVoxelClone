// =============================================================================
// Chunk.h
// =============================================================================
// Purpose: Defines the Chunk class, which represents a fixed-size volume of
//          blocks in the voxel world.
//
// A Chunk is the fundamental unit of world storage. It contains a contiguous
// array of Block objects arranged in a 3D grid of size CHUNK_WIDTH x
// CHUNK_HEIGHT x CHUNK_DEPTH (default: 16x16x16 = 4096 blocks).
//
// Why this class exists:
//   - Encapsulates all block data for a single chunk in one place
//   - Provides a clean interface for reading and writing blocks by (x, y, z)
//   - Handles coordinate-to-index conversion internally
//   - Will later support mesh generation, lighting, and serialization
//   - Designed to be lightweight and cache-friendly (contiguous array)
//
// Memory layout:
//   Blocks are stored in a flat std::array<Block, CHUNK_VOLUME>.
//   Index = (y * CHUNK_WIDTH * CHUNK_DEPTH) + (z * CHUNK_WIDTH) + x
//   This is a "Y-major" layout where Y varies slowest, which is optimal
//   for vertical traversal (common in terrain generation and lighting).
//
// How it communicates with other systems:
//   - World management: Creates, stores, and manages Chunk instances
//   - Mesh generation: Reads block data to generate visible geometry
//   - Terrain generation: Writes block data during world creation
//   - Save/Load: Serializes and deserializes block data to/from disk
//   - Physics: Queries block types for collision detection
// =============================================================================

#pragma once

#include "Block.h"
#include "ChunkConstants.h"

#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>

/**
 * @class Chunk
 * @brief Represents a fixed-size volume of blocks in the voxel world.
 *
 * A Chunk stores all its blocks in a single contiguous array for cache
 * efficiency. Blocks are accessed using 3D coordinates (x, y, z) which
 * are converted to a 1D index internally.
 *
 * The chunk uses a Y-major indexing scheme:
 *   index = (y * CHUNK_WIDTH * CHUNK_DEPTH) + (z * CHUNK_WIDTH) + x
 *
 * This layout is optimal for vertical operations like terrain generation
 * and lighting propagation, which commonly iterate over Y first.
 */
class Chunk
{
public:
    /**
     * @brief Type alias for the internal block storage array.
     *
     * Using a fixed-size std::array ensures:
     *   - Contiguous memory layout (cache-friendly)
     *   - No dynamic allocations (stored inline in the Chunk object)
     *   - Compile-time size checking
     *   - STL algorithm compatibility (iterators, algorithms)
     */
    using BlockArray = std::array<Block, CHUNK_VOLUME>;

    /**
     * @brief Construct a new empty Chunk.
     *
     * All blocks are initialized to Air by default (the Block default constructor).
     */
    Chunk() = default;

    /**
     * @brief Destroy the Chunk.
     */
    ~Chunk() = default;

    // Allow copy and move (chunks are value types that can be relocated)
    Chunk(const Chunk&) = default;
    Chunk& operator=(const Chunk&) = default;
    Chunk(Chunk&&) = default;
    Chunk& operator=(Chunk&&) = default;

    // =========================================================================
    // Block Access
    // =========================================================================

    /**
     * @brief Get a block at the specified local coordinates.
     *
     * Coordinates are relative to the chunk origin (0, 0, 0 is the
     * minimum corner of the chunk).
     *
     * @param x Local X coordinate [0, CHUNK_WIDTH).
     * @param y Local Y coordinate [0, CHUNK_HEIGHT).
     * @param z Local Z coordinate [0, CHUNK_DEPTH).
     * @return const Block& Reference to the block at the given position.
     * @throws std::out_of_range if coordinates are out of bounds.
     */
    const Block& getBlock(int x, int y, int z) const;

    /**
     * @brief Set a block at the specified local coordinates.
     *
     * Coordinates are relative to the chunk origin (0, 0, 0 is the
     * minimum corner of the chunk).
     *
     * @param x     Local X coordinate [0, CHUNK_WIDTH).
     * @param y     Local Y coordinate [0, CHUNK_HEIGHT).
     * @param z     Local Z coordinate [0, CHUNK_DEPTH).
     * @param block The block to place at the given position.
     * @throws std::out_of_range if coordinates are out of bounds.
     */
    void setBlock(int x, int y, int z, const Block& block);

    /**
     * @brief Get a block at the specified local coordinates (no bounds check).
     *
     * This is an unsafe accessor that skips bounds checking for performance.
     * Only use this when you know the coordinates are valid.
     *
     * @param x Local X coordinate [0, CHUNK_WIDTH).
     * @param y Local Y coordinate [0, CHUNK_HEIGHT).
     * @param z Local Z coordinate [0, CHUNK_DEPTH).
     * @return const Block& Reference to the block at the given position.
     */
    const Block& getBlockUnsafe(int x, int y, int z) const;

    /**
     * @brief Set a block at the specified local coordinates (no bounds check).
     *
     * This is an unsafe mutator that skips bounds checking for performance.
     * Only use this when you know the coordinates are valid.
     *
     * @param x     Local X coordinate [0, CHUNK_WIDTH).
     * @param y     Local Y coordinate [0, CHUNK_HEIGHT).
     * @param z     Local Z coordinate [0, CHUNK_DEPTH).
     * @param block The block to place at the given position.
     */
    void setBlockUnsafe(int x, int y, int z, const Block& block);

    // =========================================================================
    // Validation
    // =========================================================================

    /**
     * @brief Check if the given local coordinates are within the chunk bounds.
     *
     * @param x Local X coordinate.
     * @param y Local Y coordinate.
     * @param z Local Z coordinate.
     * @return true if the coordinates are valid (within chunk bounds).
     * @return false if the coordinates are out of bounds.
     */
    static bool isValidPosition(int x, int y, int z) noexcept;

    // =========================================================================
    // Utility
    // =========================================================================

    /**
     * @brief Get a pointer to the raw block data array.
     *
     * Useful for serialization, bulk operations, and passing to APIs
     * that need contiguous memory.
     *
     * @return const Block* Pointer to the first block in the array.
     */
    const Block* data() const noexcept { return m_blocks.data(); }

    /**
     * @brief Get a pointer to the raw block data array (mutable).
     *
     * @return Block* Pointer to the first block in the array.
     */
    Block* data() noexcept { return m_blocks.data(); }

    /**
     * @brief Get the total number of blocks in this chunk.
     *
     * @return constexpr size_t CHUNK_WIDTH * CHUNK_HEIGHT * CHUNK_DEPTH.
     */
    constexpr size_t size() const noexcept { return CHUNK_VOLUME; }

    /**
     * @brief Fill the entire chunk with a single block type.
     *
     * This is more efficient than setting blocks individually.
     *
     * @param block The block type to fill the chunk with.
     */
    void fill(const Block& block) noexcept;

    /**
     * @brief Reset all blocks in the chunk to Air.
     */
    void clear() noexcept;

    // =========================================================================
    // Dirty Flag (for save/load system)
    // =========================================================================

    /**
     * @brief Mark this chunk as dirty (needs saving to disk).
     *
     * The dirty flag is set to true whenever a block in this chunk is
     * modified. It is cleared after the chunk is saved to disk.
     *
     * Dirty chunks are saved:
     *   1. When the chunk is unloaded by the streaming system
     *   2. When the game shuts down
     */
    void markDirty() noexcept { m_dirty = true; }

    /**
     * @brief Clear the dirty flag (called after saving).
     */
    void clearDirty() noexcept { m_dirty = false; }

    /**
     * @brief Check if this chunk is dirty (needs saving).
     *
     * @return true if the chunk has been modified since last save.
     */
    bool isDirty() const noexcept { return m_dirty; }

private:
    /**
     * @brief Convert 3D local coordinates to a 1D array index.
     *
     * Uses Y-major indexing:
     *   index = (y * CHUNK_WIDTH * CHUNK_DEPTH) + (z * CHUNK_WIDTH) + x
     *
     * This layout is chosen because:
     *   - Y varies slowest, which is optimal for vertical operations
     *   - X varies fastest, which is good for horizontal traversal
     *   - Matches the natural "slice-by-slice" mental model of a chunk
     *
     * @param x Local X coordinate [0, CHUNK_WIDTH).
     * @param y Local Y coordinate [0, CHUNK_HEIGHT).
     * @param z Local Z coordinate [0, CHUNK_DEPTH).
     * @return size_t The 1D index into the block array.
     */
    static size_t getIndex(int x, int y, int z) noexcept;

    // =========================================================================
    // Member Variables
    // =========================================================================

    /**
     * @brief The block data storage.
     *
     * A contiguous array of all blocks in this chunk. The array is
     * stored directly in the Chunk object (no heap allocation) for
     * cache efficiency and to avoid pointer indirection.
     *
     * Size: 4096 blocks × 1 byte = 4 KB per chunk.
     */
    BlockArray m_blocks;

    /**
     * @brief Dirty flag for the save/load system.
     *
     * Set to true when a block in this chunk is modified.
     * Cleared after the chunk is saved to disk.
     * Used by the streaming system to determine which chunks
     * need to be saved before unloading.
     */
    bool m_dirty = false;
};

// =============================================================================
// Inline Implementation
// =============================================================================
// These methods are defined inline in the header because they are small,
// performance-critical, and benefit from inlining at the call site.
// =============================================================================

inline size_t Chunk::getIndex(int x, int y, int z) noexcept
{
    // Y-major indexing: Y varies slowest, X varies fastest.
    // This layout is optimal for vertical operations.
    return static_cast<size_t>(y) * CHUNK_WIDTH * CHUNK_DEPTH +
           static_cast<size_t>(z) * CHUNK_WIDTH +
           static_cast<size_t>(x);
}

inline bool Chunk::isValidPosition(int x, int y, int z) noexcept
{
    // Check all three coordinates against the chunk dimensions
    return x >= 0 && x < CHUNK_WIDTH &&
           y >= 0 && y < CHUNK_HEIGHT &&
           z >= 0 && z < CHUNK_DEPTH;
}

inline const Block& Chunk::getBlockUnsafe(int x, int y, int z) const
{
    return m_blocks[getIndex(x, y, z)];
}

inline void Chunk::setBlockUnsafe(int x, int y, int z, const Block& block)
{
    m_blocks[getIndex(x, y, z)] = block;
}
