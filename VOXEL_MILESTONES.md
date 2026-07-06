# Voxel Engine Roadmap

## ✅ Phase 1 — Core World (DONE)
- [x] Chunk generation system
- [x] Greedy meshing system
- [x] Texture atlas rendering
- [x] Basic block types (Stone, Dirt, Grass, Wood, Leaves)
- [x] Player movement + camera
- [x] Block breaking (hold-to-break)
- [x] Block placement system
- [x] Block hotbar / selection UI (9-slot bar + scroll wheel)

## ✅ Phase 2 — World Polish (DONE)
- [x] Proper leaves rendering (non-solid leaf blocks / transparency)
- [x] Better terrain variation (biomes v1)
- [x] Water block implementation
- [x] Basic lighting improvements (ambient + directional)
- [x] Fix/clean debug logging system

## ✅ Phase 3 — Interaction Systems (DONE)
- [x] Hold-to-break mechanic (replace instant break)
- [x] Block break visual feedback (crack overlay or animation)
- [x] Inventory system (minimal)
- [x] Hotbar UI (9-slot simple bar)

## ✅ Phase 4 — World Life (Entity Foundation) (DONE)
- [x] Entity system foundation (Entity base class with position, velocity, AABB)
- [x] EntityManager with update/render lifecycle
- [x] Integration into main loop (update after player/world, render after world)
- [x] Read-only world queries for entity physics/collision
- [x] No behavioral logic — pure scaffolding

## ⬜ Phase 5 — Hostile Mobs
- [ ] Hostile mob base AI
- [ ] Zombie-like enemy
- [ ] Day/night cycle
- [ ] Mob spawning rules (night-only)

## ⬜ Phase 6 — Content Expansion
- [ ] More blocks (sand, gravel, ores)
- [ ] Mining progression loop
- [ ] Basic crafting system
- [ ] Tools (pickaxe, axe)

## ⬜ Phase 7 — "Early Minecraft-Like" State Target
- [ ] Fully playable survival loop
- [ ] Animals + mobs working
- [ ] Mining → crafting → survival loop
- [ ] Stable performance
- [ ] No debug spam

## ⬜ Phase 8 — Final Review
- [ ] Identify systems worth refactoring
- [ ] Decide whether to expand or polish
- [ ] Performance optimization pass

---

## Architecture Decisions

### World ↔ Renderer Decoupling (Completed)
- `World::render()` removed — World no longer depends on Renderer or Camera
- World exposes `getMeshes()` returning `const std::unordered_map<ChunkPosition, ChunkMesh>&`
- Main loop iterates meshes directly and calls `Renderer::renderMesh()`
- Behind-camera culling logic moved inline to main.cpp
- Reduces coupling, makes World testable without OpenGL context

### Entity System Foundation (Completed)
- `Entity` base class with position, velocity, AABB half-extents
- `EntityManager` with `updateEntities()` and `renderEntities()` lifecycle
- Integrated into main loop: entity update after player/world, entity render after world chunks
- Read-only world queries via `World::isBlockSolidAt()`
- Currently inert — no mobs, no AI, no spawning
- Ready for mob implementation in Phase 5
