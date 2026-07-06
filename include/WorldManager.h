// =============================================================================
// WorldManager.h
// =============================================================================
// Purpose: Manages world discovery, creation, and loading.
//
// This class provides:
//   1. getAvailableWorlds() - Scans saves/ directory for valid worlds
//   2. createWorld()        - Creates a new world with metadata
//   3. loadWorld()          - Loads world metadata from disk
//   4. saveWorldMetadata()  - Saves/updates world metadata
//   5. loadWorldMetadata()  - Loads world metadata from disk
//
// World management is separated from chunk serialization logic.
// The WorldManager handles the "which world" question, while
// ChunkSerializer handles the "how to save/load data" question.
// =============================================================================

#pragma once

#include <string>
#include <vector>

/**
 * @brief Structure representing discovered world metadata.
 */
struct WorldInfo
{
    std::string name;           ///< World folder name
    int         seed;           ///< World generation seed
    int64_t     creationTime;   ///< Creation timestamp (seconds since epoch)
    int64_t     lastPlayedTime; ///< Last played timestamp (seconds since epoch)
    uint32_t    formatVersion;  ///< Save format version
};

/**
 * @class WorldManager
 * @brief Manages world discovery, creation, and metadata operations.
 *
 * Responsibilities:
 *   - Scan the saves/ directory for valid world folders
 *   - Create new worlds with proper directory structure
 *   - Load and save world metadata (world.meta)
 *   - Validate world folders (must contain world.meta)
 *
 * This class does NOT handle:
 *   - Chunk serialization (that's ChunkSerializer's job)
 *   - Player data (that's ChunkSerializer's job)
 *   - World rendering or gameplay (that's World's job)
 */
class WorldManager
{
public:
    // =========================================================================
    // World Discovery
    // =========================================================================

    /**
     * @brief Scan the saves/ directory and return all valid worlds.
     *
     * A valid world folder must contain a world.meta file.
     * Returns an empty vector if no worlds exist or the saves/ directory
     * doesn't exist.
     *
     * @return std::vector<WorldInfo> List of discovered worlds.
     */
    static std::vector<WorldInfo> getAvailableWorlds();

    /**
     * @brief Check if a world folder is a valid world.
     *
     * A valid world folder must contain a world.meta file.
     *
     * @param worldName The name of the world to check.
     * @return true if the world exists and is valid.
     */
    static bool isValidWorld(const std::string& worldName);

    // =========================================================================
    // World Creation
    // =========================================================================

    /**
     * @brief Create a new world with the given name and seed.
     *
     * Creates the directory structure:
     *   saves/<worldName>/
     *   saves/<worldName>/world.meta
     *   saves/<worldName>/player.dat
     *   saves/<worldName>/chunks/
     *
     * If the world already exists, does NOT overwrite it and prints a warning.
     *
     * @param worldName The name of the world to create.
     * @param seed      The world generation seed (default: 42).
     * @return true if the world was created successfully.
     */
    static bool createWorld(const std::string& worldName, int seed = 42);

    // =========================================================================
    // World Metadata
    // =========================================================================

    /**
     * @brief Save world metadata to disk.
     *
     * Creates/updates saves/<worldName>/world.meta with:
     *   - Save format version
     *   - World seed
     *   - Creation timestamp
     *   - Last played timestamp
     *   - World name
     *
     * @param worldName The name of the world.
     * @param seed      The world generation seed.
     * @param creationTime Creation timestamp (0 = use current time).
     * @return true if the save was successful.
     */
    static bool saveWorldMetadata(const std::string& worldName, int seed,
                                   int64_t creationTime = 0);

    /**
     * @brief Load world metadata from disk.
     *
     * Reads saves/<worldName>/world.meta and populates a WorldInfo struct.
     * Handles backward compatibility with older format versions.
     *
     * @param worldName The name of the world.
     * @param info      [out] The loaded world metadata.
     * @return true if the load was successful.
     */
    static bool loadWorldMetadata(const std::string& worldName, WorldInfo& info);

    /**
     * @brief Update the last played timestamp for a world.
     *
     * Sets the last played time to the current time.
     *
     * @param worldName The name of the world.
     * @return true if the update was successful.
     */
    static bool updateLastPlayed(const std::string& worldName);

    // =========================================================================
    // Path Helpers
    // =========================================================================

    /**
     * @brief Get the base path for a world's save directory.
     *
     * @param worldName The name of the world.
     * @return std::string Path like "saves/WorldName".
     */
    static std::string getWorldPath(const std::string& worldName);

    /**
     * @brief Get the path to the world metadata file.
     *
     * @param worldName The name of the world.
     * @return std::string Path like "saves/WorldName/world.meta".
     */
    static std::string getWorldMetaPath(const std::string& worldName);

private:
    // =========================================================================
    // Magic Numbers
    // =========================================================================

    /**
     * @brief Magic number for world metadata files.
     *
     * "MOTA" in ASCII (0x41544F4D when read as little-endian uint32_t).
     */
    static constexpr uint32_t MAGIC_META = 0x41544F4D;

    // =========================================================================
    // Format Constants
    // =========================================================================

    /**
     * @brief Size of the V1 world metadata file in bytes.
     *
     * 12 bytes header + 8 bytes timestamp = 20 bytes.
     */
    static constexpr size_t META_FILE_SIZE_V1 = 20;

    /**
     * @brief Size of the V2 world metadata file in bytes.
     *
     * 12 bytes header + 8 bytes creation + 8 bytes lastPlayed + name length
     * + name data = 28 + name.length() bytes.
     */
    static constexpr size_t META_HEADER_SIZE_V2 = 28;
};
