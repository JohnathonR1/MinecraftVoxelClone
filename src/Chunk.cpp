// =============================================================================
// Chunk.cpp
// =============================================================================
// Implementation of the Chunk class, test generation functions, and debug
// utilities for the voxel data system.
//
// This file handles:
//   - Chunk block access with bounds checking (getBlock, setBlock)
//   - Bulk chunk operations (fill, clear)
//   - Test chunk generation (empty, solid, flat terrain)
//   - Debug statistics (CountBlocksOfType, PrintChunkStatistics)
// =============================================================================

#include "Chunk.h"
#include "Block.h"
#include "ChunkConstants.h"

#include <algorithm>
#include <iostream>
#include <string>

// =============================================================================
// Chunk Implementation
// =============================================================================

const Block& Chunk::getBlock(int x, int y, int z) const
{
    // Validate coordinates before accessing the array
    if (!isValidPosition(x, y, z))
    {
        throw std::out_of_range(
            "Chunk::getBlock: Coordinates (" + std::to_string(x) + ", " +
            std::to_string(y) + ", " + std::to_string(z) +
            ") are out of bounds for chunk of size " +
            std::to_string(CHUNK_WIDTH) + "x" +
            std::to_string(CHUNK_HEIGHT) + "x" +
            std::to_string(CHUNK_DEPTH)
        );
    }

    return getBlockUnsafe(x, y, z);
}

void Chunk::setBlock(int x, int y, int z, const Block& block)
{
    // Validate coordinates before accessing the array
    if (!isValidPosition(x, y, z))
    {
        throw std::out_of_range(
            "Chunk::setBlock: Coordinates (" + std::to_string(x) + ", " +
            std::to_string(y) + ", " + std::to_string(z) +
            ") are out of bounds for chunk of size " +
            std::to_string(CHUNK_WIDTH) + "x" +
            std::to_string(CHUNK_HEIGHT) + "x" +
            std::to_string(CHUNK_DEPTH)
        );
    }

    setBlockUnsafe(x, y, z, block);
}

void Chunk::fill(const Block& block) noexcept
{
    // Fill the entire block array with the given block type.
    // std::fill is efficient and may be vectorized by the compiler.
    std::fill(m_blocks.begin(), m_blocks.end(), block);
}

void Chunk::clear() noexcept
{
    // Reset all blocks to Air (default Block constructor)
    fill(Block(BlockType::Air));
}

// =============================================================================
// Test Generation Functions
// =============================================================================
// These functions have been moved to ChunkGeneration.cpp.
// They are declared in ChunkGeneration.h.
// =============================================================================

// =============================================================================
// Debug Utilities
// =============================================================================
// These functions have been moved to ChunkGeneration.cpp.
// They are declared in ChunkGeneration.h.
// =============================================================================
