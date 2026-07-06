// =============================================================================
// GreedyMeshBuilder.h
// =============================================================================
// Purpose: Optimizes chunk mesh generation by merging adjacent coplanar faces
//          into larger quads (greedy meshing).
//
// Why Greedy Meshing Exists:
// ==========================
// The basic ChunkMeshBuilder generates one quad per visible face. For a flat
// terrain chunk (16x16x3 of solid blocks), this produces 704 quads (1408
// triangles). However, many of these quads are adjacent and coplanar - they
// share the same block type and face direction.
//
// Greedy meshing merges these adjacent faces into the largest possible
// rectangles, dramatically reducing the triangle count. For flat terrain,
// the top surface (256 grass blocks) can be merged into a single 16x16 quad,
// reducing 256 quads to just 1 quad for that surface.
//
// How It Works:
// =============
// For each of the 6 face directions (+X, -X, +Y, -Y, +Z, -Z):
//
//   1. Determine the 2D scanning plane (the two axes perpendicular to the
//      face normal). For example, +Y faces are on the XZ plane.
//
//   2. For each slice along the face normal axis (e.g., each Y level for +Y):
//      a. Create a 2D mask of which blocks have a visible face in this
//         direction, along with their block type.
//      b. Scan the mask left-to-right, top-to-bottom:
//         - For each unvisited cell with a visible face, start a new quad.
//         - Grow the quad as wide as possible (same block type, all visible).
//         - Then grow the quad as tall as possible (same block type, all
//           visible, and the full width can be extended).
//      c. Emit a single quad for the merged rectangle.
//
// Neighbor-Aware Face Culling:
// ============================
// When chunks are adjacent, faces at chunk borders should be culled if the
// neighboring chunk has a solid block in the adjacent position. To support
// this, GreedyMeshBuilder accepts an optional neighbor lookup function that
// can query blocks in adjacent chunks.
//
// Architecture:
// =============
//   Chunk (voxel data)
//     |
//     v
//   GreedyMeshBuilder (merges faces into larger quads)
//     |
//     v
//   ChunkMesh (same GPU resource format, fewer triangles)
//     |
//     v
//   Renderer (draws the mesh)
//
// The output is a standard ChunkMesh, identical in format to what
// ChunkMeshBuilder produces, but with significantly fewer vertices
// and triangles. The rendering pipeline is unchanged.
//
// Expected Results:
// =================
// For a flat terrain chunk (16x16x3, 768 solid blocks):
//   - Before: 704 quads, 2816 vertices, 1408 triangles
//   - After:  ~10-20 quads, ~40-80 vertices, ~20-40 triangles
//   - Reduction: ~97-98% fewer triangles
// =============================================================================

#pragma once

#include "ChunkMesh.h"
#include "Chunk.h"
#include "Block.h"

#include <functional>

/**
 * @struct GreedyQuad
 * @brief Represents a single merged quad produced by greedy meshing.
 *
 * Stores the position, dimensions, face direction, and block type
 * for a merged quad that covers multiple adjacent block faces.
 * Texture coordinates are computed from the block type and face index.
 */
struct GreedyQuad
{
    int x, y, z;        ///< Minimum corner position of the quad (in local chunk coords)
    int width;          ///< Width of the quad (in blocks)
    int height;         ///< Height of the quad (in blocks)
    int faceIndex;      ///< Which face direction (0-5: +X, -X, +Y, -Y, +Z, -Z)
    BlockType blockType;///< Block type (used for texture lookup)
};

/**
 * @brief Type alias for a neighbor block lookup function.
 *
 * This function is called during mesh generation to check if a block at
 * a given world position is solid. It is used for neighbor-aware face
 * culling at chunk borders.
 *
 * The function takes (worldX, worldY, worldZ) and returns true if the
 * block at that position is solid (opaque).
 *
 * If no neighbor lookup is provided (nullptr), faces at chunk borders
 * are always considered visible (the old behavior).
 */
using NeighborBlockLookup = std::function<bool(int worldX, int worldY, int worldZ)>;

/**
 * @class GreedyMeshBuilder
 * @brief Static class that builds optimized ChunkMesh objects using greedy meshing.
 *
 * Provides a single static method, buildMesh(), which takes a Chunk
 * reference and returns a ChunkMesh with merged quads for maximum
 * rendering efficiency.
 */
class GreedyMeshBuilder
{
public:
    /**
     * @brief Build an optimized mesh using greedy meshing.
     *
     * Scans all 6 face directions, finds the largest possible merged
     * quads, and produces a ChunkMesh with significantly fewer triangles
     * than the naive per-face approach.
     *
     * @param chunk          The chunk to generate a mesh from.
     * @param chunkOriginX   World X coordinate of this chunk's minimum corner.
     * @param chunkOriginY   World Y coordinate of this chunk's minimum corner.
     * @param chunkOriginZ   World Z coordinate of this chunk's minimum corner.
     * @param neighborLookup Optional function to check blocks in adjacent chunks.
     *                       If null, chunk border faces are always visible.
     * @return ChunkMesh An optimized mesh with merged quads.
     */
    static ChunkMesh buildMesh(
        const Chunk& chunk,
        int chunkOriginX = 0,
        int chunkOriginY = 0,
        int chunkOriginZ = 0,
        const NeighborBlockLookup& neighborLookup = nullptr
    );

private:
    /**
     * @brief Generate merged quads for one face direction.
     *
     * Scans the 2D plane perpendicular to the given face direction and
     * greedily merges adjacent visible faces into the largest possible
     * rectangles.
     *
     * @param chunk          The chunk data.
     * @param faceIndex      Which face direction (0-5).
     * @param chunkOriginX   World X origin of the chunk.
     * @param chunkOriginY   World Y origin of the chunk.
     * @param chunkOriginZ   World Z origin of the chunk.
     * @param neighborLookup Optional neighbor block lookup.
     * @param quads          Output vector to append generated quads to.
     */
    static void generateQuadsForDirection(
        const Chunk& chunk,
        int faceIndex,
        int chunkOriginX,
        int chunkOriginY,
        int chunkOriginZ,
        const NeighborBlockLookup& neighborLookup,
        std::vector<GreedyQuad>& quads
    );

    /**
     * @brief Check if a specific block face is visible.
     *
     * A face is visible if the neighboring block is Air or outside
     * the chunk bounds (and no neighbor chunk has a solid block there).
     *
     * @param chunk          The chunk data.
     * @param x              Block X position (local chunk coordinates).
     * @param y              Block Y position (local chunk coordinates).
     * @param z              Block Z position (local chunk coordinates).
     * @param faceIndex      Which face direction (0-5).
     * @param chunkOriginX   World X origin of the chunk.
     * @param chunkOriginY   World Y origin of the chunk.
     * @param chunkOriginZ   World Z origin of the chunk.
     * @param neighborLookup Optional neighbor block lookup.
     * @return true if the face should be rendered.
     */
    static bool isFaceVisible(
        const Chunk& chunk,
        int x, int y, int z,
        int faceIndex,
        int chunkOriginX,
        int chunkOriginY,
        int chunkOriginZ,
        const NeighborBlockLookup& neighborLookup
    );

    /**
     * @brief Add a merged quad to the mesh as two triangles.
     *
     * Converts a GreedyQuad into 4 vertices and 6 indices, using the
     * correct corner positions and CCW winding for the face direction.
     * The vertex positions are offset by the chunk origin to produce
     * world-space coordinates.
     *
     * @param mesh          The mesh to add the quad to.
     * @param quad          The merged quad to add.
     * @param chunkOriginX  World X origin of the chunk.
     * @param chunkOriginY  World Y origin of the chunk.
     * @param chunkOriginZ  World Z origin of the chunk.
     */
    static void addQuadToMesh(ChunkMesh& mesh, const GreedyQuad& quad,
                              int chunkOriginX, int chunkOriginY, int chunkOriginZ);

    /**
     * @brief Get the color for a given block type.
     *
     * @param type The block type.
     * @return glm::vec3 The RGB color.
     */
    static glm::vec3 getBlockColor(BlockType type);

    // =========================================================================
    // Face Corner Data (reused from ChunkMeshBuilder)
    // =========================================================================
    // Each face's 4 corners are ordered counter-clockwise when viewed
    // from OUTSIDE the block. The corners are offsets from the block's
    // minimum corner position.
    //
    // For greedy meshing, we need to generate quads that span multiple
    // blocks. The corner positions are computed as:
    //   minCorner + cornerOffset * quadDimension
    //
    // Where cornerOffset is the face corner offset (0 or 1 in each axis)
    // and quadDimension is the size of the merged quad.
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
     * @brief Corner offsets for each face, relative to the block's minimum corner.
     *
     * Each corner is an (x, y, z) offset. For greedy meshing, these offsets
     * are multiplied by the quad dimensions to produce the correct vertex
     * positions for merged quads.
     *
     * The offsets use 0 or 1 to represent the two extremes of a unit block.
     * For a merged quad of size (w, h), the corner positions become:
     *   position = (x, y, z) + cornerOffset * (w, h, 1) [adjusted per axis]
     */
    // =========================================================================
    // CRITICAL: Face Corner Winding
    // =========================================================================
    // Each face's 4 corners must be ordered counter-clockwise (CCW) when
    // viewed from OUTSIDE the block. This is because the renderer uses:
    //   glFrontFace(GL_CCW)  — CCW winding = front face
    //   glCullFace(GL_BACK)  — cull back faces
    //
    // If a face has clockwise (CW) winding when viewed from outside, it will
    // be treated as a back face and CULLED — making it invisible!
    //
    // The corners are offsets from the face's minimum corner position.
    // The base position is adjusted by normalOffset (0 for - faces, 1 for + faces)
    // so that the face is positioned at the correct side of the block.
    //
    // Face layout (indices into the 4 corners):
    //   3---2
    //   | / |
    //   0---1
    //
    // Triangle 1: 0, 1, 2
    // Triangle 2: 0, 2, 3
    // =========================================================================
    static constexpr float FACE_CORNERS[6][4][3] = {
        // +X face (right) - normal +X, plane YZ
        // Looking from +X: Y up, Z goes left (toward -Z in right-handed system)
        // Corner 0: (0, 0, 0) → bottom-right  (Y=0, Z=0)
        // Corner 1: (0, 1, 0) → top-right     (Y=1, Z=0)
        // Corner 2: (0, 1, 1) → top-left      (Y=1, Z=1)
        // Corner 3: (0, 0, 1) → bottom-left   (Y=0, Z=1)
        // Winding: bottom-right → top-right → top-left → bottom-left = CCW ✓
        {{0, 0, 0}, {0, 1, 0}, {0, 1, 1}, {0, 0, 1}},
        // -X face (left) - normal -X, plane YZ
        // Looking from -X: Y up, Z goes right
        // Corner 0: (0, 0, 0) → bottom-left   (Y=0, Z=0)
        // Corner 1: (0, 0, 1) → bottom-right  (Y=0, Z=1)
        // Corner 2: (0, 1, 1) → top-right     (Y=1, Z=1)
        // Corner 3: (0, 1, 0) → top-left      (Y=1, Z=0)
        // Winding: bottom-left → bottom-right → top-right → top-left = CCW ✓
        {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}},
        // +Y face (top) - normal +Y, plane XZ
        // Looking from +Y (above): X right, Z goes toward viewer
        // Corner 0: (0, 0, 0) → bottom-left   (X=0, Z=0)
        // Corner 1: (0, 0, 1) → top-left      (X=0, Z=1)
        // Corner 2: (1, 0, 1) → top-right     (X=1, Z=1)
        // Corner 3: (1, 0, 0) → bottom-right  (X=1, Z=0)
        // Winding: bottom-left → top-left → top-right → bottom-right = CCW ✓
        {{0, 0, 0}, {0, 0, 1}, {1, 0, 1}, {1, 0, 0}},
        // -Y face (bottom) - normal -Y, plane XZ
        // Looking from -Y (below): X right, Z goes away from viewer
        // Corner 0: (0, 0, 0) → bottom-left   (X=0, Z=0)
        // Corner 1: (1, 0, 0) → bottom-right  (X=1, Z=0)
        // Corner 2: (1, 0, 1) → top-right     (X=1, Z=1)
        // Corner 3: (0, 0, 1) → top-left      (X=0, Z=1)
        // Winding: bottom-left → bottom-right → top-right → top-left = CCW ✓
        {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
        // +Z face (front) - normal +Z, plane XY
        // Looking from +Z: X right, Y up
        // Corner 0: (0, 0, 0) → bottom-left   (X=0, Y=0)
        // Corner 1: (1, 0, 0) → bottom-right  (X=1, Y=0)
        // Corner 2: (1, 1, 0) → top-right     (X=1, Y=1)
        // Corner 3: (0, 1, 0) → top-left      (X=0, Y=1)
        // Winding: bottom-left → bottom-right → top-right → top-left = CCW ✓
        {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}},
        // -Z face (back) - normal -Z, plane XY
        // Looking from -Z: X right, Y up
        // Corner 0: (0, 0, 0) → bottom-left   (X=0, Y=0)
        // Corner 1: (0, 1, 0) → top-left      (X=0, Y=1)
        // Corner 2: (1, 1, 0) → top-right     (X=1, Y=1)
        // Corner 3: (1, 0, 0) → bottom-right  (X=1, Y=0)
        // Winding: bottom-left → top-left → top-right → bottom-right = CCW ✓
        {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}},
    };

    /**
     * @brief For each face, which axis corresponds to the "width" dimension.
     *
     * When scanning the 2D plane for a face, we need to know which axis
     * is the width (X) and which is the height (Y) of the scan.
     *
     * Format: {normalAxis, widthAxis, heightAxis}
     *   normalAxis: the axis perpendicular to the face (constant for the slice)
     *   widthAxis:  the axis we scan left-to-right first
     *   heightAxis: the axis we scan top-to-bottom second
     */
    static constexpr int FACE_AXES[6][3] = {
        {0, 2, 1},  // +X: normal=X, width=Z, height=Y (Y→V for grass fringe at top)
        {0, 2, 1},  // -X: normal=X, width=Z, height=Y (Y→V for grass fringe at top)
        {1, 0, 2},  // +Y: normal=Y, width=X, height=Z
        {1, 0, 2},  // -Y: normal=Y, width=X, height=Z
        {2, 0, 1},  // +Z: normal=Z, width=X, height=Y
        {2, 0, 1},  // -Z: normal=Z, width=X, height=Y
    };

    /**
     * @brief For each face, the normal direction sign (+1 or -1).
     *
     * Used to determine which side of the block the face is on.
     * +X, +Y, +Z faces are on the positive side (offset = +1 in normal axis).
     * -X, -Y, -Z faces are on the negative side (offset = 0 in normal axis).
     */
    static constexpr int FACE_NORMAL_SIGN[6] = {
        1,   // +X
        -1,  // -X
        1,   // +Y
        -1,  // -Y
        1,   // +Z
        -1,  // -Z
    };
};
