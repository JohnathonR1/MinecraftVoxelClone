# Minecraft Clone Project Instructions

This is a Minecraft-inspired voxel game project. The goal is to build the game slowly and correctly, one small feature at a time.

## Main development rules

- Do not rewrite large systems unless specifically asked.
- Prefer small, readable changes over clever rewrites.
- Preserve the current architecture unless there is a clear reason to change it.
- Before editing code, inspect the relevant files and explain the intended change.
- After editing code, summarize exactly what changed and which files were modified.
- Do not add future systems unless explicitly requested.
- Do not add crafting, combat, durability, mobs, biomes, multiplayer, or save/load unless the current task asks for it.
- Keep features modular so they can be expanded later.

## Gameplay design rules

- Blocks, tools, and items should eventually be able to share the same inventory/hotbar system.
- The hotbar should support stackable blocks and non-stackable tools.
- Mining should stay simple at first: hold to break, then later expand into block hardness, tool speed, and drops.
- Avoid adding durability until the tool system works cleanly.
- Avoid adding crafting until inventory and item definitions are stable.

## Code quality rules

- Use clear names.
- Avoid duplicate logic.
- Keep data definitions separate from gameplay logic where reasonable.
- Add comments only where they make confusing logic easier to understand.
- Do not introduce unnecessary dependencies.
- Run the existing build/test/start command after changes when possible.
- Comment code so that a beginner could understand it

## Task workflow

For each task:
1. Read this file first.
2. Inspect the relevant project files.
3. Make the smallest complete change.
4. Run or explain the correct test/build command.
5. Summarize the result.


## Response structure
- Explain what you're doing in detail and why you're doing it. Explain how the code actually works like I am a beginner programmer/dev.