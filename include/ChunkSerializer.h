// =============================================================================
// ChunkSerializer.h
// =============================================================================
// Purpose: Provides binary serialization and deserialization for Chunk objects,
//          world metadata, and player data.
//
// This file defines the ChunkSerializer class, which handles saving chunks
// to disk and loading them back. The binary format is designed to be:
//   - Compact: Only stores the block data (4096 bytes per chunk)
//   - Fast: Direct memory read/write with no per-block overhead
//   - Extensible: Header includes version and flags for future data
//
// Save Format (saves/WorldName/chunks/chunk_X_Y_Z.bin):
// ======================================================
//   [Header: 16 bytes]
//     uint32_t magic      = 0x4B4E4348 ("CHNK" in ASCII)
//     uint32_t version    = SAVE_FORMAT_VERSION (1)
//     uint32_t chunkWidth = CHUNK_WIDTH (16)
//     uint32_t chunkHeight= CHUNK_HEIGHT (16)
//
//   [Block Data: CHUNK_VOLUME bytes]
//     Raw block type data, one byte per block.
//     Stored in Y-major order matching Chunk's internal layout:
//       index = (y * CHUNK_WIDTH * CHUNK_DEPTH) + (z * CHUNK_WIDTH) + x
//
//   Total size: 16 + 4096 = 4112 bytes per chunk file.
//
// World Metadata Format (saves/WorldName/world.meta):
// ===================================================
//   [Header: 12 bytes]
//     uint32_t magic      = 0x41544F4D ("MOTA" in ASCII)
//     uint32_t version    = SAVE_FORMAT_VERSION (1)
//     uint32_t seed       = WORLD_SEED
//
//   [Creation Date: 8 bytes]
//     int64_t  creationTimestamp = seconds since epoch
//
//   Total size: 20 bytes
//
// Player Data Format (saves/WorldName/player.dat):
// ================================================
//   [Header: 8 bytes]
//     uint32_t magic      = 0x59414C50 ("PLAY" in ASCII)
//     uint32_t version    = SAVE_FORMAT_VERSION (1)
//
//   [Player Position: 12 bytes]
//     float x, y, z (3 x 4 bytes each)
//
//   [Player Rotation: 8 bytes]
//     float yaw, pitch (2 x 4 bytes each)
//
//   Total size: 28 bytes
//
// Future Extensibility:
// =====================
// The version field allows format evolution. Future versions can add:
//   - Block metadata (light levels, biome data)
//   - Entity data (items, mobs)
//   - Tile entity data (chests, furnaces)
//   - Per-block NBT-style data
//
// The header size is fixed at 16 bytes for chunks, but future versions can
// add additional header fields after the current ones by incrementing the
// version number. The loader checks the version and can handle multiple
// format versions.
// =============================================================================

#pragma once

#include "Chunk.h"
#include "ChunkPosition.h"

#include <string>
#include <cstdint>

/**
 * @brief Current save format version.
 *
 * Increment this when the save format changes.
 * The loader should handle all previous versions.
 */
constexpr uint32_t SAVE_FORMAT_VERSION = 1;

/**
 * @brief Default world name used when no UI exists yet.
 */
constexpr const char* DEFAULT_WORLD_NAME = "DefaultWorld";

/**
 * @brief Base directory for all world saves.
 */
constexpr const char* SAVES_DIR = "saves";

/**
 * @class ChunkSerializer
 * @brief Handles binary serialization of Chunk data to and from disk.
 *
 * Provides static methods for saving and loading chunks in a compact
 * binary format. Chunks are stored in "saves/WorldName/chunks/" directory
 * with filenames like "chunk_X_Y_Z.bin".
 *
 * Also handles world metadata (world.meta) and player data (player.dat).
 */
class ChunkSerializer
{
public:
    // =========================================================================
    // World Directory Management
    // =========================================================================

    /**
     * @brief Get the base path for a world's save directory.
     *
     * @param worldName The name of the world.
     * @return std::string Path like "saves/WorldName".
     */
    static std::string getWorldPath(const std::string& worldName);

    /**
     * @brief Get the chunks directory path for a world.
     *
     * @param worldName The name of the world.
     * @return std::string Path like "saves/WorldName/chunks".
     */
    static std::string getChunksDir(const std::string& worldName);

    /**
     * @brief Ensure all directories exist for a world save.
     *
     * Creates saves/, saves/WorldName/, and saves/WorldName/chunks/
     * if they don't exist.
     *
     * @param worldName The name of the world.
     */
    static void ensureWorldDirectories(const std::string& worldName);

    /**
     * @brief Check if a world save exists on disk.
     *
     * @param worldName The name of the world.
     * @return true if the world directory exists.
     */
    static bool worldExists(const std::string& worldName);

    // =========================================================================
    // Chunk Save/Load
    // =========================================================================

    /**
     * @brief Save a chunk to disk.
     *
     * Creates the world directories if they don't exist, then writes the
     * chunk data to "saves/WorldName/chunks/chunk_X_Y_Z.bin".
     *
     * @param worldName The name of the world.
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @param chunk Reference to the chunk data to save.
     * @return true if the save was successful.
     */
    static bool saveChunk(const std::string& worldName, int cx, int cy, int cz, const Chunk& chunk);

    /**
     * @brief Load a chunk from disk.
     *
     * Reads the chunk data from "saves/WorldName/chunks/chunk_X_Y_Z.bin"
     * and populates the provided Chunk object.
     *
     * @param worldName The name of the world.
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @param chunk Reference to the chunk to populate.
     * @return true if the load was successful (file exists and is valid).
     */
    static bool loadChunk(const std::string& worldName, int cx, int cy, int cz, Chunk& chunk);

    /**
     * @brief Check if a save file exists for a chunk.
     *
     * @param worldName The name of the world.
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return true if the save file exists on disk.
     */
    static bool saveExists(const std::string& worldName, int cx, int cy, int cz);

    /**
     * @brief Get the filename for a chunk save file.
     *
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return std::string The filename (e.g., "chunk_0_0_0.bin").
     */
    static std::string getChunkFilename(int cx, int cy, int cz);

    /**
     * @brief Get the full path for a chunk save file.
     *
     * @param worldName The name of the world.
     * @param cx Chunk X coordinate.
     * @param cy Chunk Y coordinate.
     * @param cz Chunk Z coordinate.
     * @return std::string The full path.
     */
    static std::string getChunkPath(const std::string& worldName, int cx, int cy, int cz);

    // =========================================================================
    // World Metadata
    // =========================================================================

    /**
     * @brief Save world metadata to disk.
     *
     * Creates "saves/WorldName/world.meta" with version, seed, and creation date.
     *
     * @param worldName The name of the world.
     * @param seed The world generation seed.
     * @return true if the save was successful.
     */
    static bool saveWorldMeta(const std::string& worldName, int seed);

    /**
     * @brief Load world metadata from disk.
     *
     * Reads "saves/WorldName/world.meta" and returns the seed.
     *
     * @param worldName The name of the world.
     * @param seed [out] The loaded world seed.
     * @return true if the load was successful.
     */
    static bool loadWorldMeta(const std::string& worldName, int& seed);

    /**
     * @brief Get the path to the world metadata file.
     *
     * @param worldName The name of the world.
     * @return std::string Path like "saves/WorldName/world.meta".
     */
    static std::string getWorldMetaPath(const std::string& worldName);

    // =========================================================================
    // Player Data
    // =========================================================================

    /**
     * @brief Save player data to disk.
     *
     * Creates "saves/WorldName/player.dat" with position and rotation.
     *
     * @param worldName The name of the world.
     * @param posX Player X position.
     * @param posY Player Y position.
     * @param posZ Player Z position.
     * @param yaw Player yaw rotation.
     * @param pitch Player pitch rotation.
     * @return true if the save was successful.
     */
    static bool savePlayerData(const std::string& worldName,
                               float posX, float posY, float posZ,
                               float yaw, float pitch);

    /**
     * @brief Load player data from disk.
     *
     * Reads "saves/WorldName/player.dat" and returns position and rotation.
     *
     * @param worldName The name of the world.
     * @param posX [out] Player X position.
     * @param posY [out] Player Y position.
     * @param posZ [out] Player Z position.
     * @param yaw [out] Player yaw rotation.
     * @param pitch [out] Player pitch rotation.
     * @return true if the load was successful.
     */
    static bool loadPlayerData(const std::string& worldName,
                               float& posX, float& posY, float& posZ,
                               float& yaw, float& pitch);

    /**
     * @brief Check if player data exists for a world.
     *
     * @param worldName The name of the world.
     * @return true if player.dat exists.
     */
    static bool playerDataExists(const std::string& worldName);

    /**
     * @brief Get the path to the player data file.
     *
     * @param worldName The name of the world.
     * @return std::string Path like "saves/WorldName/player.dat".
     */
    static std::string getPlayerDataPath(const std::string& worldName);

private:
    // =========================================================================
    // Magic Numbers
    // =========================================================================

    /**
     * @brief Magic number for chunk save files.
     *
     * "CHNK" in ASCII (0x4B4E4348 when read as little-endian uint32_t).
     */
    static constexpr uint32_t MAGIC_CHUNK = 0x4B4E4348;

    /**
     * @brief Magic number for world metadata files.
     *
     * "MOTA" in ASCII (0x41544F4D when read as little-endian uint32_t).
     */
    static constexpr uint32_t MAGIC_META = 0x41544F4D;

    /**
     * @brief Magic number for player data files.
     *
     * "PLAY" in ASCII (0x59414C50 when read as little-endian uint32_t).
     */
    static constexpr uint32_t MAGIC_PLAYER = 0x59414C50;

    // =========================================================================
    // Format Constants
    // =========================================================================

    /**
     * @brief Size of the chunk file header in bytes.
     *
     * 4 fields × 4 bytes each = 16 bytes.
     */
    static constexpr size_t CHUNK_HEADER_SIZE = 16;

    /**
     * @brief Size of the world metadata file in bytes.
     *
     * 12 bytes header + 8 bytes timestamp = 20 bytes.
     */
    static constexpr size_t META_FILE_SIZE = 20;

    /**
     * @brief Size of the player data file in bytes.
     *
     * 8 bytes header + 12 bytes position + 8 bytes rotation = 28 bytes.
     */
    static constexpr size_t PLAYER_FILE_SIZE = 28;
};
