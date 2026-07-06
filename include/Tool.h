// =============================================================================
// Tool.h
// =============================================================================
// Purpose: Defines the Tool system data model for the voxel engine.
//
// This file provides:
//   1. ToolType enum  - Identifies what kind of tool (Pickaxe, Shovel, Axe)
//   2. Tool struct    - Data-only tool representation (speed, tier, type)
//   3. HotbarSlot     - Unified slot that can hold a BlockType OR a Tool
//
// Design principles:
//   - Tools are DATA-ONLY. No virtual methods, no inheritance, no behavior.
//   - Tool logic is limited to: break time multiplier in main.cpp.
//   - Future expansion (durability, enchantments) adds fields to Tool struct.
//   - HotbarSlot uses a tagged union to keep memory small (2 bytes per slot).
//
// Anti-coupling rules:
//   - World, Entity, Renderer, Camera, PlayerController MUST NOT depend on Tool.h
//   - Only main.cpp and the hotbar rendering code include this file.
// =============================================================================

#pragma once

#include <cstdint>
#include "Block.h"

// =============================================================================
// ToolType Enum
// =============================================================================

/**
 * @brief Identifies the type of tool.
 *
 * None = hand/fist (no tool equipped).
 */
enum class ToolType : uint8_t
{
    None    = 0,  ///< Hand / fist — no tool
    Pickaxe = 1,  ///< Pickaxe — effective against stone-type blocks
    Shovel  = 2,  ///< Shovel — effective against dirt-type blocks
    Axe     = 3   ///< Axe — effective against wood-type blocks
};

// =============================================================================
// Tool Struct
// =============================================================================

/**
 * @brief Data-only representation of a tool.
 *
 * A Tool has:
 *   - type:  What kind of tool (Pickaxe, Shovel, Axe, None)
 *   - speed: Mining speed multiplier (1.0f = hand speed, 2.0f = 2x faster)
 *   - tier:  Material tier (0=hand, 1=wood, 2=stone, 3=iron, etc.)
 *
 * Future fields (not yet implemented):
 *   - durability / maxDurability
 *   - enchantmentFlags
 */
struct Tool
{
    ToolType type  = ToolType::None;  ///< Tool type identifier
    float    speed = 1.0f;            ///< Mining speed multiplier
    int      tier  = 0;               ///< Material tier (0=hand, 1=wood, ...)
};

// =============================================================================
// Default Tool Constants
// =============================================================================

namespace ToolDefaults
{
    constexpr Tool HAND           = { ToolType::None,    1.0f, 0 };
    constexpr Tool WOOD_PICKAXE   = { ToolType::Pickaxe, 2.0f, 1 };
    constexpr Tool STONE_PICKAXE  = { ToolType::Pickaxe, 4.0f, 2 };
    constexpr Tool IRON_PICKAXE   = { ToolType::Pickaxe, 6.0f, 3 };
    constexpr Tool WOOD_SHOVEL    = { ToolType::Shovel,  2.5f, 1 };
    constexpr Tool STONE_SHOVEL   = { ToolType::Shovel,  4.5f, 2 };
    constexpr Tool WOOD_AXE       = { ToolType::Axe,     3.0f, 1 };
    constexpr Tool STONE_AXE      = { ToolType::Axe,     5.0f, 2 };
}

// =============================================================================
// HotbarSlot — Unified Slot Type
// =============================================================================

/**
 * @brief A single hotbar slot that can hold either a BlockType or a Tool.
 *
 * Uses a tagged union to keep memory small (2 bytes per slot):
 *   - 1 byte for the type tag (SlotType)
 *   - 1 byte for block type OR tool type (overlapping union)
 *
 * The speed and tier for tools are stored separately in the ToolDefaults
 * namespace and looked up by ToolType when needed.
 */
struct HotbarSlot
{
    /**
     * @brief Discriminator for the slot contents.
     */
    enum class SlotType : uint8_t
    {
        Block,  ///< Slot holds a BlockType
        Tool    ///< Slot holds a Tool (look up by ToolType)
    };

    SlotType  type;   ///< What this slot contains
    uint8_t   data;   ///< BlockType value OR ToolType value (cast as needed)

    /**
     * @brief Construct a Block-type slot.
     */
    static HotbarSlot block(BlockType bt)
    {
        HotbarSlot s;
        s.type = SlotType::Block;
        s.data = static_cast<uint8_t>(bt);
        return s;
    }

    /**
     * @brief Construct a Tool-type slot.
     */
    static HotbarSlot tool(ToolType tt)
    {
        HotbarSlot s;
        s.type = SlotType::Tool;
        s.data = static_cast<uint8_t>(tt);
        return s;
    }

    /**
     * @brief Get the BlockType if this is a block slot.
     */
    BlockType getBlock() const
    {
        return static_cast<BlockType>(data);
    }

    /**
     * @brief Get the ToolType if this is a tool slot.
     */
    ToolType getToolType() const
    {
        return static_cast<ToolType>(data);
    }

    /**
     * @brief Get the full Tool struct (looks up defaults by ToolType).
     */
    Tool getTool() const
    {
        switch (getToolType())
        {
            case ToolType::Pickaxe: return ToolDefaults::WOOD_PICKAXE;
            case ToolType::Shovel:  return ToolDefaults::WOOD_SHOVEL;
            case ToolType::Axe:     return ToolDefaults::WOOD_AXE;
            default:                return ToolDefaults::HAND;
        }
    }
};

