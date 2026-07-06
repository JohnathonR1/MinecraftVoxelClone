// =============================================================================
// MiningSystem.h
// =============================================================================
// Purpose: SINGLE canonical source for all mining time calculations.
//
// This system is the ONLY place where mining math exists. It is responsible
// for computing effective break times by combining block hardness with tool
// speed multipliers.
//
// Architecture boundaries:
//   - MiningSystem depends on: Block.h (block types, getBlockBreakTime)
//                               Tool.h (Tool struct, ToolType)
//   - MiningSystem is depended on by: main.cpp (game loop)
//   - MiningSystem does NOT depend on: World, Renderer, Input, Camera, UI
//
// Design guarantees:
//   - Exactly ONE mining formula exists in the entire project
//   - No system outside MiningSystem can modify break time
//   - Tool scaling is centralized here
//   - Block hardness is centralized here
//   - No UI/render logic influences timing
// =============================================================================

#pragma once

#include "Block.h"
#include "Tool.h"

// =============================================================================
// Mining Time Calculation (SINGLE SOURCE OF TRUTH)
// =============================================================================

/**
 * @brief Compute the effective time (in seconds) to break a block with a tool.
 *
 * This is the SINGLE canonical function for all mining time calculations.
 * No other code in the project should compute break time independently.
 *
 * Formula:
 *   effectiveTime = getBlockBreakTime(block) / toolMultiplier
 *
 * Where:
 *   - getBlockBreakTime(block) returns the base hardness of the block
 *   - toolMultiplier = pow(tool.speed, 1.4f) for tools, 1.0f for hand
 *   - The pow(1.4f) curve exaggerates tool differences for perceptible feel
 *
 * @param block The block type being mined.
 * @param tool  The tool being used (ToolType::None = hand).
 * @return float Effective mining time in seconds. 0.0f means instant.
 */
float getEffectiveMiningTime(BlockType block, const Tool& tool);

// =============================================================================
// Debug Helper
// =============================================================================

/**
 * @brief Convert a ToolType to a human-readable string.
 *
 * Used for debug logging during mining operations.
 *
 * @param type The ToolType to convert.
 * @return const char* String representation (e.g., "Pickaxe", "Shovel", "Axe").
 */
const char* toolTypeToString(ToolType type);
