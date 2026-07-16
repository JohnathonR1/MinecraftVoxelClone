// =============================================================================
// WorldManager.cpp
// =============================================================================
// Implementation of the WorldManager class.
//
// This file handles:
//   - Scanning the saves/ directory for valid world folders
//   - Creating new worlds with proper directory structure
//   - Saving and loading world metadata (world.meta)
//   - Backward compatibility with V1 world.meta format
//
// World Metadata Format (V2 - current):
// ======================================
//   [Header: 12 bytes]
//     uint32_t magic      = 0x41544F4D ("MOTA" in ASCII)
//     uint32_t version    = SAVE_FORMAT_VERSION (1)
//     int32_t  seed       = selected world seed
//
//   [Timestamps: 16 bytes]
//     int64_t  creationTimestamp  = seconds since epoch
//     int64_t  lastPlayedTimestamp = seconds since epoch
//
//   [World Name: 4 + N bytes]
//     uint32_t nameLength = length of world name string
//     char     name[nameLength] = world name (not null-terminated in file)
//
//   Total size: 28 + name.length() bytes
//
// Backward Compatibility:
//   V1 format (20 bytes, no lastPlayed or name):
//     - Detected by file size (META_FILE_SIZE_V1 = 20)
//     - lastPlayed defaults to creationTime
//     - name defaults to the folder name
// =============================================================================

#include "WorldManager.h"
#include "ChunkSerializer.h"

#include <fstream>
#include <iostream>
#include <filesystem>
#include <cstring>
#include <chrono>
#include <algorithm>

// =============================================================================
// World Discovery
// =============================================================================

std::vector<WorldInfo> WorldManager::getAvailableWorlds()
{
    std::vector<WorldInfo> worlds;

    // Check if the saves/ directory exists
    if (!std::filesystem::exists(SAVES_DIR))
    {
        return worlds;  // Empty vector — no saves directory yet
    }

    try
    {
        // Iterate over all entries in the saves/ directory
        for (const auto& entry : std::filesystem::directory_iterator(SAVES_DIR))
        {
            // Only process directories
            if (!entry.is_directory())
            {
                continue;
            }

            std::string worldName = entry.path().filename().string();

            // Check if this directory contains a valid world.meta file
            if (!isValidWorld(worldName))
            {
                continue;
            }

            // Load the world metadata
            WorldInfo info;
            if (loadWorldMetadata(worldName, info))
            {
                worlds.push_back(info);
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "[WORLD MGR] Error scanning saves directory: " << e.what() << std::endl;
    }

    // Sort worlds by last played time (most recent first)
    std::sort(worlds.begin(), worlds.end(),
        [](const WorldInfo& a, const WorldInfo& b) {
            return a.lastPlayedTime > b.lastPlayedTime;
        });

    return worlds;
}

bool WorldManager::isValidWorld(const std::string& worldName)
{
    std::string metaPath = getWorldMetaPath(worldName);
    return std::filesystem::exists(metaPath);
}

// =============================================================================
// World Creation
// =============================================================================

bool WorldManager::createWorld(const std::string& worldName, int seed)
{
    // Check if the world already exists
    if (isValidWorld(worldName))
    {
        std::cout << "[WORLD MGR] Warning: World \"" << worldName
                  << "\" already exists. Not overwriting." << std::endl;
        return false;
    }

    // Create the directory structure
    try
    {
        std::filesystem::create_directories(getWorldPath(worldName) + "/chunks");
    }
    catch (const std::exception& e)
    {
        std::cerr << "[WORLD MGR] Failed to create world directories: " << e.what() << std::endl;
        return false;
    }

    // Save world metadata
    if (!saveWorldMetadata(worldName, seed, 0))
    {
        std::cerr << "[WORLD MGR] Failed to save world metadata for \"" << worldName << "\"" << std::endl;
        return false;
    }

    std::cout << "[WORLD MGR] Created new world: \"" << worldName
              << "\" (seed: " << seed << ")" << std::endl;

    return true;
}

// =============================================================================
// World Metadata
// =============================================================================

bool WorldManager::saveWorldMetadata(const std::string& worldName, int seed,
                                      int64_t creationTime)
{
    // Ensure the world directory exists
    try
    {
        std::filesystem::create_directories(getWorldPath(worldName));
    }
    catch (const std::exception& e)
    {
        std::cerr << "[WORLD MGR] Failed to create world directory: " << e.what() << std::endl;
        return false;
    }

    std::string path = getWorldMetaPath(worldName);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[WORLD MGR] Failed to open world.meta for writing: " << path << std::endl;
        return false;
    }

    // Get current time for timestamps
    auto now = std::chrono::system_clock::now();
    int64_t currentTime = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()).count();

    // If creationTime is 0, use current time
    if (creationTime == 0)
    {
        creationTime = currentTime;
    }

    // =========================================================================
    // Write V2 Format
    // =========================================================================

    // Write magic number: "MOTA"
    uint32_t magic = MAGIC_META;
    file.write(reinterpret_cast<const char*>(&magic), sizeof(magic));

    // Write format version
    uint32_t version = SAVE_FORMAT_VERSION;
    file.write(reinterpret_cast<const char*>(&version), sizeof(version));

    // Write world seed
    int32_t seed32 = static_cast<int32_t>(seed);
    file.write(reinterpret_cast<const char*>(&seed32), sizeof(seed32));

    // Write creation timestamp
    file.write(reinterpret_cast<const char*>(&creationTime), sizeof(creationTime));

    // Write last played timestamp
    file.write(reinterpret_cast<const char*>(&currentTime), sizeof(currentTime));

    // Write world name length and data
    uint32_t nameLength = static_cast<uint32_t>(worldName.length());
    file.write(reinterpret_cast<const char*>(&nameLength), sizeof(nameLength));
    file.write(worldName.c_str(), nameLength);

    if (!file.good())
    {
        std::cerr << "[WORLD MGR] Write error while saving world.meta" << std::endl;
        return false;
    }

    file.close();
    return true;
}

bool WorldManager::loadWorldMetadata(const std::string& worldName, WorldInfo& info)
{
    std::string path = getWorldMetaPath(worldName);

    if (!std::filesystem::exists(path))
    {
        return false;
    }

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open())
    {
        std::cerr << "[WORLD MGR] Failed to open world.meta for reading: " << path << std::endl;
        return false;
    }

    // Get file size
    std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    // Read and validate magic number
    uint32_t magic = 0;
    file.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    if (magic != MAGIC_META)
    {
        std::cerr << "[WORLD MGR] Invalid magic number in world.meta: " << path << std::endl;
        return false;
    }

    // Read version
    uint32_t version = 0;
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version > SAVE_FORMAT_VERSION)
    {
        std::cerr << "[WORLD MGR] Unknown world.meta version: " << version << std::endl;
        return false;
    }

    // Read seed
    int32_t seed32 = 0;
    file.read(reinterpret_cast<char*>(&seed32), sizeof(seed32));
    info.seed = static_cast<int>(seed32);
    info.formatVersion = version;

    // =========================================================================
    // Handle V1 format (20 bytes, no lastPlayed or name)
    // =========================================================================
    if (fileSize == static_cast<std::streamsize>(META_FILE_SIZE_V1))
    {
        // V1 format: only has creation timestamp
        int64_t creationTime = 0;
        file.read(reinterpret_cast<char*>(&creationTime), sizeof(creationTime));

        info.name = worldName;
        info.creationTime = creationTime;
        info.lastPlayedTime = creationTime;  // V1 doesn't have lastPlayed
        file.close();
        return true;
    }

    // =========================================================================
    // Handle V2 format (28 + name.length() bytes)
    // =========================================================================

    // Read creation timestamp
    int64_t creationTime = 0;
    file.read(reinterpret_cast<char*>(&creationTime), sizeof(creationTime));
    info.creationTime = creationTime;

    // Read last played timestamp
    int64_t lastPlayedTime = 0;
    file.read(reinterpret_cast<char*>(&lastPlayedTime), sizeof(lastPlayedTime));
    info.lastPlayedTime = lastPlayedTime;

    // Read world name length
    uint32_t nameLength = 0;
    file.read(reinterpret_cast<char*>(&nameLength), sizeof(nameLength));

    // Read world name
    if (nameLength > 0 && nameLength < 256)
    {
        std::vector<char> nameBuffer(nameLength + 1, '\0');
        file.read(nameBuffer.data(), nameLength);
        info.name = std::string(nameBuffer.data());
    }
    else
    {
        // Fallback to folder name if name is invalid
        info.name = worldName;
    }

    file.close();
    return true;
}

bool WorldManager::updateLastPlayed(const std::string& worldName)
{
    // Load existing metadata
    WorldInfo info;
    if (!loadWorldMetadata(worldName, info))
    {
        return false;
    }

    // Re-save with updated last played time (preserving creation time)
    return saveWorldMetadata(worldName, info.seed, info.creationTime);
}

// =============================================================================
// Path Helpers
// =============================================================================

std::string WorldManager::getWorldPath(const std::string& worldName)
{
    return std::string(SAVES_DIR) + "/" + worldName;
}

std::string WorldManager::getWorldMetaPath(const std::string& worldName)
{
    return getWorldPath(worldName) + "/world.meta";
}
