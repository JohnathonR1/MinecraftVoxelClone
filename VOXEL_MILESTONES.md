# Voxel Engine Roadmap

This document tracks the current development state of the voxel engine.

Rules:

* Mark an item `[x]` only when it is implemented, builds cleanly, and has been tested in-game.
* Mark an item `[~]` when partially implemented or needing verification.
* Mark an item `[ ]` when not implemented.
* Codex/Cline should read this file before planning major feature work.

---

# ✅ Phase 1 — Core World Foundation

## World / Chunks / Rendering

* [x] Chunk generation system
* [x] Dynamic chunk streaming
* [x] Greedy meshing system
* [x] Texture atlas rendering
* [x] Basic block types: Stone, Dirt, Grass, Wood, Leaves
* [x] Procedural terrain generation
* [x] Tree generation
* [x] Proper bark texture for wood trunks
* [x] Dedicated leaves texture
* [x] Transparent / cutout-style leaves rendering
* [x] World save/load system
* [x] Player position persistence
* [x] WorldManager world discovery / creation / metadata flow
* [x] World metadata save/load and last-played tracking

## Player / Camera / Input

* [x] Player movement and camera
* [x] Mouse look
* [x] Jumping / gravity / collision against blocks
* [x] Player physics and collision layer
* [x] Camera bob visual offset layer
* [x] Raycast block targeting
* [x] Wireframe target highlight around the block being looked at
* [x] InputManager supports keyboard, mouse buttons, and scroll wheel

## Debug / Stability

* [~] Major runtime debug spam cleaned up
* [x] Startup/load logs remain
* [~] Build currently succeeds with 0 errors

---

# ✅ Phase 2 — Block Interaction / Hotbar / Tools

## Mining and Placement

* [x] Hold-to-break mining system
* [x] Mining progress bar above hotbar
* [x] Mining resets when player releases mouse
* [x] Mining resets when player looks away / target changes
* [x] Block placement system
* [x] Blocks cannot be placed inside player AABB
* [x] Entities intentionally do not block placement

## Hotbar

* [x] 9-slot hotbar UI
* [x] Number keys 1–9 select slots
* [x] Scroll wheel changes slots
* [x] Hotbar icons render for block slots
* [x] Tool slots are visually distinct
* [x] Selected slot highlight works

## Tool System

* [x] ToolType and Tool data model
* [x] Tools can exist in hotbar slots
* [x] Tool slots do not place blocks
* [x] Tools affect mining speed
* [x] Tool speed curve added for more noticeable mining differences
* [x] Mining math centralized in `MiningSystem`
* [x] `Tool.h` is data-only
* [x] `MiningSystem.h/.cpp` owns mining timing logic

## Gameplay Orchestration / HUD

* [x] GameController gameplay orchestrator exists
* [~] `main.cpp` still contains inline gameplay-loop logic alongside `GameController`
* [x] Crosshair renderer
* [x] Face highlight renderer
* [x] Target wireframe renderer
* [x] FPS / stats display
* [x] Health HUD v1 implemented as a simple health bar
* [x] Renderer has a `renderHealthBar(currentHealth, maxHealth)` style helper
* [x] Health bar uses the existing overlay / HUD rendering path
* [x] Health bar fill is based on `currentHealth / maxHealth`, clamped from 0 to 1
* [x] Health bar visually decreases as HostileMob damages the player
* [x] Health bar is correctly positioned near the top-left HUD area and no longer appears too far toward the middle-left
* [x] Health bar does not overlap the crosshair, hotbar, or mining progress bar
* [x] Player health is still owned in `main.cpp`
* [x] Ghost block renderer
* [x] Tool debug display
* [x] HUD / overlay renderers exist as a cohesive UI layer

---

# ✅ Phase 3 — Architecture Cleanup / Decoupling

## World / Renderer Decoupling

* [x] World no longer owns rendering behavior
* [x] Main loop renders world meshes through Renderer
* [x] Renderer does not own gameplay logic
* [x] World remains the source of truth for block data

## Entity Coordinate Contract

* [x] Entity position convention locked: entity position = feet / bottom contact point
* [x] World surface query returns surface Y, not block base Y
* [x] Entity rendering uses raw entity position consistently
* [x] Entity debug rendering treats entity position as bottom-center
* [x] Removed vertical bob / offset hacks from TestMob
* [x] TestMob converted into a debug entity
* [x] TestMob defaults to static mode

## World Occupancy Contract

* [x] Blocks define world occupancy
* [x] Entities are ignored by block placement
* [x] Player AABB is the only non-block placement blocker
* [x] Raycast logic uses blocks only

---

# ✅ Phase 4 — Entity System Foundation

## Entity Core

* [x] Entity base class
* [x] Entity position / velocity / AABB half-extents
* [x] EntityManager with update/render lifecycle
* [x] EntityUpdateContext added
* [x] Entity update receives read-only context
* [x] EntityManager remains generic and does not cast to specific entity subclasses
* [x] Entity rendering uses generic `getRenderPosition()`
* [x] Entity system integrated into main loop
* [x] Entity rendering pipeline is implemented via Renderer

## Debug Entity

* [x] TestMob exists as debug entity
* [x] TestMob no longer contains hidden AI by default
* [x] TestMob does not affect world logic

---

# ✅ Repository / Build / Test / Seed Foundation

## Reproducible Build Foundation

* [x] Dependencies are declared in `vcpkg.json` with a pinned vcpkg baseline
* [x] Windows Visual Studio 2022 x64 configure, Debug, Release, and test presets are tracked in `CMakePresets.json`
* [x] CMake reads the vcpkg toolchain through `VCPKG_ROOT` instead of a workstation-specific project path
* [x] `README.md` documents prerequisites and the configure, build, test, and run commands
* [x] Generated executables, DLLs, build trees, and vcpkg-installed packages are excluded from source control
* [x] Obsolete path-bound helper scripts, the duplicate root renderer, and tracked build outputs were removed

## CPU-Only Core Tests and Windows CI

* [x] CPU-only chunk data, generation, serialization, and world metadata code is built as the internal `VoxelCore` library
* [x] The game executable and the headless test executable both link to `VoxelCore`
* [x] CTest runs the core regression suite without creating an OpenGL window
* [x] Tests cover negative chunk/local coordinate conversion, chunk serialization round trips, failed-load safety, and signed world metadata seeds
* [x] A Windows GitHub Actions workflow configures with the CMake preset, builds Release, and runs CTest

## World Metadata and Seed Generation

* [x] `WorldManager` is the sole owner of the `world.meta` format and metadata path
* [x] `ChunkSerializer` remains responsible for chunk files and player data
* [x] The selected or loaded world seed is stored by `World` and passed into new chunk generation
* [x] One reusable world-owned Perlin noise generator provides seeded terrain generation
* [x] Tree-placement hashing uses the selected world seed instead of a compile-time global seed
* [x] Both direct chunk creation and streamed chunk creation use the world-owned seed
* [x] Seed regression tests prove that equal seeds match, repeated generation is stable, and different seeds change sampled terrain

## Verification Status

* [x] Local Debug configure and build completed successfully on the integrated branch
* [x] Local CTest passed 1/1 headless test target
* [x] The real GLFW/OpenGL game window launched successfully from the Debug executable
* [~] Manual in-window gameplay verification by the user is still pending, including world creation/reload, terrain consistency, chunk streaming, and normal interaction checks

---

# 🟨 Phase 5 — Hostile Mob v1

## HostileMob v1 — Detection + Pursuit

* [x] HostileMob class exists
* [x] HostileMob detects player within radius
* [x] HostileMob moves toward player on XZ plane
* [x] HostileMob stays grounded using world surface query
* [x] HostileMob has no combat, health, damage, spawning, or pathfinding yet

## HostileMob v1.1 — Basic Collision

* [x] HostileMob no longer walks through solid blocks in simple cases
* [x] HostileMob uses AABB footprint checks before XZ movement
* [x] Player-placed blocks are respected by HostileMob movement
* [x] Ground block below mob is not incorrectly treated as a wall
* [x] HostileMob can chase the player on clear terrain
* [x] HostileMob stops when blocked by solid blocks
* [~] Collision is simple stop-on-block behavior, not full pathfinding or sliding

## HostileMob v1.1.2 - Spawn / Movement Stability

* [x] HostileMob spawn/movement validation uses the final candidate feet position instead of validating old Y and snapping afterward
* [x] HostileMob collision/body size is aligned with the rendered 1x1x1 debug cube
* [x] Entity rendering treats entity `m_position` as bottom-center, matching the entity coordinate contract
* [x] HostileMob visual position now matches its collision body
* [x] HostileMob safe spawn is improved and validates body space above the surface/feet position
* [x] HostileMob has a zero-distance guard to prevent invalid movement when reaching the player
* [~] HostileMob rejects upward movement during chase, so it does not climb blocks or terrain steps yet
* [~] Ledge and terrain-height behavior is still basic

## HostileMob v1.2 - Contact Detection

* [x] HostileMob has internal contact state via `m_inContactRange`
* [x] HostileMob detects contact using horizontal XZ distance between mob feet-center and player feet-center
* [x] Contact threshold is currently `0.8f`
* [x] When in contact range, HostileMob stops moving farther into the player and avoids normalizing near-zero direction vectors
* [x] Temporary contact logs were removed after validation
* [x] Contact detection is still based on simple horizontal range checks, not attack resolution
* [~] No knockback yet
* [~] No combat UI, sound, animation, pathfinding, spawning, or persistence yet

## HostileMob v1.3 — Combat Stub

* [x] Player health stub exists in `main.cpp`
* [x] Player starts with 5 health for temporary combat/death testing
* [x] HostileMob requests contact damage through `EntityUpdateContext`
* [x] EntityManager stays generic and only forwards the damage accumulator
* [x] HostileMob does not directly modify player health
* [x] HostileMob deals 1 damage on a 1-second cooldown while in contact range
* [x] `main.cpp` applies accumulated damage after entity updates
* [x] Health clamps at 0
* [x] Temporary contact logs were removed
* [x] Player death state exists in `main.cpp`
* [x] When player health reaches 0, the game enters a dead state
* [x] `[PLAYER DOWN] health reached 0` prints once
* [x] Further damage application is ignored while dead
* [x] Movement, jump, and mouse-look updates are blocked while dead
* [x] Pressing `R` while dead respawns the player
* [x] Respawn restores health to 5/5 while the temporary testing value is active
* [x] Respawn uses the existing safe spawn helper
* [x] `PlayerController::resetForRespawn()` resets camera/player position and clears velocity, movement input, grounded state, and bob state
* [x] Health HUD refills after respawn because `playerHealth` is reset
* [x] Death/Respawn HUD Prompt v1 is implemented
* [x] Prompt appears only when `playerDead == true`
* [x] Prompt disappears after pressing `R` to respawn
* [x] Renderer draws a simple semi-transparent dark panel with a blocky 5x7 red `R`
* [x] The `R` is centered inside the panel and fully contained by the panel
* [ ] No full text system, menu, animation, sound, particles, item loss, health persistence, armor, hunger, mob health, pathfinding, spawning system, or entity persistence yet

---

# ⬜ Phase 6 — World Life / Spawning

## Mob Spawning

* [ ] Manual spawn cleanup
* [ ] Basic spawn manager
* [ ] Spawn hostile mobs near player under simple conditions
* [ ] Limit number of active mobs
* [ ] Prevent spawn spam
* [ ] Entity persistence still not implemented

## Day / Night

* [ ] Day/night cycle
* [ ] Time-of-day value
* [ ] Night-only hostile spawning
* [ ] Lighting/sky visual change if supported

---

# ⬜ Phase 7 — Content Expansion

## Blocks and Resources

* [ ] Sand
* [ ] Gravel
* [ ] Coal ore equivalent
* [ ] Iron ore equivalent
* [ ] Ore generation
* [ ] Basic cave generation

## Crafting / Inventory

* [~] Hotbar exists
* [ ] Full inventory UI
* [ ] Stack counts
* [ ] Item pickup system
* [ ] Basic crafting recipes
* [ ] Crafting UI

## Tools Progression

* [x] Tool data model exists
* [x] Tool mining speed affects break time
* [ ] Tool durability
* [ ] Tool tiers tied to crafting/resources
* [ ] Correct tool effectiveness by block category

---

# ⬜ Phase 8 — Early Minecraft-Like Survival Target

Goal: get close to an early Minecraft-style survival loop.

* [ ] Mine resources
* [ ] Collect items
* [ ] Craft basic tools
* [ ] Hostile mobs threaten player
* [ ] Player can take damage and die
* [ ] Basic day/night survival loop
* [ ] Basic animal/passive mob system
* [ ] Stable performance
* [ ] No debug spam during normal gameplay

---

# ⬜ Phase 9 — Final Review

When the early survival loop is playable:

* [ ] Evaluate fun factor
* [ ] Evaluate performance
* [ ] Evaluate architecture stability
* [ ] Identify systems worth refactoring
* [ ] Decide whether to expand, polish, or restart architecture

---

# Architecture Decisions

## World ↔ Renderer Decoupling

* `World::render()` removed.
* World does not depend on Renderer or Camera.
* World exposes chunk mesh data.
* Main loop handles rendering orchestration.
* Renderer remains visual-only.

## Entity System Contract

* Entity position = feet / bottom contact point.
* World surface query returns surface Y.
* Renderer places entity cube bottom at entity position.
* No hidden Y offsets.
* No bobbing used to hide grounding problems.

## Entity Update Context

* EntityManager builds `EntityUpdateContext`.
* Entities receive read-only context during update.
* EntityManager remains generic.
* Entity behavior lives inside subclasses.

## World Occupancy Rule

* Blocks define world occupancy.
* Entities do not block placement.
* Entities do not affect raycast selection.
* Player AABB blocks placement into the player only.

## Mining System Contract

* `Tool.h` is data-only.
* `MiningSystem` owns all mining timing logic.
* Main loop calls `MiningSystem`; it does not perform mining math directly.
* World does not know about tools.
* Renderer does not know about mining logic.

## Current Architecture Notes

* `main.cpp` still owns significant gameplay-loop logic.
* `GameController` exists, but it is not yet the sole gameplay orchestrator.
* Entities are not persisted.
* HostileMob is manually spawned on startup.
* HostileMob collision is simple stop-on-block behavior, not pathfinding.
* HostileMob has no pathfinding; if a block or wall is between the mob and the player, the mob runs into it and gets stuck.
* HostileMob currently rejects upward movement during chase; proper step-up behavior is not implemented yet.
* Entities can still be visually hidden if blocks are placed inside them.

## Current Known Limitations

* Full inventory, item drops, crafting, health, and damage systems are not implemented yet.
* Player health is currently a temporary local stub and does not persist.
* Player health is temporarily set to 5 for faster combat/death testing and should be restored or reviewed later.
* Death/respawn feedback includes a simple symbolic HUD prompt rather than real text.
* The respawn prompt is still minimal and not a full death screen.
* Health UI is a simple bar, not hearts.
* HostileMob still has no health, pathfinding, spawning system, or persistence.
* HostileMob is still dumb and gets blocked by walls/placed blocks rather than navigating around them.
* HostileMob is still manually spawned on startup.
* Entities are still not persisted.
