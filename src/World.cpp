// =============================================================================
// World.cpp
// =============================================================================
// Implementation of the World class.
//
// This file handles:
//   - Chunk creation and storage in the hash map
//   - Mesh generation with neighbor-aware face culling
//   - Rendering of all loaded chunk meshes
//   - Dynamic chunk streaming (load/unload based on player position)
//   - World save/load with folder structure (saves/WorldName/)
//   - Debug statistics output
//
// Neighbor-Aware Face Culling:
// ============================
// When building a mesh for a chunk, the World creates a neighbor lookup
// function that can query blocks in adjacent chunks. This function is
// passed to GreedyMeshBuilder::buildMesh(), which uses it to determine
// if faces at chunk borders should be rendered or culled.
//
// The neighbor lookup works as follows:
//   1. GreedyMeshBuilder encounters a block at a chunk border
//   2. It calls the neighbor lookup with the world coordinates of the
//      adjacent block
//   3. The lookup converts world coordinates to chunk position + local
//      coordinates
//   4. If the adjacent chunk exists and has a solid block there, the
//      face is culled (not rendered)
//   5. If the adjacent chunk doesn't exist or the block is Air, the
//      face is rendered
//
// This ensures there are no visible seams between chunks.
//
// Chunk Streaming:
// ================
// The World supports dynamic chunk streaming via updateStreaming().
// Each frame, this method:
//   1. Calculates which chunks should be loaded based on the player's
//      current chunk position and the render distance setting.
//   2. Creates any missing chunks (generates terrain, builds mesh, uploads).
//   3. Removes chunks that are outside the render distance radius.
//
// The render distance is configurable via setRenderDistance() and is
// NOT hardcoded in the update loop. This allows it to be changed at
// runtime (e.g., from a settings menu).
// =============================================================================

#include "World.h"
#include "GreedyMeshBuilder.h"
#include "ChunkGeneration.h"
#include "ChunkSerializer.h"
#include "WorldManager.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <chrono>   // PROFILING: high_resolution_clock for block placement timing

// =============================================================================
// Constructor / Destructor
// =============================================================================

World::World(const std::string& worldName, int worldSeed)
    : m_worldName(worldName)
    , m_worldSeed(worldSeed)
    , m_terrainNoise(worldSeed)
    , m_renderDistanceChunks(3)  // Default: 7x7 chunk area
{
    std::cout << "[World] Created. Name: \"" << m_worldName
              << "\", Seed: " << m_worldSeed
              << ", Render distance: " << m_renderDistanceChunks << " chunks." << std::endl;

    // Check if this world already exists on disk
    if (ChunkSerializer::worldExists(m_worldName))
    {
        std::cout << "[WORLD] Loaded world: " << m_worldName << std::endl;
    }
    else
    {
        std::cout << "[WORLD] Created new world" << std::endl;
    }
}

World::~World()
{
    // =========================================================================
    // Save all dirty chunks before shutdown
    // =========================================================================
    // This ensures no modifications are lost when the game exits.
    // We save BEFORE clearing meshes/chunks so the chunk data is still
    // available for serialization.
    saveAllDirtyChunks();

    // Save world metadata
    saveWorldMeta();

    // ChunkMesh objects own OpenGL resources (VAO, VBO, EBO).
    // They are destroyed automatically when the unordered_map is cleared,
    // which calls each ChunkMesh destructor.
    m_meshes.clear();
    m_chunks.clear();

    std::cout << "[World] Destroyed. All chunks and meshes freed." << std::endl;
}

// =============================================================================
// Move Semantics
// =============================================================================

World::World(World&& other) noexcept
    : m_worldName(std::move(other.m_worldName))
    , m_worldSeed(other.m_worldSeed)
    , m_terrainNoise(std::move(other.m_terrainNoise))
    , m_chunks(std::move(other.m_chunks))
    , m_meshes(std::move(other.m_meshes))
    , m_renderDistanceChunks(other.m_renderDistanceChunks)
{
}

World& World::operator=(World&& other) noexcept
{
    if (this != &other)
    {
        m_worldName = std::move(other.m_worldName);
        m_worldSeed = other.m_worldSeed;
        m_terrainNoise = std::move(other.m_terrainNoise);
        m_chunks = std::move(other.m_chunks);
        m_meshes = std::move(other.m_meshes);
        m_renderDistanceChunks = other.m_renderDistanceChunks;
    }
    return *this;
}

// =============================================================================
// Chunk Management
// =============================================================================

Chunk& World::addChunk(int cx, int cy, int cz)
{
    ChunkPosition pos(cx, cy, cz);

    // Create a new chunk and generate procedural terrain in it
    Chunk chunk;

    // Calculate the world-space origin of this chunk
    int chunkOriginX = cx * CHUNK_WIDTH;
    int chunkOriginY = cy * CHUNK_HEIGHT;
    int chunkOriginZ = cz * CHUNK_DEPTH;

    // Generate procedural terrain using Perlin noise
    // The noise function is continuous across all coordinates, so terrain
    // at chunk borders naturally matches between adjacent chunks.
    // chunkOriginY is used to correctly place blocks in world Y space,
    // preventing terrain from repeating in every vertical chunk layer.
    generateProceduralTerrainChunk(chunk, chunkOriginX, chunkOriginY, chunkOriginZ,
                                   m_terrainNoise, m_worldSeed);

    // Insert or replace the chunk in the map
    auto result = m_chunks.insert_or_assign(pos, std::move(chunk));

    return result.first->second;

}

Chunk* World::getOrCreateChunk(int cx, int cy, int cz)
{
    ChunkPosition pos(cx, cy, cz);

    // Check if the chunk already exists
    auto it = m_chunks.find(pos);
    if (it != m_chunks.end())
    {
        return &it->second;
    }

    // Chunk doesn't exist — create it
    Chunk chunk;

    // Calculate the world-space origin of this chunk
    int chunkOriginX = cx * CHUNK_WIDTH;
    int chunkOriginY = cy * CHUNK_HEIGHT;
    int chunkOriginZ = cz * CHUNK_DEPTH;

    // =========================================================================
    // Check for saved chunk data on disk
    // =========================================================================
    // If a save file exists for this chunk, load it instead of generating
    // new terrain. This preserves any modifications the player made during
    // previous sessions.
    //
    // If no save file exists, generate procedural terrain as before.
    bool loadedFromDisk = ChunkSerializer::loadChunk(m_worldName, cx, cy, cz, chunk);

    if (!loadedFromDisk)
    {
        // No save file exists — generate procedural terrain
        generateProceduralTerrainChunk(chunk, chunkOriginX, chunkOriginY, chunkOriginZ,
                                       m_terrainNoise, m_worldSeed);
    }

    // Insert the new chunk into the map
    auto result = m_chunks.insert_or_assign(pos, std::move(chunk));

    // Build the mesh for this new chunk
    buildMesh(cx, cy, cz);

    return &result.first->second;

}

void World::removeChunk(int cx, int cy, int cz)
{
    ChunkPosition pos(cx, cy, cz);

    // =========================================================================
    // Save dirty chunks before unloading
    // =========================================================================
    // If the chunk has been modified (dirty flag set), save it to disk
    // before removing it from memory. This ensures no modifications are
    // lost when chunks are unloaded by the streaming system.
    saveChunk(cx, cy, cz);

    // Remove the mesh first (frees GPU resources: VAO, VBO, EBO)
    auto meshIt = m_meshes.find(pos);
    if (meshIt != m_meshes.end())
    {
        // ChunkMesh destructor will call destroyBuffers() to free GPU resources
        m_meshes.erase(meshIt);
    }

    // Remove the chunk data (frees CPU memory)
    auto chunkIt = m_chunks.find(pos);
    if (chunkIt != m_chunks.end())
    {
        m_chunks.erase(chunkIt);
    }

}

bool World::isChunkLoaded(int cx, int cy, int cz) const
{
    ChunkPosition pos(cx, cy, cz);
    return m_chunks.find(pos) != m_chunks.end();
}

const Chunk* World::getChunk(int cx, int cy, int cz) const
{
    ChunkPosition pos(cx, cy, cz);
    auto it = m_chunks.find(pos);
    if (it != m_chunks.end())
    {
        return &it->second;
    }
    return nullptr;
}

Chunk* World::getChunkMutable(int cx, int cy, int cz)
{
    ChunkPosition pos(cx, cy, cz);
    auto it = m_chunks.find(pos);
    if (it != m_chunks.end())
    {
        return &it->second;
    }
    return nullptr;
}

size_t World::getTotalBlockCount() const
{
    return m_chunks.size() * CHUNK_VOLUME;
}

// =============================================================================
// Chunk Streaming
// =============================================================================

void World::updateStreaming(int playerChunkX, int playerChunkY, int playerChunkZ)
{
    // =========================================================================
    // Phase 1: Load chunks within render distance
    // =========================================================================
    // Iterate over all chunk positions within the render distance square
    // centered on the player. For any chunk that doesn't exist yet, create it.
    //
    // Performance note: This iterates over (2*R+1)^2 positions, which for
    // R=3 is 49 positions — a trivial number. We do NOT iterate over all
    // loaded chunks; we only check positions that SHOULD be loaded.
    //
    // The render distance is read from m_renderDistanceChunks, which is a
    // configurable member variable (NOT hardcoded in this loop).

    int rd = m_renderDistanceChunks;

    // Load chunks in a 3D volume centered on the player.
    // We load all Y levels from playerChunkY - 1 to playerChunkY + 1
    // to ensure neighbor chunks exist for proper face culling at chunk
    // Y boundaries. Without this, +Y faces at the top of the loaded
    // layer and -Y faces at the bottom would always be visible because
    // the adjacent chunk doesn't exist.
    for (int cz = playerChunkZ - rd; cz <= playerChunkZ + rd; ++cz)
    {
        for (int cx = playerChunkX - rd; cx <= playerChunkX + rd; ++cx)
        {
            // Load the player's Y level and one level above/below
            // for proper vertical face culling
            for (int cy = playerChunkY - 1; cy <= playerChunkY + 1; ++cy)
            {
                if (!isChunkLoaded(cx, cy, cz))
                {
                    getOrCreateChunk(cx, cy, cz);
                }
            }
        }
    }

    // =========================================================================
    // Phase 2: Unload chunks outside render distance
    // =========================================================================
    // Iterate over all currently loaded chunks and remove any that are
    // outside the render distance radius. We collect positions to remove
    // first, then remove them, to avoid modifying the map during iteration.
    //
    // Performance note: This iterates over all loaded chunks, which is
    // necessary to find chunks that need unloading. For a render distance
    // of 3, this is at most ~49 chunks — still trivial.

    std::vector<ChunkPosition> chunksToRemove;

    for (const auto& [pos, chunk] : m_chunks)
    {
        // Calculate distance from player in chunk coordinates
        int dx = pos.cx - playerChunkX;
        int dy = pos.cy - playerChunkY;
        int dz = pos.cz - playerChunkZ;

        // Use Chebyshev distance (square area) for simplicity
        // A chunk is outside the render distance if |dx| > rd or |dz| > rd
        // or if the Y difference is more than 1 (we only load cy-1 to cy+1)
        if (std::abs(dx) > rd || std::abs(dz) > rd || std::abs(dy) > 1)
        {
            chunksToRemove.push_back(pos);
        }
    }

    // Remove all chunks that are outside the render distance
    for (const auto& pos : chunksToRemove)
    {
        removeChunk(pos.cx, pos.cy, pos.cz);
    }

    // =========================================================================
    // Phase 3: Debug Logging
    // =========================================================================
    // Log streaming statistics to verify correct square-shaped loading.
    //
    // Expected behavior:
    //   For render distance = N, the loaded area should be a square of
    //   (2*N+1)^2 chunks centered on the player's chunk position.
    //
    //   Example: N=3 → 7×7 = 49 chunks
    //
    // This logs:
    //   - Player chunk position (x, z)
    //   - Current render distance
    //   - Expected chunk count for a full square
    //   - Actual loaded chunk count (only when it changes)

}

// =============================================================================
// Block Editing API
// =============================================================================

// PROFILING: Global profiling variables (non-static, external linkage).
// These are set to true at the start of setBlock() and checked by buildMesh(),
// rebuildNeighborMeshes(), saveChunk(), and ChunkMesh::upload() (via extern
// declarations) so they can accumulate timing data. The results are printed
// at the end of setBlock().
bool g_profilingActive = false;
double g_profSetBlock    = 0.0;  // Time for setBlock (excluding mesh rebuilds)
double g_profMeshBuild   = 0.0;  // Time for mesh building (greedy mesher)
double g_profMeshUpload  = 0.0;  // Time for mesh upload (VAO/VBO/EBO)
double g_profNeighbor    = 0.0;  // Time for neighbor chunk rebuilds
double g_profSaveChunk   = 0.0;  // Time for chunk save to disk


void World::setBlock(int worldX, int worldY, int worldZ, BlockType type)
{
    // PROFILING: Begin profiling block edit operation
    g_profilingActive = true;
    g_profSetBlock = g_profMeshBuild = g_profMeshUpload = g_profNeighbor = g_profSaveChunk = 0.0;

    // PROFILING: Start timer for the setBlock operation itself (chunk lookup + block write)
    auto profStart = std::chrono::high_resolution_clock::now();

    // Convert world coordinates to chunk position
    int cx = ChunkPosition::worldToChunkX(worldX);
    int cy = ChunkPosition::worldToChunkY(worldY);
    int cz = ChunkPosition::worldToChunkZ(worldZ);

    // Get the chunk (mutable access)
    Chunk* chunk = getChunkMutable(cx, cy, cz);
    if (chunk == nullptr)
    {
        // Chunk doesn't exist - silently ignore
        g_profilingActive = false;
        return;
    }

    // Convert world coordinates to local chunk coordinates
    int localX = ChunkPosition::worldToLocalX(worldX);
    int localY = ChunkPosition::worldToLocalY(worldY);
    int localZ = ChunkPosition::worldToLocalZ(worldZ);

    // Set the block
    chunk->setBlockUnsafe(localX, localY, localZ, Block(type));

    // =========================================================================
    // Mark chunk as dirty (needs saving to disk)
    // =========================================================================
    // Any modification to a chunk's blocks means the chunk data on disk is
    // now stale. The dirty flag ensures the chunk will be saved:
    //   1. When the chunk is unloaded by the streaming system
    //   2. When the game shuts down
    chunk->markDirty();

    // PROFILING: Record setBlock time (chunk lookup + block write)
    auto profEnd = std::chrono::high_resolution_clock::now();
    g_profSetBlock = std::chrono::duration<double, std::milli>(profEnd - profStart).count();

    // =========================================================================

    // Neighbor-Aware Mesh Rebuild
    // =========================================================================
    // After modifying a block, we MUST rebuild the mesh for the affected chunk.
    // Additionally, if the block lies on a chunk boundary, the adjacent chunk's
    // mesh may have culled or exposed faces based on the OLD block state, so
    // we must rebuild that specific neighbor too.
    //
    // For example, if we break a block at localX == 0 (the -X face of the chunk),
    // the chunk at (cx-1, cy, cz) may have a face that was culled against this
    // block and now needs to be visible (or vice versa).
    //
    // If the block is in the interior of the chunk (not touching any boundary),
    // no neighbor rebuilds are needed — only the containing chunk's mesh changes.

    // PROFILING: Start timer for neighbor rebuilds (includes the main chunk + any neighbors)
    auto profNeighborStart = std::chrono::high_resolution_clock::now();

    // Rebuild the affected chunk's mesh
    buildMesh(cx, cy, cz);

    // Only rebuild neighbors whose boundary face is touched by this block.
    // A block at localX == 0 touches the -X neighbor, localX == CHUNK_WIDTH-1
    // touches the +X neighbor, and similarly for Y and Z.
    if (localX == 0)
    {
        // Block touches the -X face — rebuild neighbor at (cx-1, cy, cz)
        if (isChunkLoaded(cx - 1, cy, cz))
            buildMesh(cx - 1, cy, cz);
    }
    else if (localX == CHUNK_WIDTH - 1)
    {
        // Block touches the +X face — rebuild neighbor at (cx+1, cy, cz)
        if (isChunkLoaded(cx + 1, cy, cz))
            buildMesh(cx + 1, cy, cz);
    }

    if (localY == 0)
    {
        // Block touches the -Y face — rebuild neighbor at (cx, cy-1, cz)
        if (isChunkLoaded(cx, cy - 1, cz))
            buildMesh(cx, cy - 1, cz);
    }
    else if (localY == CHUNK_HEIGHT - 1)
    {
        // Block touches the +Y face — rebuild neighbor at (cx, cy+1, cz)
        if (isChunkLoaded(cx, cy + 1, cz))
            buildMesh(cx, cy + 1, cz);
    }

    if (localZ == 0)
    {
        // Block touches the -Z face — rebuild neighbor at (cx, cy, cz-1)
        if (isChunkLoaded(cx, cy, cz - 1))
            buildMesh(cx, cy, cz - 1);
    }
    else if (localZ == CHUNK_DEPTH - 1)
    {
        // Block touches the +Z face — rebuild neighbor at (cx, cy, cz+1)
        if (isChunkLoaded(cx, cy, cz + 1))
            buildMesh(cx, cy, cz + 1);
    }

    // PROFILING: Record neighbor rebuild time (all mesh builds combined)
    auto profNeighborEnd = std::chrono::high_resolution_clock::now();
    g_profNeighbor = std::chrono::duration<double, std::milli>(profNeighborEnd - profNeighborStart).count();

    // PROFILING: Deactivate profiling
    g_profilingActive = false;
}


BlockType World::getBlockTypeAt(int worldX, int worldY, int worldZ) const
{
    // Convert world coordinates to chunk position
    int cx = ChunkPosition::worldToChunkX(worldX);
    int cy = ChunkPosition::worldToChunkY(worldY);
    int cz = ChunkPosition::worldToChunkZ(worldZ);

    // Look up the chunk
    const Chunk* chunk = getChunk(cx, cy, cz);
    if (chunk == nullptr)
    {
        // Chunk doesn't exist - treat as Air
        return BlockType::Air;
    }

    // Convert world coordinates to local chunk coordinates
    int localX = ChunkPosition::worldToLocalX(worldX);
    int localY = ChunkPosition::worldToLocalY(worldY);
    int localZ = ChunkPosition::worldToLocalZ(worldZ);

    // Return the block type
    return chunk->getBlockUnsafe(localX, localY, localZ).type;
}

// =============================================================================
// Mesh Management
// =============================================================================

void World::buildMesh(int cx, int cy, int cz)
{
    // PROFILING: Start timer for mesh building (greedy mesher)
    auto profBuildStart = std::chrono::high_resolution_clock::now();

    ChunkPosition pos(cx, cy, cz);

    // Find the chunk data
    auto chunkIt = m_chunks.find(pos);
    if (chunkIt == m_chunks.end())
    {
        std::cerr << "[World] Cannot build mesh: chunk at ("
                  << cx << ", " << cy << ", " << cz << ") not found!" << std::endl;
        return;
    }

    const Chunk& chunk = chunkIt->second;

    // Calculate the world-space origin of this chunk
    int chunkOriginX = cx * CHUNK_WIDTH;
    int chunkOriginY = cy * CHUNK_HEIGHT;
    int chunkOriginZ = cz * CHUNK_DEPTH;

    // Create a neighbor lookup function for this chunk
    NeighborBlockLookup neighborLookup = createNeighborLookup(cx, cy, cz);

    // Build the mesh using greedy meshing with neighbor awareness
    ChunkMesh mesh = GreedyMeshBuilder::buildMesh(
        chunk,
        chunkOriginX, chunkOriginY, chunkOriginZ,
        neighborLookup
    );

    // PROFILING: Record mesh build time
    auto profBuildEnd = std::chrono::high_resolution_clock::now();
    if (g_profilingActive)
    {
        double buildTime = std::chrono::duration<double, std::milli>(profBuildEnd - profBuildStart).count();
        g_profMeshBuild += buildTime;
    }

    // Upload the mesh to the GPU
    mesh.upload();

    // Store the mesh (replaces any existing mesh at this position)
    m_meshes[pos] = std::move(mesh);

}


void World::rebuildNeighborMeshes(int cx, int cy, int cz)
{
    // PROFILING: Start timer for neighbor rebuilds
    auto profNeighborStart = std::chrono::high_resolution_clock::now();

    // Define the 6 cardinal directions for neighbor chunks
    // Each pair is (dx, dy, dz) offset from the given chunk position
    constexpr int NEIGHBOR_OFFSETS[6][3] = {
        { 1,  0,  0},  // +X
        {-1,  0,  0},  // -X
        { 0,  1,  0},  // +Y
        { 0, -1,  0},  // -Y
        { 0,  0,  1},  // +Z
        { 0,  0, -1}   // -Z
    };

    for (int i = 0; i < 6; ++i)
    {
        int nx = cx + NEIGHBOR_OFFSETS[i][0];
        int ny = cy + NEIGHBOR_OFFSETS[i][1];
        int nz = cz + NEIGHBOR_OFFSETS[i][2];

        // Only rebuild if the neighbor chunk is currently loaded
        if (isChunkLoaded(nx, ny, nz))
        {
            buildMesh(nx, ny, nz);
        }

    }

    // PROFILING: Record neighbor rebuild time
    auto profNeighborEnd = std::chrono::high_resolution_clock::now();
    if (g_profilingActive)
    {
        g_profNeighbor += std::chrono::duration<double, std::milli>(profNeighborEnd - profNeighborStart).count();
    }
}


void World::buildAllMeshes()
{
    // Build meshes for all chunks
    for (const auto& [pos, chunk] : m_chunks)
    {
        buildMesh(pos.cx, pos.cy, pos.cz);
    }
}


const ChunkMesh* World::getChunkMesh(int cx, int cy, int cz) const
{
    ChunkPosition pos(cx, cy, cz);
    auto it = m_meshes.find(pos);
    if (it != m_meshes.end() && it->second.isValid())
    {
        return &it->second;
    }
    return nullptr;
}

// =============================================================================
// Neighbor Lookup
// =============================================================================

NeighborBlockLookup World::createNeighborLookup(int /*cx*/, int /*cy*/, int /*cz*/) const
{
    // The parameters (cx, cy, cz) identify which chunk is being built.
    // They are currently unused because the lambda captures 'this' and
    // uses isBlockSolidAt() which handles coordinate conversion internally.
    // They are kept in the signature for future use (e.g., caching).
    return [this](int worldX, int worldY, int worldZ) -> bool {
        return this->isBlockSolidAt(worldX, worldY, worldZ);
    };
}

bool World::isBlockSolidAt(int worldX, int worldY, int worldZ) const
{
    // Convert world coordinates to chunk position
    int cx = ChunkPosition::worldToChunkX(worldX);
    int cy = ChunkPosition::worldToChunkY(worldY);
    int cz = ChunkPosition::worldToChunkZ(worldZ);

    // Look up the chunk
    const Chunk* chunk = getChunk(cx, cy, cz);
    if (chunk == nullptr)
    {
        // Chunk doesn't exist - treat as Air (not solid)
        return false;
    }

    // Convert world coordinates to local chunk coordinates
    int localX = ChunkPosition::worldToLocalX(worldX);
    int localY = ChunkPosition::worldToLocalY(worldY);
    int localZ = ChunkPosition::worldToLocalZ(worldZ);

    // Check if the block is solid
    const Block& block = chunk->getBlockUnsafe(localX, localY, localZ);
    return block.isSolid();
}

int World::getHighestSolidBlockAt(int worldX, int worldZ) const
{
    // Scan downward from MAX_WORLD_Y to MIN_WORLD_Y.
    // Return the TOP SURFACE Y of the highest solid block found.
    // A block at index Y occupies [Y, Y+1] in world space, so its
    // top surface is at Y+1. This is the walkable surface height.
    // If no solid block exists, return MIN_WORLD_Y - 1 (sentinel).
    for (int worldY = MAX_WORLD_Y; worldY >= MIN_WORLD_Y; --worldY)
    {
        if (isBlockSolidAt(worldX, worldY, worldZ))
        {
            return worldY + 1;  // Top surface of the block
        }
    }
    return MIN_WORLD_Y - 1;
}

// =============================================================================
// Save/Load System
// =============================================================================

void World::saveChunk(int cx, int cy, int cz)
{
    // PROFILING: Start timer for chunk save
    auto profSaveStart = std::chrono::high_resolution_clock::now();

    ChunkPosition pos(cx, cy, cz);

    // Find the chunk data
    auto chunkIt = m_chunks.find(pos);
    if (chunkIt == m_chunks.end())
    {
        // Chunk doesn't exist — nothing to save
        return;
    }

    Chunk& chunk = chunkIt->second;

    // Only save if the chunk is dirty (has been modified since last save)
    if (!chunk.isDirty())
    {
        return;
    }

    // Save the chunk to disk using the world name for directory structure
    if (ChunkSerializer::saveChunk(m_worldName, cx, cy, cz, chunk))
    {
        // Clear the dirty flag after successful save
        chunk.clearDirty();
    }

    // PROFILING: Record save time
    auto profSaveEnd = std::chrono::high_resolution_clock::now();
    if (g_profilingActive)
    {
        g_profSaveChunk += std::chrono::duration<double, std::milli>(profSaveEnd - profSaveStart).count();
    }
}


void World::saveAllDirtyChunks()
{
    int dirtyCount = 0;

    // Iterate over all loaded chunks and save any that are dirty
    for (auto& [pos, chunk] : m_chunks)
    {
        if (chunk.isDirty())
        {
            if (ChunkSerializer::saveChunk(m_worldName, pos.cx, pos.cy, pos.cz, chunk))
            {
                chunk.clearDirty();
                dirtyCount++;
            }
        }
    }

    if (dirtyCount > 0)
    {
        std::cout << "[SAVE] Saved " << dirtyCount << " dirty chunk(s) to disk." << std::endl;
    }
}

void World::saveWorldMeta()
{
    // Save world metadata using WorldManager (version, seed, timestamps, name)
    // Load existing metadata first to preserve creation time
    WorldInfo info;
    if (WorldManager::loadWorldMetadata(m_worldName, info))
    {
        // World exists — update last played time, preserve creation time
        WorldManager::saveWorldMetadata(m_worldName, m_worldSeed, info.creationTime);
    }
    else
    {
        // New world — create fresh metadata
        WorldManager::saveWorldMetadata(m_worldName, m_worldSeed, 0);
    }
}

// =============================================================================
// Debug
// =============================================================================

void World::printStatistics() const
{
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "  World Statistics" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "  World name:       " << m_worldName << std::endl;
    std::cout << "  Chunks loaded:     " << m_chunks.size() << std::endl;
    std::cout << "  Render distance:   " << m_renderDistanceChunks << " chunks" << std::endl;
    std::cout << "  Total blocks:      " << getTotalBlockCount() << std::endl;

    // Count total quads, vertices, and triangles across all meshes
    size_t totalQuads = 0;
    size_t totalVertices = 0;
    size_t totalTriangles = 0;

    for (const auto& [pos, mesh] : m_meshes)
    {
        if (mesh.isValid())
        {
            totalVertices += mesh.getVertexCount();
            totalTriangles += mesh.getTriangleCount();
        }
    }

    // Each quad has 4 vertices and 2 triangles (6 indices)
    // But since greedy meshing produces merged quads, we estimate
    // the quad count from the triangle count (each quad = 2 triangles)
    totalQuads = totalTriangles / 2;

    std::cout << "  Total quads:       " << totalQuads << std::endl;
    std::cout << "  Total vertices:    " << totalVertices << std::endl;
    std::cout << "  Total triangles:   " << totalTriangles << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;
}
