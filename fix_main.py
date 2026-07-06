# Read the existing file
with open(r'c:\Everything\CodeProjects\Minecraft\src\main.cpp', 'r') as f:
    existing = f.read()

# The file ends with "bounding box. If \n" - we need to replace the last line
# and add the rest. Let's find the last occurrence of "bounding box. If"
idx = existing.rfind("bounding box. If")
if idx >= 0:
    # Truncate at that point
    existing = existing[:idx]

# Now append the complete ending
rest = """bounding box. If so, cancel the placement to prevent self-trapping.
                    int placeX = selectedBlock.adjacentPosition.x;
                    int placeY = selectedBlock.adjacentPosition.y;
                    int placeZ = selectedBlock.adjacentPosition.z;

                    glm::vec3 currentPlayerFeet = playerController.getFeetPosition();
                    constexpr glm::vec3 PLAYER_HALF_EXTENTS(0.3f, 0.9f, 0.3f);

                    if (!blockIntersectsPlayer(currentPlayerFeet, PLAYER_HALF_EXTENTS, placeX, placeY, placeZ))
                    {
                        world.setBlock(placeX, placeY, placeZ, BlockType::Stone);
                    }
                    else
                    {
                        std::cout << "[SAFETY] Blocked placement at (" << placeX << ", " << placeY << ", " << placeZ
                                  << ") - would intersect player!" << std::endl;
                    }
                }
            }
        }

        // =====================================================================
        // PHASE 7: Rendering
        // =====================================================================
        // Render all chunk meshes using the camera's view and projection matrices.
        // The renderer handles shader binding, uniform uploads, and draw calls.
        int windowWidth, windowHeight;
        window->getSize(windowWidth, windowHeight);
        float aspectRatio = static_cast<float>(windowWidth) / static_cast<float>(windowHeight);

        renderer.beginFrame();
        renderer.render(world, camera.getViewMatrix(), camera.getProjectionMatrix(aspectRatio));
        renderer.endFrame();

        // =====================================================================
        // PHASE 8: Buffer Swap
        // =====================================================================
        // Swap the front and back buffers to display the rendered frame.
        // This must be the LAST operation each frame.
        window->swapBuffers();
    }

    // =========================================================================
    // Shutdown
    // =========================================================================
    // Save player data and all dirty chunks before exiting.
    std::cout << std::endl;
    std::cout << "[Main] Shutting down..." << std::endl;

    // Save player data
    glm::vec3 finalPlayerFeet = playerController.getFeetPosition();
    savePlayerData(world, camera, finalPlayerFeet);

    // Save all dirty chunks
    world.saveAllDirtyChunks();

    std::cout << "[Main] Goodbye!" << std::endl;

    return 0;
}
"""

full = existing + rest

with open(r'c:\Everything\CodeProjects\Minecraft\src\main.cpp', 'w') as f:
    f.write(full)

# Verify
with open(r'c:\Everything\CodeProjects\Minecraft\src\main.cpp', 'r') as f:
    lines = f.readlines()
print(f'Total lines: {len(lines)}')
print(f'Last 10 lines:')
for i in range(max(0, len(lines)-10), len(lines)):
    print(f'{i+1}: {lines[i]}', end='')
