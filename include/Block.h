// =============================================================================
// Block.h
// =============================================================================
// Purpose: Defines the BlockType enum and Block struct used throughout the
//          voxel engine.
//
// This file provides:
//   1. BlockType enum - Identifies what kind of block a position contains
//   2. Block struct   - Lightweight data container for a single block
//   3. IsSolid()      - Helper function for block type queries
//
// Why these types exist:
//   - BlockType: A clean enumeration of all block types in the game world.
//     Using an enum instead of raw integers makes the code self-documenting
//     and type-safe. New block types can be added here without changing
//     any other code.
//
//   - Block struct: Each position in a chunk stores one Block. The struct
//     is intentionally minimal (just a BlockType) to keep memory usage low.
//     A 16x16x16 chunk with 4096 blocks uses only 4096 bytes for block data.
//     Additional properties (light, metadata) can be added later as needed.
//
//   - IsSolid(): A simple query function that checks if a block type is
//     solid (opaque, collidable) or passable (like air). This is used by
//     mesh generation (to skip hidden faces), physics (collision detection),
//     and pathfinding.
//
// Memory layout:
//   Block is a single byte (uint8_t) containing the BlockType enum value.
//   This makes it trivially copyable and efficient to store in arrays.
// =============================================================================

#pragma once

#include <cstdint>
#include <iostream>

// =============================================================================
// BlockType Enum
// =============================================================================

/**
 * @brief Enumeration of all block types in the voxel world.
 *
 * Each value represents a distinct type of block. The enum is backed by
 * uint8_t to keep memory usage minimal (1 byte per block).
 *
 * Naming convention: PascalCase for enum values, matching the block names
 * used in Minecraft-style games.
 */
enum class BlockType : uint8_t
{
    Air    = 0,  ///< Empty space - no block, transparent, not solid
    Grass  = 1,  ///< Grass block - green top, dirt sides/bottom
    Dirt   = 2,  ///< Dirt block - brown, found below grass layer
    Stone  = 3,  ///< Stone block - gray, found below dirt layer
    Wood   = 4,  ///< Wood block - tree trunk
    Leaves = 5   ///< Leaves block - tree foliage
};

// =============================================================================
// Block Struct
// =============================================================================

/**
 * @brief Represents a single block in the voxel world.
 *
 * A Block is a lightweight value type that stores its type. The struct
 * is designed to be small (1 byte) and efficient to copy, compare, and
 * store in contiguous arrays.
 *
 * Usage:
 *   Block airBlock;                    // Default: Air
 *   Block stoneBlock(BlockType::Stone); // Stone block
 *   if (block.isSolid()) { ... }        // Check if solid
 */
struct Block
{
    /**
     * @brief The type of this block.
     *
     * Default is BlockType::Air, which means an uninitialized Block
     * represents empty space.
     */
    BlockType type = BlockType::Air;

    /**
     * @brief Construct a new Block with the given type.
     *
     * @param blockType The type of block to create (default: Air).
     */
    constexpr Block(BlockType blockType = BlockType::Air) noexcept
        : type(blockType)
    {
    }

    /**
     * @brief Check if this block is solid (opaque and collidable).
     *
     * Solid blocks are:
     *   - Grass, Dirt, Stone
     *
     * Non-solid blocks are:
     *   - Air
     *
     * @return true if the block type is solid.
     * @return false if the block type is not solid (e.g., Air).
     */
    constexpr bool isSolid() const noexcept
    {
        return type != BlockType::Air;
    }

    /**
     * @brief Equality comparison for blocks.
     *
     * Two blocks are equal if they have the same type.
     *
     * @param other The other block to compare with.
     * @return true if both blocks have the same type.
     */
    constexpr bool operator==(const Block& other) const noexcept
    {
        return type == other.type;
    }

    /**
     * @brief Inequality comparison for blocks.
     *
     * @param other The other block to compare with.
     * @return true if the blocks have different types.
     */
    constexpr bool operator!=(const Block& other) const noexcept
    {
        return type != other.type;
    }
};

// =============================================================================
// Free Functions
// =============================================================================

/**
 * @brief Convert a BlockType to a human-readable string.
 *
 * Useful for debugging and console output.
 *
 * @param type The block type to convert.
 * @return const char* A string representation of the block type.
 */
inline constexpr const char* blockTypeToString(BlockType type) noexcept
{
    switch (type)
    {
        case BlockType::Air:    return "Air";
        case BlockType::Grass:  return "Grass";
        case BlockType::Dirt:   return "Dirt";
        case BlockType::Stone:  return "Stone";
        case BlockType::Wood:   return "Wood";
        case BlockType::Leaves: return "Leaves";
        default:                return "Unknown";
    }
}

/**
 * @brief Stream insertion operator for BlockType.
 *
 * Allows printing BlockType values directly to output streams:
 *   std::cout << "Block: " << BlockType::Stone << std::endl;
 *
 * @param os  The output stream.
 * @param type The block type to print.
 * @return std::ostream& The output stream (for chaining).
 */
inline std::ostream& operator<<(std::ostream& os, BlockType type)
{
    os << blockTypeToString(type);
    return os;
}

/**
 * @brief Stream insertion operator for Block.
 *
 * Allows printing Block values directly to output streams:
 *   std::cout << "Block: " << myBlock << std::endl;
 *
 * @param os    The output stream.
 * @param block The block to print.
 * @return std::ostream& The output stream (for chaining).
 */
inline std::ostream& operator<<(std::ostream& os, const Block& block)
{
    os << blockTypeToString(block.type);
    return os;
}

/**
 * @brief Get the time (in seconds) required to break a block of the given type.
 *
 * Break times are balanced for a simple survival feel:
 *   - Leaves:  0.15s (very fast — punch through foliage)
 *   - Dirt:    0.30s (medium — quick dig)
 *   - Grass:   0.30s (medium — same as dirt)
 *   - Wood:    0.60s (slower — tree trunks take effort)
 *   - Stone:   0.90s (slowest — requires patience)
 *   - Air:     0.00s (instant — not breakable)
 *
 * @param type The block type to query.
 * @return float Break time in seconds. 0.0f means instant / not breakable.
 */
inline constexpr float getBlockBreakTime(BlockType type) noexcept
{
    switch (type)
    {
        case BlockType::Leaves: return 0.15f;
        case BlockType::Dirt:   return 0.30f;
        case BlockType::Grass:  return 0.30f;
        case BlockType::Wood:   return 0.60f;
        case BlockType::Stone:  return 0.90f;
        default:                return 0.00f;  // Air = instant
    }
}
