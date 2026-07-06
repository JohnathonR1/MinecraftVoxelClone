// =============================================================================
// ChunkGeneration.cpp
// =============================================================================
// Purpose: Implements terrain generation functions for the voxel world.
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
// Terrain Generation Architecture:
// ================================
//   generateProceduralTerrainChunk() uses 2D Perlin noise to create
//   natural-looking terrain. For each (x, z) column in the chunk:
//   1. Compute the world XZ position from chunk origin + local offset
//   2. Sample 2D Perlin noise at (worldX * NOISE_SCALE, worldZ * NOISE_SCALE)
//   3. Compute terrain height: BASE_TERRAIN_HEIGHT + noise * TERRAIN_HEIGHT_VARIATION
//   4. Fill the column with appropriate block layers
//
//   The noise function is continuous across all coordinates, so terrain
//   at chunk borders naturally matches between adjacent chunks. No special
//   border handling is needed.
// =============================================================================

#include "ChunkGeneration.h"
#include "ChunkConstants.h"

#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstdint>

// =============================================================================
// Global Noise Generator
// =============================================================================

/**
 * @brief Global PerlinNoise instance for terrain generation.
 *
 * Initialized once with WORLD_SEED and reused for all chunk generation.
 * This ensures deterministic terrain across the entire world.
 * The static local variable is initialized on first use (thread-safe in C++11+).
 */
const PerlinNoise& getGlobalNoise()
{
    // Static local variable: initialized once, persists for program lifetime.
    // Initialized with WORLD_SEED for deterministic generation.
    static PerlinNoise noise(WORLD_SEED);
    return noise;
}

// =============================================================================
// Test Generation Functions
// =============================================================================

void generateEmptyChunk(Chunk& chunk)
{
    // Fill the entire chunk with Air blocks
    // This is the default state (Block default constructor creates Air),
    // but we call clear() explicitly for clarity and correctness.
    chunk.clear();
}

void generateSolidChunk(Chunk& chunk)
{
    // Fill the entire chunk with Stone blocks
    chunk.fill(Block(BlockType::Stone));
}

void generateFlatTerrainChunk(Chunk& chunk)
{
    // Generate a simple 3-layer flat terrain:
    //   y=0: Stone
    //   y=1: Dirt
    //   y=2: Grass
    //   y>2: Air (already default)
    //
    // This is the legacy flat terrain generator. It is kept for reference
    // and testing, but new worlds should use generateProceduralTerrainChunk().

    // First, clear the chunk to all Air
    chunk.clear();

    // Fill the bottom 3 layers with terrain blocks
    for (int x = 0; x < CHUNK_WIDTH; ++x)
    {
        for (int z = 0; z < CHUNK_DEPTH; ++z)
        {
            // Layer 0: Stone (bottom)
            chunk.setBlockUnsafe(x, 0, z, Block(BlockType::Stone));

            // Layer 1: Dirt (middle)
            chunk.setBlockUnsafe(x, 1, z, Block(BlockType::Dirt));

            // Layer 2: Grass (top surface)
            chunk.setBlockUnsafe(x, 2, z, Block(BlockType::Grass));
        }
    }
}

// =============================================================================
// Vegetation Instance System
// =============================================================================
// Trees are no longer placed inline during terrain generation. Instead, the
// terrain loop records "vegetation instances" — lightweight records of where
// a tree should go — and a separate function places them afterward.
//
// This separation means:
//   - Terrain generation only decides WHERE vegetation exists
//   - generateTreeAt() decides WHAT the tree looks like
//   - Adding new vegetation types only requires a new placement function
//   - No external systems, no dynamic allocation, no persistence
// =============================================================================

/**
 * @brief Lightweight record of where a tree should be placed.
 *
 * Stored in a fixed-size local array inside generateProceduralTerrainChunk().
 * No heap allocation, no external storage, no serialization.
 */
struct VegetationInstance
{
    int localX;          ///< Local X position of the trunk in the chunk
    int surfaceLocalY;   ///< Local Y of the surface block (trunk base)
    int localZ;          ///< Local Z position of the trunk in the chunk
    uint32_t treeSeed;   ///< Deterministic seed for this tree's properties
};

/**
 * @brief Place a tree at the given local position within a chunk.
 *
 * Called AFTER terrain generation is complete. Operates only on the chunk's
 * block data — no external state needed. All tree properties are derived
 * from the deterministic treeSeed, ensuring identical trees on every load.
 *
 * Two tree types are available, selected deterministically via
 *   treeSeed % 2:
 *
 *   Type 0 — Oak:
 *     Trunk:  4-6 blocks
 *     Leaves: Layered canopy with radii 2, 2, 1
 *
 *   Type 1 — Tall Oak:
 *     Trunk:  6-9 blocks
 *     Leaves: Layered canopy with radii 2, 3, 2 (wider)
 *
 * @param chunk         Reference to the chunk (terrain already placed).
 * @param localX        Local X position of the trunk.
 * @param surfaceLocalY Local Y of the surface block (trunk base).
 * @param localZ        Local Z position of the trunk.
 * @param treeSeed      Deterministic seed for this tree's properties.
 */
static void generateTreeAt(Chunk& chunk, int localX, int surfaceLocalY, int localZ, uint32_t treeSeed)
{
    // =========================================================================
    // Tree Type Selection (deterministic, based on treeSeed only)
    // =========================================================================
    // Two tree types, selected by treeSeed % 2.
    // No randomness, no RNG, no probability tuning.
    // =========================================================================
    uint32_t treeType = treeSeed % 2u;

    // =========================================================================
    // Tree Type 0 — Oak (current baseline behavior)
    // =========================================================================
    if (treeType == 0u)
    {
        // Trunk height: 4-6 blocks (1-3 block variation)
        int trunkHeight = 4 + static_cast<int>(treeSeed % 3u);

        // Check if there's room for trunk + 3 leaf layers
        if (surfaceLocalY + trunkHeight + 3 >= CHUNK_HEIGHT)
            return;

        // Place trunk: vertical column of Wood
        for (int trunkOffset = 1; trunkOffset <= trunkHeight; ++trunkOffset)
        {
            chunk.setBlockUnsafe(localX, surfaceLocalY + trunkOffset, localZ, Block(BlockType::Wood));
        }

        // Place leaves: layered canopy with radii 2, 2, 1
        int trunkTopY = surfaceLocalY + trunkHeight;
        int leafRadii[3] = { 2, 2, 1 };

        for (int layer = 0; layer < 3; ++layer)
        {
            int leafY = trunkTopY + layer;
            int radius = leafRadii[layer];

            for (int dx = -radius; dx <= radius; ++dx)
            {
                for (int dz = -radius; dz <= radius; ++dz)
                {
                    if (std::abs(dx) + std::abs(dz) > radius) continue;

                    int leafX = localX + dx;
                    int leafZ = localZ + dz;

                    if (chunk.getBlockUnsafe(leafX, leafY, leafZ).type == BlockType::Air)
                    {
                        chunk.setBlockUnsafe(leafX, leafY, leafZ, Block(BlockType::Leaves));
                    }
                }
            }
        }

        return;
    }

    // =========================================================================
    // Tree Type 1 — Tall Oak (taller trunk, wider canopy)
    // =========================================================================
    {
        // Trunk height: 6-9 blocks (0-3 block variation)
        int trunkHeight = 6 + static_cast<int>(treeSeed % 4u);

        // Check if there's room for trunk + 3 leaf layers
        if (surfaceLocalY + trunkHeight + 3 >= CHUNK_HEIGHT)
            return;

        // Place trunk: vertical column of Wood
        for (int trunkOffset = 1; trunkOffset <= trunkHeight; ++trunkOffset)
        {
            chunk.setBlockUnsafe(localX, surfaceLocalY + trunkOffset, localZ, Block(BlockType::Wood));
        }

        // Place leaves: layered canopy with radii 2, 3, 2 (wider middle)
        int trunkTopY = surfaceLocalY + trunkHeight;
        int leafRadii[3] = { 2, 3, 2 };

        for (int layer = 0; layer < 3; ++layer)
        {
            int leafY = trunkTopY + layer;
            int radius = leafRadii[layer];

            for (int dx = -radius; dx <= radius; ++dx)
            {
                for (int dz = -radius; dz <= radius; ++dz)
                {
                    if (std::abs(dx) + std::abs(dz) > radius) continue;

                    int leafX = localX + dx;
                    int leafZ = localZ + dz;

                    if (chunk.getBlockUnsafe(leafX, leafY, leafZ).type == BlockType::Air)
                    {
                        chunk.setBlockUnsafe(leafX, leafY, leafZ, Block(BlockType::Leaves));
                    }
                }
            }
        }
    }
}

// =============================================================================
// Procedural Terrain Generation
// =============================================================================

void generateProceduralTerrainChunk(Chunk& chunk, int chunkOriginX, int chunkOriginY, int chunkOriginZ)
{
    int cx = chunkOriginX / CHUNK_WIDTH;
    int cz = chunkOriginZ / CHUNK_DEPTH;

    // Get the global noise generator (initialized once with WORLD_SEED)
    const PerlinNoise& noise = getGlobalNoise();

    // First, clear the chunk to all Air
    chunk.clear();

    // =========================================================================
    // World Depth Limit Check
    // =========================================================================
    // If this chunk is entirely below MIN_WORLD_Y or entirely above MAX_WORLD_Y,
    // generate only Air blocks. This prevents the world from extending infinitely
    // downward with solid stone or infinitely upward.
    //
    // The chunk spans world Y from chunkOriginY to chunkOriginY + CHUNK_HEIGHT - 1.
    // If the entire range is outside [MIN_WORLD_Y, MAX_WORLD_Y], skip generation.
    int chunkMinY = chunkOriginY;
    int chunkMaxY = chunkOriginY + CHUNK_HEIGHT - 1;

    if (chunkMaxY < MIN_WORLD_Y || chunkMinY > MAX_WORLD_Y)
    {
        // Chunk is entirely outside the world depth limits — all Air
        return;
    }

    // =========================================================================
    // Vegetation Instance Recording
    // =========================================================================
    // Local array to record where trees should be placed. Terrain generation
    // only decides WHERE trees go; actual tree construction happens in a
    // separate pass after terrain is complete.
    //
    // Max instances: CHUNK_WIDTH * CHUNK_DEPTH = 256 (stack allocation, ~4 KB)
    VegetationInstance instances[CHUNK_WIDTH * CHUNK_DEPTH];
    int instanceCount = 0;

    // Lightweight local occupancy grid to enforce minimum tree spacing
    // within a single chunk. No external systems or data structures needed.
    bool treeOccupied[CHUNK_WIDTH][CHUNK_DEPTH] = {};

    // Iterate over every (x, z) column in the chunk
    for (int localX = 0; localX < CHUNK_WIDTH; ++localX)
    {
        for (int localZ = 0; localZ < CHUNK_DEPTH; ++localZ)
        {
            // Compute the world XZ position for this column
            // chunkOriginX/Z is the minimum corner of the chunk in world space
            int worldX = chunkOriginX + localX;
            int worldZ = chunkOriginZ + localZ;

            // Sample 2D Perlin noise at this world position
            // Multiply by NOISE_SCALE to control feature frequency
            // The noise function returns values in the range [-1, 1]
            float noiseValue = noise.noise(
                static_cast<float>(worldX) * NOISE_SCALE,
                static_cast<float>(worldZ) * NOISE_SCALE
            );

            // Compute the terrain height for this column
            //   BASE_TERRAIN_HEIGHT: The "sea level" around which height varies
            //   noiseValue * TERRAIN_HEIGHT_VARIATION: The height deviation
            //
            // We round to the nearest integer for block-level precision.
            // The result is the WORLD Y coordinate of the topmost solid block (Grass).
            float terrainHeightFloat = static_cast<float>(BASE_TERRAIN_HEIGHT) +
                                       noiseValue * static_cast<float>(TERRAIN_HEIGHT_VARIATION);
            int terrainHeight = static_cast<int>(std::round(terrainHeightFloat));

            // Fill the column using WORLD Y coordinates.
            // The chunk spans world Y from chunkOriginY to chunkOriginY + CHUNK_HEIGHT - 1.
            // For each local Y in the chunk, the world Y is chunkOriginY + localY.
            // We compare the world Y against the heightmap to determine the block type.
            for (int localY = 0; localY < CHUNK_HEIGHT; ++localY)
            {
                int worldY = chunkOriginY + localY;

                // Clamp: only generate solid blocks within [MIN_WORLD_Y, MAX_WORLD_Y]
                if (worldY < MIN_WORLD_Y || worldY > MAX_WORLD_Y)
                {
                    // Outside world limits — Air (already default from clear())
                    continue;
                }

                if (worldY > terrainHeight)
                {
                    // Above terrain height: Air (already default from clear())
                    continue;
                }
                else if (worldY == terrainHeight)
                {
                    // Top layer: Grass block
                    chunk.setBlockUnsafe(localX, localY, localZ, Block(BlockType::Grass));

                    // =========================================================
                    // Tree Spawn Decision (DEBUG CLEAN VERSION)
                    // =========================================================

                    bool spawnTree = true;

                    // Deterministic hash
                    uint32_t hash = static_cast<uint32_t>(WORLD_SEED);
                    hash ^= static_cast<uint32_t>(cx) * 374761393u;
                    hash ^= static_cast<uint32_t>(cz) * 668265263u;
                    hash ^= static_cast<uint32_t>(localX) * 374761393u;
                    hash ^= static_cast<uint32_t>(localZ) * 668265263u;
                    hash = hash * 374761393u + 668265263u;

                    // Spawn check
                    uint32_t spawnValue = hash % 1000u;
                    if (spawnValue >= 15u)
                        spawnTree = false;

                    // spacing check
                    if (spawnTree)
                    {
                        for (int dx = -2; dx <= 2; ++dx)
                        {
                            for (int dz = -2; dz <= 2; ++dz)
                            {
                                int nx = localX + dx;
                                int nz = localZ + dz;

                                if (nx < 0 || nz < 0 || nx >= CHUNK_WIDTH || nz >= CHUNK_DEPTH)
                                    continue;

                                if (treeOccupied[nx][nz])
                                {
                                    spawnTree = false;
                                    break;
                                }
                            }
                            if (!spawnTree) break;
                        }
                    }

                    // boundary check
                    if (spawnTree)
                    {
                        if (localX < 3 || localX > CHUNK_WIDTH - 4) spawnTree = false;
                        if (localZ < 3 || localZ > CHUNK_DEPTH - 4) spawnTree = false;
                    }

                    // FINAL DECISION
                    if (!spawnTree)
                    {
                        continue;
                    }

                    // ACCEPTED TREE

                    uint32_t treeSeed = hash;

                    // record instance
                    instances[instanceCount++] = {
                        localX,
                        localY,
                        localZ,
                        treeSeed
                    };

                    // mark occupancy
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        for (int dz = -1; dz <= 1; ++dz)
                        {
                            int nx = localX + dx;
                            int nz = localZ + dz;

                            if (nx >= 0 && nx < CHUNK_WIDTH &&
                                nz >= 0 && nz < CHUNK_DEPTH)
                            {
                                treeOccupied[nx][nz] = true;
                            }
                        }
                    }
                }
                else if (worldY > terrainHeight - 3)
                {
                    // Next 3 layers below surface: Dirt
                    chunk.setBlockUnsafe(localX, localY, localZ, Block(BlockType::Dirt));
                }
                else
                {
                    // Everything below: Stone
                    chunk.setBlockUnsafe(localX, localY, localZ, Block(BlockType::Stone));
                }
            }
        }
    }

    // =========================================================================
    // Post-Terrain Vegetation Placement
    // =========================================================================
    // After all terrain blocks are placed, iterate over recorded vegetation
    // instances and construct trees. This separates the decision of WHERE
    // trees go from WHAT they look like.
    //
    // generateTreeAt() handles all tree construction (trunk + leaves) using
    // only the chunk's block data and the deterministic tree seed.
    // =========================================================================
    for (int i = 0; i < instanceCount; ++i)
    {
        const VegetationInstance& inst = instances[i];
        generateTreeAt(chunk, inst.localX, inst.surfaceLocalY, inst.localZ, inst.treeSeed);
    }
}

// =============================================================================
// Debug Utilities
// =============================================================================

int countBlocksOfType(const Chunk& chunk, BlockType type)
{
    int count = 0;

    // Iterate over all blocks in the chunk and count matches
    for (int y = 0; y < CHUNK_HEIGHT; ++y)
    {
        for (int z = 0; z < CHUNK_DEPTH; ++z)
        {
            for (int x = 0; x < CHUNK_WIDTH; ++x)
            {
                if (chunk.getBlockUnsafe(x, y, z).type == type)
                {
                    ++count;
                }
            }
        }
    }

    return count;
}

void printChunkStatistics(const Chunk& chunk, const std::string& label)
{
    // Count each block type in the chunk
    int airCount   = countBlocksOfType(chunk, BlockType::Air);
    int grassCount = countBlocksOfType(chunk, BlockType::Grass);
    int dirtCount  = countBlocksOfType(chunk, BlockType::Dirt);
    int stoneCount = countBlocksOfType(chunk, BlockType::Stone);

    // Calculate percentages
    float total = static_cast<float>(CHUNK_VOLUME);
    float airPct   = (static_cast<float>(airCount)   / total) * 100.0f;
    float grassPct = (static_cast<float>(grassCount) / total) * 100.0f;
    float dirtPct  = (static_cast<float>(dirtCount)  / total) * 100.0f;
    float stonePct = (static_cast<float>(stoneCount) / total) * 100.0f;

    // Print the statistics
    std::cout << "========================================" << std::endl;
    std::cout << "  Chunk Statistics: " << label << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "  Dimensions: " << CHUNK_WIDTH << "x" << CHUNK_HEIGHT << "x" << CHUNK_DEPTH
              << " (" << CHUNK_VOLUME << " blocks)" << std::endl;
    std::cout << "  Air:   " << airCount   << " (" << airPct   << "%)" << std::endl;
    std::cout << "  Grass: " << grassCount << " (" << grassPct << "%)" << std::endl;
    std::cout << "  Dirt:  " << dirtCount  << " (" << dirtPct  << "%)" << std::endl;
    std::cout << "  Stone: " << stoneCount << " (" << stonePct << "%)" << std::endl;
    std::cout << "  Memory: " << (CHUNK_VOLUME * sizeof(Block)) << " bytes" << std::endl;
    std::cout << "========================================" << std::endl;
}
