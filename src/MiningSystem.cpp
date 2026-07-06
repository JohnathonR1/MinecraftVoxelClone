// =============================================================================
// MiningSystem.cpp
// =============================================================================
// Purpose: Implementation of the SINGLE canonical mining time function.
//
// This file contains the ONLY mining formula in the entire project.
// All break time calculations flow through getEffectiveMiningTime().
//
// The formula is:
//   effectiveTime = getBlockBreakTime(block) / toolMultiplier
//
// Where toolMultiplier = pow(tool.speed, 1.4f) for tools, 1.0f for hand.
// The pow(1.4f) curve exaggerates tool differences for perceptible feel.
// =============================================================================

#include "MiningSystem.h"
#include "Block.h"
#include "Tool.h"

#include <cmath>

// =============================================================================
// getEffectiveMiningTime
// =============================================================================

float getEffectiveMiningTime(BlockType block, const Tool& tool)
{
    float base = getBlockBreakTime(block);
    if (base <= 0.0f) return 0.0f;  // Instant break (Air, etc.)

    float toolMultiplier = 1.0f;
    if (tool.type != ToolType::None)
    {
        // Non-linear perception curve: pow(speed, 1.4f) exaggerates
        // differences so the player can clearly feel tool distinctions.
        // e.g. 2.0->2.6, 2.5->3.5, 3.0->4.7, 4.0->7.0, 4.5->8.3, 5.0->9.5
        toolMultiplier = std::pow(tool.speed, 1.4f);
    }

    return base / toolMultiplier;
}

// =============================================================================
// toolTypeToString
// =============================================================================

const char* toolTypeToString(ToolType type)
{
    switch (type)
    {
        case ToolType::Pickaxe: return "Pickaxe";
        case ToolType::Shovel:  return "Shovel";
        case ToolType::Axe:     return "Axe";
        default:                return "Hand";
    }
}
