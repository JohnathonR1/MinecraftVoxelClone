#include "Block.h"
#include "Chunk.h"
#include "ChunkPosition.h"
#include "ChunkGeneration.h"
#include "ChunkSerializer.h"
#include "PerlinNoise.h"
#include "WorldManager.h"

#include <array>
#include <filesystem>
#include <iostream>
#include <string>

namespace
{
int g_failureCount = 0;

void expect(bool condition, const std::string& message)
{
    if (!condition)
    {
        std::cerr << "[FAIL] " << message << '\n';
        ++g_failureCount;
    }
}

void expectCoordinate(int worldCoordinate, int expectedChunk, int expectedLocal)
{
    expect(ChunkPosition::worldToChunkX(worldCoordinate) == expectedChunk,
           "X chunk conversion for " + std::to_string(worldCoordinate));
    expect(ChunkPosition::worldToChunkY(worldCoordinate) == expectedChunk,
           "Y chunk conversion for " + std::to_string(worldCoordinate));
    expect(ChunkPosition::worldToChunkZ(worldCoordinate) == expectedChunk,
           "Z chunk conversion for " + std::to_string(worldCoordinate));

    expect(ChunkPosition::worldToLocalX(worldCoordinate) == expectedLocal,
           "X local conversion for " + std::to_string(worldCoordinate));
    expect(ChunkPosition::worldToLocalY(worldCoordinate) == expectedLocal,
           "Y local conversion for " + std::to_string(worldCoordinate));
    expect(ChunkPosition::worldToLocalZ(worldCoordinate) == expectedLocal,
           "Z local conversion for " + std::to_string(worldCoordinate));
}

bool chunksMatch(const Chunk& left, const Chunk& right)
{
    for (size_t index = 0; index < left.size(); ++index)
    {
        if (left.data()[index] != right.data()[index])
        {
            return false;
        }
    }
    return true;
}

void testNegativeChunkCoordinates()
{
    expectCoordinate(-1, -1, 15);
    expectCoordinate(-16, -1, 0);
    expectCoordinate(-17, -2, 15);
}

void testChunkSerializationRoundTrip()
{
    const std::string worldName = "ctest_chunk_round_trip";
    std::filesystem::remove_all(ChunkSerializer::getWorldPath(worldName));

    Chunk original;
    for (size_t index = 0; index < original.size(); ++index)
    {
        const auto type = static_cast<BlockType>(index % 6);
        original.data()[index] = Block(type);
    }

    expect(ChunkSerializer::saveChunk(worldName, -2, 1, -3, original),
           "Saving the round-trip chunk should succeed");

    Chunk loaded;
    loaded.fill(Block(BlockType::Leaves));
    expect(ChunkSerializer::loadChunk(worldName, -2, 1, -3, loaded),
           "Loading the round-trip chunk should succeed");
    expect(chunksMatch(original, loaded),
           "Loaded block data should exactly match saved block data");

    std::filesystem::remove_all(ChunkSerializer::getWorldPath(worldName));
}

void testFailedLoadDoesNotChangeDestination()
{
    const std::string worldName = "ctest_failed_chunk_load";
    std::filesystem::remove_all(ChunkSerializer::getWorldPath(worldName));

    Chunk destination;
    destination.fill(Block(BlockType::Wood));
    destination.markDirty();
    const Chunk expected = destination;

    expect(!ChunkSerializer::loadChunk(worldName, 4, 5, 6, destination),
           "Loading a missing chunk should fail");
    expect(chunksMatch(expected, destination) && destination.isDirty(),
           "A missing file must not change the destination chunk");

    Chunk saved;
    saved.fill(Block(BlockType::Stone));
    expect(ChunkSerializer::saveChunk(worldName, 4, 5, 6, saved),
           "Preparing a chunk file for corruption testing should succeed");
    std::filesystem::resize_file(
        ChunkSerializer::getChunkPath(worldName, 4, 5, 6), 20);

    expect(!ChunkSerializer::loadChunk(worldName, 4, 5, 6, destination),
           "Loading a truncated chunk should fail");
    expect(chunksMatch(expected, destination) && destination.isDirty(),
           "A truncated file must not partially overwrite the destination chunk");

    std::filesystem::remove_all(ChunkSerializer::getWorldPath(worldName));
}

void testWorldMetadataRoundTrip()
{
    const std::string worldName = "ctest_world_metadata";
    constexpr int expectedSeed = -123456789;
    std::filesystem::remove_all(WorldManager::getWorldPath(worldName));

    expect(WorldManager::createWorld(worldName, expectedSeed),
           "Creating a test world should succeed");

    WorldInfo info{};
    expect(WorldManager::loadWorldMetadata(worldName, info),
           "Loading test world metadata should succeed");
    expect(info.name == worldName, "Metadata should preserve the world name");
    expect(info.seed == expectedSeed, "Metadata should preserve a signed seed");

    std::filesystem::remove_all(WorldManager::getWorldPath(worldName));
}

void generateChunkAt(Chunk& chunk,
                     int chunkX,
                     int chunkY,
                     int chunkZ,
                     const PerlinNoise& noise,
                     int seed)
{
    generateProceduralTerrainChunk(chunk,
                                   chunkX * CHUNK_WIDTH,
                                   chunkY * CHUNK_HEIGHT,
                                   chunkZ * CHUNK_DEPTH,
                                   noise,
                                   seed);
}

void testSeededTerrainGeneration()
{
    constexpr int firstSeed = 12345;
    constexpr int secondSeed = -98765;
    const PerlinNoise firstNoise(firstSeed);
    const PerlinNoise matchingNoise(firstSeed);
    const PerlinNoise differentNoise(secondSeed);

    struct SamplePosition
    {
        int x;
        int y;
        int z;
    };

    constexpr std::array<SamplePosition, 3> positions{{
        {0, 0, 0},
        {3, 0, -2},
        {-4, 0, 5}
    }};

    bool differentSeedChangedTerrain = false;

    for (const SamplePosition& position : positions)
    {
        Chunk first;
        Chunk repeated;
        Chunk matching;
        Chunk different;

        generateChunkAt(first, position.x, position.y, position.z,
                        firstNoise, firstSeed);
        generateChunkAt(repeated, position.x, position.y, position.z,
                        firstNoise, firstSeed);
        generateChunkAt(matching, position.x, position.y, position.z,
                        matchingNoise, firstSeed);
        generateChunkAt(different, position.x, position.y, position.z,
                        differentNoise, secondSeed);

        expect(chunksMatch(first, repeated),
               "Repeated generation with one seed should be stable");
        expect(chunksMatch(first, matching),
               "Separate generators with the same seed should match");

        if (!chunksMatch(first, different))
        {
            differentSeedChangedTerrain = true;
        }
    }

    expect(differentSeedChangedTerrain,
           "Different seeds should change at least one sampled chunk");
}
}

int main()
{
    testNegativeChunkCoordinates();
    testChunkSerializationRoundTrip();
    testFailedLoadDoesNotChangeDestination();
    testWorldMetadataRoundTrip();
    testSeededTerrainGeneration();

    // CTest gives this executable a private working directory, so removing the
    // now-empty saves root cannot affect a player's real worlds.
    std::filesystem::remove_all(SAVES_DIR);

    if (g_failureCount == 0)
    {
        std::cout << "All VoxelCore tests passed.\n";
        return 0;
    }

    std::cerr << g_failureCount << " test assertion(s) failed.\n";
    return 1;
}
