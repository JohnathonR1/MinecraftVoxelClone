// =============================================================================
// EntityManager.cpp
// =============================================================================
// Implementation of the EntityManager class.
//
// This file implements the entity lifecycle management layer. Currently
// inert — no mobs, no AI, no spawning. The update and render loops
// simply iterate the entity vector and call the corresponding stub methods.
//
// Future extensions:
//   - Entity spawning (biome-based, time-based)
//   - Entity despawning (distance-based, death)
//   - Entity sorting (render order, update priority)
//   - Spatial partitioning (for efficient proximity queries)
// =============================================================================

#include "EntityManager.h"
#include "World.h"
#include "Renderer.h"
#include "TestMob.h"

#include <algorithm>
#include <iostream>

// =============================================================================
// Constructor
// =============================================================================

EntityManager::EntityManager(World& world, Renderer* renderer)
    : m_world(world)
    , m_renderer(renderer)
{
    std::cout << "[EntityManager] Initialized. No entities loaded." << std::endl;
}

// =============================================================================
// Entity Lifecycle
// =============================================================================

void EntityManager::addEntity(std::unique_ptr<Entity> entity)
{
    if (entity)
    {
        // Set the world reference so the entity can query terrain height
        entity->setWorld(&m_world);
        m_entities.push_back(std::move(entity));
    }
}

void EntityManager::clear()
{
    m_entities.clear();
}

// =============================================================================
// Per-Frame Update
// =============================================================================

void EntityManager::updateEntities(float deltaTime)
{
    // Build the read-only update context once per frame.
    // EntityManager does NOT interpret or modify this data —
    // it is purely a passthrough to all entities.
    EntityUpdateContext ctx;
    ctx.playerPosition = m_playerPosition;
    ctx.world = &m_world;
    ctx.playerDamageAccumulator = m_playerDamageAccumulator;

    // Iterate all entities and call their update method.
    // Each entity reads what it needs from ctx (or ignores it).
    for (auto& entity : m_entities)
    {
        entity->update(deltaTime, ctx);
    }

    // Remove entities only after every update has finished. Erasing during the
    // loop above could invalidate its iterator and skip entities or crash.
    std::erase_if(m_entities, [](const std::unique_ptr<Entity>& entity)
    {
        return entity->isRemovalRequested();
    });
}

// =============================================================================
// Per-Frame Render
// =============================================================================

void EntityManager::renderEntities()
{
    if (m_renderer == nullptr)
    {
        return;  // No renderer available
    }

    // Iterate all entities and render them using the generic virtual
    // getRenderPosition(). EntityManager does NOT type-check or cast —
    // each entity subclass provides its own render position and color.
    // Entity position = FEET on world surface (SINGLE invariant).
    // The renderer uses translate(position) which places the unit cube's
    // bottom at position.y. No offset is applied.
    for (auto& entity : m_entities)
    {
        glm::vec3 renderPos = entity->getRenderPosition();
        glm::vec3 color;

        switch (entity->getType())
        {
            case EntityType::TestMob:
                color = glm::vec3(1.0f, 0.2f, 0.2f);  // Red
                break;
            case EntityType::HostileMob:
                color = glm::vec3(0.2f, 1.0f, 0.2f);  // Green
                break;
            default:
                color = glm::vec3(1.0f, 1.0f, 1.0f);  // White fallback
                break;
        }

        m_renderer->renderEntity(renderPos, color);
    }
}
