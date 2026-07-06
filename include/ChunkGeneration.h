// =============================================================================
// ChunkGeneration.h
// =============================================================================
// Purpose: Declares terrain generation functions and debug utilities for
//          the voxel data system.
//
// This file provides:
//   1. generateEmptyChunk()          - Fill a chunk with all Air
//   2. generateSolidChunk()          - Fill a chunk with all Stone
//   3. generateFlatTerrainChunk()    - Create a 3-layer flat terrain (legacy)
//   4. generateProceduralTerrainChunk() - Create noise-based terrain with
//                                         hills, valleys, and flat areas
//   5. countBlocksOfType()           - Count blocks of a specific type
//   6. printChunkStatistics()        - Print detailed chunk analysis to console
//
// Why these functions exist:
//   - Test generation: Provides known-good chunk configurations for testing
//     the voxel system, mesh generation, and rendering pipeline.
//   - Procedural generation: generateProceduralTerrainChunk() uses Perlin
//     noise to create natural-looking terrain with hills, valleys, and
//     flat areas. The terrain is deterministic (same seed = same world).
//   - Debug utilities: Essential for verifying that block data is correct
//     during development. PrintChunkStatistics gives a complete picture of
//     a chunk's contents without needing visual rendering.
//
// Terrain Generation Architecture:
// ================================
//   generateProceduralTerrainChunk() works as follows:
//   1. For each (x, z) column in the chunk, compute the world XZ position
//   2. Sample 2D Perlin noise at (worldX * NOISE_SCALE, worldZ * NOISE_SCALE)
//   3. Compute terrain height: BASE_TERRAIN_HEIGHT + noise * TERRAIN_HEIGHT_VARIATION
//   4. For each y in the column:
//      - y > terrainHeight: Air
//      - y == terrainHeight: Grass
//      - y > terrainHeight - 3: Dirt (top 3 layers below surface)
//      - y <= terrainHeight - 3: Stone
//
// Seamless chunk borders:
//   The noise function is continuous across all coordinates, so terrain
//   at chunk borders naturally matches between adjacent chunks. No special
//   border handling is needed.
// =============================================================================

#pragma once

#include "Chunk.h"
#include "Block.h"
#include "WorldConfig.h"
#include "PerlinNoise.h"

#include <string>
#include <memory>

// =============================================================================
// Global Noise Generator
// =============================================================================

/**
 * @brief Get the global PerlinNoise instance for terrain generation.
 *
 * The noise generator is initialized once with WORLD_SEED and reused
 * for all chunk generation. This ensures deterministic terrain across
 * the entire world.
 *
 * @return const PerlinNoise& Reference to the global noise generator.
 */
const PerlinNoise& getGlobalNoise();

// =============================================================================
// Test Generation Functions
// =============================================================================

/**
 * @brief Generate an empty chunk (all Air blocks).
 *
 * @param chunk Reference to the chunk to fill.
 */
void generateEmptyChunk(Chunk& chunk);

/**
 * @brief Generate a solid chunk (all Stone blocks).
 *
 * @param chunk Reference to the chunk to fill.
 */
void generateSolidChunk(Chunk& chunk);

/**
 * @brief Generate a flat terrain chunk with three layers.
 *
 * y=0: Stone, y=1: Dirt, y=2: Grass, y>2: Air
 *
 * @param chunk Reference to the chunk to fill.
 */
void generateFlatTerrainChunk(Chunk& chunk);

// =============================================================================
// Procedural Terrain Generation
// =============================================================================

/**
 * @brief Generate a procedural terrain chunk using Perlin noise.
 *
 * Creates terrain with hills, valleys, and flat areas using 2D Perlin noise.
 * The terrain is deterministic: same WORLD_SEED always produces the same world.
 * Terrain is seamless across chunk boundaries (no visible seams).
 *
 * Block layers for each column:
 *   - y > terrainHeight: Air
 *   - y == terrainHeight: Grass
 *   - y > terrainHeight - 3: Dirt (3 layers below surface)
 *   - y <= terrainHeight - 3: Stone
 *
 * @param chunk      Reference to the chunk to fill.
 * @param chunkOriginX World X coordinate of the chunk's minimum corner.
 * @param chunkOriginY World Y coordinate of the chunk's minimum corner.
 * @param chunkOriginZ World Z coordinate of the chunk's minimum corner.
 */
void generateProceduralTerrainChunk(Chunk& chunk, int chunkOriginX, int chunkOriginY, int chunkOriginZ);

// =============================================================================
// Debug Utilities
// =============================================================================

/**
 * @brief Count the number of blocks of a specific type in a chunk.
 *
 * @param chunk The chunk to scan.
 * @param type  The block type to count.
 * @return int  The number of blocks of the specified type.
 */
int countBlocksOfType(const Chunk& chunk, BlockType type);

/**
 * @brief Print detailed statistics about a chunk to the console.
 *
 * Outputs dimensions, block type counts, percentages, and memory usage.
 *
 * @param chunk The chunk to analyze.
 * @param label A descriptive label for this chunk.
 */
void printChunkStatistics(const Chunk& chunk, const std::string& label);
