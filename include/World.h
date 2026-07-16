// =============================================================================
// World.h
// =============================================================================
// Purpose: Manages a collection of chunks in a coordinate-based voxel world.
//
// The World class is the central manager for all chunks in the game world.
// It provides:
//   1. Storage and retrieval of chunks by position (ChunkPosition)
//   2. Chunk creation and generation
//   3. Mesh building for all loaded chunks
//   4. Neighbor-aware face culling at chunk borders
//   5. Read-only mesh access for the renderer
//   6. Dynamic chunk streaming (load/unload based on player position)
//   7. World save/load with folder structure (saves/WorldName/)
//   8. Player data persistence (position, rotation)
//
// Why this class exists:
// ======================
//   - Centralizes chunk management in one place
//   - Provides a clean interface for the main loop to interact with the world
//   - Handles the complex neighbor-aware mesh generation
//   - Manages the lifecycle of chunks and their meshes
//   - Will later support dynamic loading/unloading of chunks
//
// Architecture:
// =============
//   World
//     |-- std::unordered_map<ChunkPosition, Chunk>  (chunk data)
//     |-- std::unordered_map<ChunkPosition, ChunkMesh> (GPU resources)
//     |
//     |-- addChunk()     - Create and generate a chunk at a position
//     |-- getChunk()     - Get a chunk by position (const access)
//     |-- getChunkMesh() - Get a chunk's mesh by position
//     |-- buildMesh()    - Build/rebuild a chunk's mesh with neighbor awareness
//     |-- getMeshes()    - Let the main loop read meshes for rendering
//     |-- updateStreaming() - Load/unload chunks based on player position
//     |
//     |-- Neighbor lookup: When building a mesh for chunk (cx, cy, cz),
//         the World provides a neighbor lookup function that checks if a
//         block at any world position is solid. This allows the greedy
//         mesher to correctly cull faces at chunk borders.
//
// Data Flow:
// ==========
//   1. World::addChunk() creates a Chunk and generates terrain
//   2. World::buildMesh() calls GreedyMeshBuilder::buildMesh() with a
//      neighbor lookup lambda that queries adjacent chunks
//   3. The main loop reads World::getMeshes() and renders each mesh
//   4. World stays independent from the renderer and camera
//   5. World::updateStreaming() is called each frame to load/unload chunks
//      based on the player's current chunk position and render distance
// =============================================================================

#pragma once

#include "ChunkPosition.h"
#include "Chunk.h"
#include "ChunkMesh.h"
#include "GreedyMeshBuilder.h"
#include "ChunkSerializer.h"
#include "WorldManager.h"
#include "PerlinNoise.h"
#include "WorldConfig.h"

#include <unordered_map>
#include <vector>
#include <string>

#include <glm/glm.hpp>

// Forward declarations
class Renderer;
class Camera;

/**
 * @class World
 * @brief Manages a collection of chunks in a coordinate-based voxel world.
 *
 * Provides chunk storage, mesh generation with neighbor-aware face culling,
 * dynamic chunk streaming, and rendering of all loaded chunks.
 */
class World
{
public:
    /**
     * @brief Construct a new World with the given name and generation seed.
     *
     * @param worldName The name of the world (used for save directory).
     * @param worldSeed Seed used for terrain and vegetation generation.
     */
    World(const std::string& worldName = DEFAULT_WORLD_NAME,
          int worldSeed = DEFAULT_WORLD_SEED);

    /**
     * @brief Destroy the World and free all resources.
     */
    ~World();

    // Delete copy semantics (manages unique OpenGL resources)
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Allow move semantics
    World(World&& other) noexcept;
    World& operator=(World&& other) noexcept;

    // =========================================================================
    // World Name
    // =========================================================================

    /**
     * @brief Get the name of this world.
     *
     * @return const std::string& The world name.
     */
    const std::string& getWorldName() const { return m_worldName; }

    /**
     * @brief Get the seed used to generate new chunks in this world.
     */
    int getWorldSeed() const noexcept { return m_worldSeed; }

    // =========================================================================
    // Chunk Management
    // =========================================================================

    /**
     * @brief Add a chunk at the specified position.
     *
     * Creates a new chunk, generates flat terrain in it, and stores it.
     * If a chunk already exists at this position, it is replaced.
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return Chunk& Reference to the newly created chunk.
     */
    Chunk& addChunk(int cx, int cy, int cz);

    /**
     * @brief Get or create a chunk at the specified position.
     *
     * If the chunk already exists, returns a pointer to it.
     * If it does not exist, creates it, generates terrain, builds its mesh,
     * and returns a pointer to the new chunk.
     *
     * This is the CENTRAL access point for chunk retrieval. All chunk access
     * should go through this method (or removeChunk / isChunkLoaded).
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return Chunk* Pointer to the chunk (never null for valid coordinates).
     */
    Chunk* getOrCreateChunk(int cx, int cy, int cz);

    /**
     * @brief Remove a chunk and its mesh at the specified position.
     *
     * Frees GPU buffers (VAO, VBO, EBO) and CPU memory for the chunk.
     * If the chunk does not exist, this is a no-op.
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     */
    void removeChunk(int cx, int cy, int cz);

    /**
     * @brief Check if a chunk exists at the specified position.
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return true if the chunk exists.
     */
    bool isChunkLoaded(int cx, int cy, int cz) const;

    /**
     * @brief Get a chunk at the specified position (const access).
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return const Chunk* Pointer to the chunk, or nullptr if not found.
     */
    const Chunk* getChunk(int cx, int cy, int cz) const;

    /**
     * @brief Get a mutable chunk at the specified position.
     *
     * Needed for block editing operations (setBlock).
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return Chunk* Pointer to the chunk, or nullptr if not found.
     */
    Chunk* getChunkMutable(int cx, int cy, int cz);

    /**
     * @brief Get the number of chunks currently loaded.
     *
     * @return size_t Chunk count.
     */
    size_t getChunkCount() const { return m_chunks.size(); }

    /**
     * @brief Get the total number of blocks across all chunks.
     *
     * @return size_t Total block count.
     */
    size_t getTotalBlockCount() const;

    // =========================================================================
    // Render Distance
    // =========================================================================

    /**
     * @brief Set the render distance in chunks.
     *
     * Controls how many chunks are loaded in each horizontal direction
     * from the player. For example, renderDistanceChunks = 3 means a
     * 7x7 chunk area is loaded (3 in each direction + the center chunk).
     *
     * This is NOT hardcoded in the update loop — it is a configurable
     * variable that can be modified at runtime (e.g., from a settings menu).
     *
     * @param distance Render distance in chunks (minimum: 1).
     */
    void setRenderDistance(int distance) { m_renderDistanceChunks = (distance < 1) ? 1 : distance; }

    /**
     * @brief Get the current render distance in chunks.
     *
     * @return int Render distance in chunks.
     */
    int getRenderDistance() const { return m_renderDistanceChunks; }

    // =========================================================================
    // Chunk Streaming
    // =========================================================================

    /**
     * @brief Update chunk streaming based on player position.
     *
     * This method should be called every frame in the main game loop.
     * It performs two operations:
     *   1. LOAD: Ensures all chunks within renderDistanceChunks of the
     *      player's chunk position exist. Missing chunks are created,
     *      terrain-generated, meshed, and uploaded to the GPU.
     *   2. UNLOAD: Removes chunks that are outside the render distance
     *      radius, freeing their GPU and CPU resources.
     *
     * Performance note: Only processes chunks near the player. Does NOT
     * iterate over all loaded chunks every frame — only the chunks in
     * the render distance square and the chunks that need unloading.
     *
     * @param playerChunkX Player's chunk X coordinate.
     * @param playerChunkY Player's chunk Y coordinate.
     * @param playerChunkZ Player's chunk Z coordinate.
     */
    void updateStreaming(int playerChunkX, int playerChunkY, int playerChunkZ);

    // =========================================================================
    // Block Editing API
    // =========================================================================

    /**
     * @brief Set a block at the specified world coordinates.
     *
     * Handles cross-chunk block editing correctly by converting world
     * coordinates to chunk position + local coordinates. If the target
     * chunk doesn't exist, the operation is silently ignored.
     *
     * After setting the block, the affected chunk's mesh should be
     * rebuilt by calling buildMesh() for the containing chunk.
     *
     * @param worldX World X coordinate of the block.
     * @param worldY World Y coordinate of the block.
     * @param worldZ World Z coordinate of the block.
     * @param type   The block type to set.
     */
    void setBlock(int worldX, int worldY, int worldZ, BlockType type);

    /**
     * @brief Get the block type at the specified world coordinates.
     *
     * Handles cross-chunk queries correctly. If the target chunk doesn't
     * exist, returns BlockType::Air.
     *
     * @param worldX World X coordinate of the block.
     * @param worldY World Y coordinate of the block.
     * @param worldZ World Z coordinate of the block.
     * @return BlockType The type of block at the given position.
     */
    BlockType getBlockTypeAt(int worldX, int worldY, int worldZ) const;

    // =========================================================================
    // Mesh Management
    // =========================================================================

    /**
     * @brief Build or rebuild the mesh for a chunk at the given position.
     *
     * Uses GreedyMeshBuilder with neighbor-aware face culling. The mesh
     * is built with world-space vertex positions (chunk origin offset
     * included) so no model matrix translation is needed during rendering.
     *
     * @param cx Chunk X coordinate.
     * @param cz Chunk Z coordinate.
     * @param cy Chunk Y coordinate.
     */
    void buildMesh(int cx, int cy, int cz);

    /**
     * @brief Rebuild meshes for all 6 adjacent chunks (+X, -X, +Y, -Y, +Z, -Z).
     *
     * When a block is modified at a chunk border, the adjacent chunk's mesh
     * becomes stale because its greedy mesher may have culled or exposed faces
     * based on the old block state. This method ensures all neighboring chunks
     * have up-to-date meshes.
     *
     * Only rebuilds neighbors that are currently loaded. Missing neighbors
     * are silently skipped.
     *
     * @param cx Chunk X coordinate of the modified chunk.
     * @param cy Chunk Y coordinate of the modified chunk.
     * @param cz Chunk Z coordinate of the modified chunk.
     */
    void rebuildNeighborMeshes(int cx, int cy, int cz);

    /**
     * @brief Build meshes for all loaded chunks.
     *
     * Convenience method that calls buildMesh() for every chunk.
     * Useful after initial world creation.
     */
    void buildAllMeshes();

    /**
     * @brief Get the mesh for a chunk at the given position.
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return const ChunkMesh* Pointer to the mesh, or nullptr if not found.
     */
    const ChunkMesh* getChunkMesh(int cx, int cy, int cz) const;

    // =========================================================================
    // Mesh Access (for rendering in main loop)
    // =========================================================================

    /**
     * @brief Get the map of all chunk meshes for rendering.
     *
     * The main loop iterates this map and calls Renderer::renderMesh() for
     * each valid mesh. This replaces the old World::render() method, which
     * coupled World to Renderer and Camera.
     *
     * @return const std::unordered_map<ChunkPosition, ChunkMesh>& All meshes.
     */
    const std::unordered_map<ChunkPosition, ChunkMesh>& getMeshes() const { return m_meshes; }

    // =========================================================================
    // Public Queries (used by Raycast and other systems)
    // =========================================================================

    /**
     * @brief Check if a block at world coordinates is solid.
     *
     * Converts world coordinates to chunk position and local coordinates,
     * then checks the block. If the chunk doesn't exist, returns false (Air).
     *
     * This is used by:
     *   - Raycast system for DDA voxel traversal
     *   - Neighbor-aware face culling during mesh generation
     *   - Entity ground-snapping queries
     *   - Future physics/collision systems
     *
     * @param worldX World X coordinate.
     * @param worldY World Y coordinate.
     * @param worldZ World Z coordinate.
     * @return true if the block at the given world position is solid.
     */
    bool isBlockSolidAt(int worldX, int worldY, int worldZ) const;

    /**
     * @brief Get the Y coordinate of the highest solid block at (worldX, worldZ).
     *
     * Scans downward from MAX_WORLD_Y to MIN_WORLD_Y and returns the Y of
     * the first solid block found. If no solid block is found, returns
     * MIN_WORLD_Y - 1 (a sentinel value below the world floor).
     *
     * This is used by entities for ground-snapping — they query the terrain
     * height at their XZ position and place themselves on top of it.
     *
     * @param worldX World X coordinate.
     * @param worldZ World Z coordinate.
     * @return int Y coordinate of the highest solid block, or MIN_WORLD_Y - 1.
     */
    int getHighestSolidBlockAt(int worldX, int worldZ) const;

    // =========================================================================
    // Save/Load System
    // =========================================================================

    /**
     * @brief Save a single dirty chunk to disk.
     *
     * If the chunk is dirty, saves it to disk and clears the dirty flag.
     * If the chunk is not dirty, this is a no-op.
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     */
    void saveChunk(int cx, int cy, int cz);

    /**
     * @brief Save all dirty chunks to disk.
     *
     * Iterates over all loaded chunks and saves any that are dirty.
     * This should be called:
     *   1. Before the game shuts down
     *   2. Periodically during gameplay (optional)
     */
    void saveAllDirtyChunks();

    /**
     * @brief Save world metadata to disk.
     *
     * Creates/updates the world.meta file with current seed and version.
     */
    void saveWorldMeta();

    // =========================================================================
    // Debug
    // =========================================================================

    /**
     * @brief Print world statistics to the console.
     *
     * Outputs:
     *   - Number of chunks loaded
     *   - Total blocks across all chunks
     *   - Total visible quads across all chunks
     *   - Total vertices and triangles
     */
    void printStatistics() const;

private:
    /**
     * @brief Create a neighbor block lookup function for a given chunk position.
     *
     * Returns a lambda that, given world coordinates, checks if the block
     * at that position is solid. The lambda looks up the appropriate chunk
     * from the world's chunk map and checks the local block within it.
     *
     * @param cx Chunk X coordinate of the chunk being built.
     * @param cy Chunk Y coordinate of the chunk being built.
     * @param cz Chunk Z coordinate of the chunk being built.
     * @return NeighborBlockLookup The lookup function.
     */
    NeighborBlockLookup createNeighborLookup(int cx, int cy, int cz) const;

    // =========================================================================
    // Member Variables
    // =========================================================================

    /**
     * @brief The name of this world.
     *
     * Used to determine the save directory path:
     *   saves/<worldName>/chunks/
     *   saves/<worldName>/world.meta
     *   saves/<worldName>/player.dat
     */
    std::string m_worldName;

    /** @brief Seed loaded from this world's authoritative metadata. */
    int m_worldSeed;

    /** @brief Noise generator created once and reused for every new chunk. */
    PerlinNoise m_terrainNoise;

    /**
     * @brief Map of chunk positions to chunk data.
     *
     * Uses std::unordered_map with a custom hash function for ChunkPosition.
     * This provides O(1) average lookup time for chunk access.
     */
    std::unordered_map<ChunkPosition, Chunk> m_chunks;

    /**
     * @brief Map of chunk positions to chunk meshes (GPU resources).
     *
     * Each chunk has a corresponding ChunkMesh that contains the GPU
     * resources (VAO, VBO, EBO) for rendering. Meshes are rebuilt when
     * chunk data changes.
     */
    std::unordered_map<ChunkPosition, ChunkMesh> m_meshes;

    /**
     * @brief Render distance in chunks.
     *
     * Controls how many chunks are loaded in each horizontal direction
     * from the player. Default is 3 (7x7 chunk area).
     * This is a configurable variable, NOT hardcoded in the update loop.
     * It can be modified at runtime via setRenderDistance().
     */
    int m_renderDistanceChunks;
};
