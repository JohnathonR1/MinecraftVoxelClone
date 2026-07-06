// =============================================================================
// ChunkSerializer.cpp
// =============================================================================
// Implementation of the ChunkSerializer class.
//
// This file handles:
//   - Binary serialization of chunk block data to disk
//   - Binary deserialization of chunk block data from disk
//   - World directory creation (saves/WorldName/chunks/)
//   - World metadata (world.meta) save/load
//   - Player data (player.dat) save/load
//   - Save file existence checking
//
// The binary format is documented in ChunkSerializer.h.
// =============================================================================

#include "ChunkSerializer.h"
#include "ChunkConstants.h"

#include <fstream>
#include <iostream>
#include <filesystem>
#include <cstring>
#include <chrono>

// =============================================================================
// World Directory Management
// =============================================================================

std::string ChunkSerializer::getWorldPath(const std::string& worldName)
{
    return std::string(SAVES_DIR) + "/" + worldName;
}

std::string ChunkSerializer::getChunksDir(const std::string& worldName)
{
    return getWorldPath(worldName) + "/chunks";
}

void ChunkSerializer::ensureWorldDirectories(const std::string& worldName)
{
    try
    {
        std::filesystem::create_directories(getChunksDir(worldName));
    }
    catch (const std::exception& e)
    {
        std::cerr << "[SERIALIZE] Failed to create world directories: " << e.what() << std::endl;
    }
}

bool ChunkSerializer::worldExists(const std::string& worldName)
{
    return std::filesystem::exists(getWorldPath(worldName));
}

// =============================================================================
// Chunk Save/Load
// =============================================================================

bool ChunkSerializer::saveChunk(const std::string& worldName, int cx, int cy, int cz, const Chunk& chunk)
{
    // Ensure the world directories exist
    ensureWorldDirectories(worldName);

    // Open the file for binary writing
    std::string path = getChunkPath(worldName, cx, cy, cz);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[SERIALIZE] Failed to open file for writing: " << path << std::endl;
        return false;
    }

    // =========================================================================
    // Write Header (16 bytes)
    // =========================================================================
    // All header fields are uint32_t (4 bytes each)

    // Magic number: "CHNK" in ASCII
    uint32_t magic = MAGIC_CHUNK;
    file.write(reinterpret_cast<const char*>(&magic), sizeof(magic));

    // Format version
    uint32_t version = SAVE_FORMAT_VERSION;
    file.write(reinterpret_cast<const char*>(&version), sizeof(version));

    // Chunk dimensions (for validation on load)
    uint32_t width = CHUNK_WIDTH;
    uint32_t height = CHUNK_HEIGHT;
    file.write(reinterpret_cast<const char*>(&width), sizeof(width));
    file.write(reinterpret_cast<const char*>(&height), sizeof(height));

    // =========================================================================
    // Write Block Data (CHUNK_VOLUME bytes)
    // =========================================================================
    // Write the raw block type data directly from the chunk's internal array.
    // Each block is 1 byte (the BlockType enum value).
    const Block* blockData = chunk.data();
    file.write(reinterpret_cast<const char*>(blockData), CHUNK_VOLUME);

    // Check for write errors
    if (!file.good())
    {
        std::cerr << "[SERIALIZE] Write error while saving chunk (" << cx << ", " << cy << ", " << cz << ")" << std::endl;
        return false;
    }

    file.close();
    return true;
}

bool ChunkSerializer::loadChunk(const std::string& worldName, int cx, int cy, int cz, Chunk& chunk)
{
    std::string path = getChunkPath(worldName, cx, cy, cz);

    // Check if the file exists
    if (!saveExists(worldName, cx, cy, cz))
    {
        return false;
    }

    // Open the file for binary reading
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[SERIALIZE] Failed to open file for reading: " << path << std::endl;
        return false;
    }

    // =========================================================================
    // Read and Validate Header (16 bytes)
    // =========================================================================

    // Read magic number
    uint32_t magic = 0;
    file.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    if (magic != MAGIC_CHUNK)
    {
        std::cerr << "[SERIALIZE] Invalid magic number in chunk file: " << path
                  << " (expected 0x" << std::hex << MAGIC_CHUNK << ", got 0x" << magic << std::dec << ")" << std::endl;
        return false;
    }

    // Read version
    uint32_t version = 0;
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version > SAVE_FORMAT_VERSION)
    {
        std::cerr << "[SERIALIZE] Unknown version " << version << " in chunk file: " << path << std::endl;
        return false;
    }

    // Read and validate chunk dimensions
    uint32_t width = 0;
    uint32_t height = 0;
    file.read(reinterpret_cast<char*>(&width), sizeof(width));
    file.read(reinterpret_cast<char*>(&height), sizeof(height));

    if (width != CHUNK_WIDTH || height != CHUNK_HEIGHT)
    {
        std::cerr << "[SERIALIZE] Dimension mismatch in chunk file: " << path
                  << " (expected " << CHUNK_WIDTH << "x" << CHUNK_HEIGHT
                  << ", got " << width << "x" << height << ")" << std::endl;
        return false;
    }

    // =========================================================================
    // Read Block Data (CHUNK_VOLUME bytes)
    // =========================================================================
    Block* blockData = chunk.data();
    file.read(reinterpret_cast<char*>(blockData), CHUNK_VOLUME);

    // Verify we read the expected number of bytes
    if (file.gcount() != CHUNK_VOLUME)
    {
        std::cerr << "[SERIALIZE] Read " << file.gcount() << " bytes, expected " << CHUNK_VOLUME
                  << " in chunk file: " << path << std::endl;
        return false;
    }

    file.close();
    return true;
}

bool ChunkSerializer::saveExists(const std::string& worldName, int cx, int cy, int cz)
{
    std::string path = getChunkPath(worldName, cx, cy, cz);
    return std::filesystem::exists(path);
}

std::string ChunkSerializer::getChunkFilename(int cx, int cy, int cz)
{
    return "chunk_" + std::to_string(cx) + "_" +
           std::to_string(cy) + "_" +
           std::to_string(cz) + ".bin";
}

std::string ChunkSerializer::getChunkPath(const std::string& worldName, int cx, int cy, int cz)
{
    return getChunksDir(worldName) + "/" + getChunkFilename(cx, cy, cz);
}

// =============================================================================
// World Metadata
// =============================================================================

bool ChunkSerializer::saveWorldMeta(const std::string& worldName, int seed)
{
    ensureWorldDirectories(worldName);

    std::string path = getWorldMetaPath(worldName);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[SERIALIZE] Failed to open world.meta for writing: " << path << std::endl;
        return false;
    }

    // Write magic number: "MOTA"
    uint32_t magic = MAGIC_META;
    file.write(reinterpret_cast<const char*>(&magic), sizeof(magic));

    // Write format version
    uint32_t version = SAVE_FORMAT_VERSION;
    file.write(reinterpret_cast<const char*>(&version), sizeof(version));

    // Write world seed
    uint32_t seed32 = static_cast<uint32_t>(seed);
    file.write(reinterpret_cast<const char*>(&seed32), sizeof(seed32));

    // Write creation timestamp (seconds since epoch)
    auto now = std::chrono::system_clock::now();
    int64_t timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()).count();
    file.write(reinterpret_cast<const char*>(&timestamp), sizeof(timestamp));

    if (!file.good())
    {
        std::cerr << "[SERIALIZE] Write error while saving world.meta" << std::endl;
        return false;
    }

    file.close();
    return true;
}

bool ChunkSerializer::loadWorldMeta(const std::string& worldName, int& seed)
{
    std::string path = getWorldMetaPath(worldName);

    if (!std::filesystem::exists(path))
    {
        return false;
    }

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[SERIALIZE] Failed to open world.meta for reading: " << path << std::endl;
        return false;
    }

    // Read and validate magic number
    uint32_t magic = 0;
    file.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    if (magic != MAGIC_META)
    {
        std::cerr << "[SERIALIZE] Invalid magic number in world.meta" << std::endl;
        return false;
    }

    // Read version
    uint32_t version = 0;
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version > SAVE_FORMAT_VERSION)
    {
        std::cerr << "[SERIALIZE] Unknown world.meta version: " << version << std::endl;
        return false;
    }

    // Read seed
    uint32_t seed32 = 0;
    file.read(reinterpret_cast<char*>(&seed32), sizeof(seed32));
    seed = static_cast<int>(seed32);

    // Timestamp is read but not used currently (available for future use)
    // int64_t timestamp = 0;
    // file.read(reinterpret_cast<char*>(&timestamp), sizeof(timestamp));

    file.close();
    return true;
}

std::string ChunkSerializer::getWorldMetaPath(const std::string& worldName)
{
    return getWorldPath(worldName) + "/world.meta";
}

// =============================================================================
// Player Data
// =============================================================================

bool ChunkSerializer::savePlayerData(const std::string& worldName,
                                     float posX, float posY, float posZ,
                                     float yaw, float pitch)
{
    ensureWorldDirectories(worldName);

    std::string path = getPlayerDataPath(worldName);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[SERIALIZE] Failed to open player.dat for writing: " << path << std::endl;
        return false;
    }

    // Write magic number: "PLAY"
    uint32_t magic = MAGIC_PLAYER;
    file.write(reinterpret_cast<const char*>(&magic), sizeof(magic));

    // Write format version
    uint32_t version = SAVE_FORMAT_VERSION;
    file.write(reinterpret_cast<const char*>(&version), sizeof(version));

    // Write player position (3 floats)
    file.write(reinterpret_cast<const char*>(&posX), sizeof(posX));
    file.write(reinterpret_cast<const char*>(&posY), sizeof(posY));
    file.write(reinterpret_cast<const char*>(&posZ), sizeof(posZ));

    // Write player rotation (2 floats)
    file.write(reinterpret_cast<const char*>(&yaw), sizeof(yaw));
    file.write(reinterpret_cast<const char*>(&pitch), sizeof(pitch));

    if (!file.good())
    {
        std::cerr << "[SERIALIZE] Write error while saving player.dat" << std::endl;
        return false;
    }

    file.close();
    return true;
}

bool ChunkSerializer::loadPlayerData(const std::string& worldName,
                                     float& posX, float& posY, float& posZ,
                                     float& yaw, float& pitch)
{
    std::string path = getPlayerDataPath(worldName);

    if (!std::filesystem::exists(path))
    {
        return false;
    }

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        std::cerr << "[SERIALIZE] Failed to open player.dat for reading: " << path << std::endl;
        return false;
    }

    // Read and validate magic number
    uint32_t magic = 0;
    file.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    if (magic != MAGIC_PLAYER)
    {
        std::cerr << "[SERIALIZE] Invalid magic number in player.dat" << std::endl;
        return false;
    }

    // Read version
    uint32_t version = 0;
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version > SAVE_FORMAT_VERSION)
    {
        std::cerr << "[SERIALIZE] Unknown player.dat version: " << version << std::endl;
        return false;
    }

    // Read player position (3 floats)
    file.read(reinterpret_cast<char*>(&posX), sizeof(posX));
    file.read(reinterpret_cast<char*>(&posY), sizeof(posY));
    file.read(reinterpret_cast<char*>(&posZ), sizeof(posZ));

    // Read player rotation (2 floats)
    file.read(reinterpret_cast<char*>(&yaw), sizeof(yaw));
    file.read(reinterpret_cast<char*>(&pitch), sizeof(pitch));

    if (file.gcount() != sizeof(pitch))
    {
        std::cerr << "[SERIALIZE] Unexpected file size in player.dat" << std::endl;
        return false;
    }

    file.close();
    return true;
}

bool ChunkSerializer::playerDataExists(const std::string& worldName)
{
    return std::filesystem::exists(getPlayerDataPath(worldName));
}

std::string ChunkSerializer::getPlayerDataPath(const std::string& worldName)
{
    return getWorldPath(worldName) + "/player.dat";
}
