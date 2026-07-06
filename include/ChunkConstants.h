// =============================================================================
// ChunkConstants.h
// =============================================================================
// Purpose: Defines the dimensions of a single chunk in the voxel world.
//
// A chunk is a fixed-size volume of blocks that serves as the fundamental
// unit of the voxel world. All chunks have the same dimensions, which are
// defined here as compile-time constants.
//
// Why these constants exist:
//   - Centralizes chunk dimension configuration in one place
//   - Makes it easy to change chunk sizes later (e.g., for performance tuning)
//   - Provides a single source of truth for all chunk-related calculations
//   - Used by Chunk, mesh generation, world management, and save/load systems
//
// Why 16x16x16?
//   - 16 is a power of 2, which is efficient for bitwise operations
//   - 16^3 = 4096 blocks per chunk, a manageable size for memory and performance
//   - Matches the standard chunk size used by Minecraft and most voxel engines
//   - Small enough to update quickly, large enough to minimize draw calls
// =============================================================================

#pragma once

/**
 * @brief Width of a chunk in blocks (X axis).
 *
 * The X dimension of the chunk volume. A value of 16 means each chunk
 * spans 16 blocks along the X axis (east-west direction).
 */
constexpr int CHUNK_WIDTH = 16;

/**
 * @brief Height of a chunk in blocks (Y axis).
 *
 * The Y dimension of the chunk volume. A value of 16 means each chunk
 * spans 16 blocks along the Y axis (vertical/up direction).
 */
constexpr int CHUNK_HEIGHT = 16;

/**
 * @brief Depth of a chunk in blocks (Z axis).
 *
 * The Z dimension of the chunk volume. A value of 16 means each chunk
 * spans 16 blocks along the Z axis (north-south direction).
 */
constexpr int CHUNK_DEPTH = 16;

/**
 * @brief Total number of blocks in a single chunk.
 *
 * Computed as CHUNK_WIDTH * CHUNK_HEIGHT * CHUNK_DEPTH = 16^3 = 4096.
 * This is the size of the contiguous block array stored in each Chunk.
 */
constexpr int CHUNK_VOLUME = CHUNK_WIDTH * CHUNK_HEIGHT * CHUNK_DEPTH;
