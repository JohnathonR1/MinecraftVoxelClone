// =============================================================================
// ChunkMeshBuilder.h
// =============================================================================
// Purpose: Converts voxel data from a Chunk into renderable mesh geometry.
//
// This class is responsible for:
//   1. Reading block data from a Chunk
//   2. Determining which faces are visible (face culling)
//   3. Generating vertex and index data for visible faces only
//   4. Returning a ChunkMesh ready for GPU upload
//
// Why this class exists:
//   - Separates mesh generation logic from both the Chunk (data) and
//     ChunkMesh (GPU resources)
//   - Encapsulates the complex face culling algorithm
//   - Makes it easy to swap mesh generation strategies later (e.g., greedy
//     meshing for optimization)
//   - Keeps voxel data code completely separate from rendering code
//
// Architecture:
//   Chunk (data only)
//     |
//     v
//   ChunkMeshBuilder (converts data to geometry)
//     |
//     v
//   ChunkMesh (owns GPU resources)
//     |
//     v
//   Renderer (draws the mesh)
//
// Face Culling Algorithm:
//   For each solid block in the chunk, check all 6 neighboring positions.
//   A face is generated only if the neighbor is:
//     - Outside the chunk bounds (chunk border), OR
//     - Air (transparent/non-solid)
//
//   This means internal faces between two solid blocks are completely
//   eliminated, which typically removes 80-90% of the geometry.
// =============================================================================

#pragma once

#include "ChunkMesh.h"
#include "Chunk.h"

/**
 * @class ChunkMeshBuilder
 * @brief Static class that builds ChunkMesh objects from Chunk data.
 *
 * Provides a single static method, buildMesh(), which takes a Chunk
 * reference and returns a ChunkMesh containing only the visible faces.
 */
class ChunkMeshBuilder
{
public:
    /**
     * @brief Build a mesh from a chunk's voxel data.
     *
     * Iterates through every block in the chunk, checks each of the 6
     * neighboring positions, and generates vertex/index data for every
     * visible face. The resulting ChunkMesh is ready for GPU upload.
     *
     * @param chunk The chunk to generate a mesh from.
     * @return ChunkMesh A mesh containing only visible faces.
     */
    static ChunkMesh buildMesh(const Chunk& chunk);

private:
    /**
     * @brief Check if a face at the given position should be visible.
     *
     * A face is visible if the neighboring block is Air or if the
     * neighbor is outside the chunk bounds (chunk border).
     *
     * @param chunk The chunk containing the block.
     * @param x     Local X coordinate of the block.
     * @param y     Local Y coordinate of the block.
     * @param z     Local Z coordinate of the block.
     * @param nx    X offset of the neighbor (-1, 0, or 1).
     * @param ny    Y offset of the neighbor (-1, 0, or 1).
     * @param nz    Z offset of the neighbor (-1, 0, or 1).
     * @return true if the face on the given side should be rendered.
     */
    static bool isFaceVisible(const Chunk& chunk, int x, int y, int z,
                              int nx, int ny, int nz);

    /**
     * @brief Add a face (two triangles) to the mesh.
     *
     * Generates 4 vertices and 6 indices for a quad on the specified
     * side of a block at the given position. UV coordinates are computed
     * from the block type and face index using the texture atlas.
     *
     * @param mesh      The mesh to add the face to.
     * @param x         Block X position.
     * @param y         Block Y position.
     * @param z         Block Z position.
     * @param faceIndex Index of the face (0-5) determining which side.
     * @param blockType The block type (used for UV texture lookup).
     */
    static void addFace(ChunkMesh& mesh, int x, int y, int z,
                        int faceIndex, BlockType blockType);

    // =========================================================================
    // Face Vertex Data
    // =========================================================================
    // Each face is defined by 4 corner positions relative to the block origin.
    // The faces use counter-clockwise winding for front-face determination.
    //
    // Face layout (indices into the 4 corners):
    //   3---2
    //   | / |
    //   0---1
    //
    // Triangle 1: 0, 1, 2
    // Triangle 2: 0, 2, 3
    // =========================================================================

    /**
     * @brief Corner positions for each of the 6 faces.
     *
     * Each face has 4 corners, each corner is an (x, y, z) offset
     * from the block's minimum corner position.
     *
     * Face order: +X, -X, +Y, -Y, +Z, -Z
     */
    // Each face's 4 corners are ordered counter-clockwise when viewed
    // from OUTSIDE the block. This ensures that with glFrontFace(GL_CCW),
    // outward-facing triangles are rendered and back-faces are culled.
    //
    // Cube corner reference (unit cube from (0,0,0) to (1,1,1)):
    //   7-------6
    //  /|      /|
    // 3-------2 |
    // | 4-----|-5
    // |/      |/
    // 0-------1
    //
    // Where:
    //   0: (0,0,0)  1: (1,0,0)  2: (1,1,0)  3: (0,1,0)
    //   4: (0,0,1)  5: (1,0,1)  6: (1,1,1)  7: (0,1,1)
    static constexpr float FACE_CORNERS[6][4][3] = {
        // +X face (right) - corners 5,1,2,6
        // Looking from +X: Y up, Z goes left
        // UV mapping: Z→U, Y→V (Y=1→V=1 for grass fringe at top)
        {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}},
        // -X face (left) - corners 0,4,7,3
        // Looking from -X: Y up, Z goes right
        {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}},
        // +Y face (top) - corners 3,2,6,7
        // Looking from +Y (above): X right, Z goes toward viewer
        // UV mapping: X→U (direct), Z→V (direct, Z=0→V=0, Z=1→V=1)
        {{0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}},
        // -Y face (bottom) - corners 0,1,5,4
        // Looking from -Y (below): X right, Z goes away from viewer
        {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
        // +Z face (front) - corners 4,5,6,7
        // Looking from +Z: X right, Y up
        {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}},
        // -Z face (back) - corners 0,3,2,1
        // Looking from -Z: X inverted (left), Y up
        {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}},
    };
};
