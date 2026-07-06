// =============================================================================
// GreedyMeshBuilder.cpp
// =============================================================================
// Implementation of the GreedyMeshBuilder class.
//
// This file implements the greedy meshing algorithm that merges adjacent
// coplanar faces into larger quads, dramatically reducing triangle counts.
//
// Algorithm Overview:
// ===================
// For each of the 6 face directions, we scan the 2D plane perpendicular to
// the face normal. For each slice along the normal axis, we:
//
//   1. Create a 2D mask of which blocks have a visible face in this direction
//   2. Scan the mask left-to-right, top-to-bottom
//   3. For each unvisited cell with a visible face, greedily grow the largest
//      possible rectangle of matching blocks
//   4. Emit a single quad for the merged rectangle
//
// The "greedy" aspect: when we find a starting cell, we first grow it as wide
// as possible (same block type, all visible faces), then grow it as tall as
// possible (checking that the full width can be extended downward).
//
// Neighbor-Aware Face Culling:
// ============================
// When chunks are adjacent, faces at chunk borders should be culled if the
// neighboring chunk has a solid block in the adjacent position. The
// neighborLookup function is called with world coordinates to check blocks
// in adjacent chunks. If no neighborLookup is provided, chunk border faces
// are always considered visible (the old behavior).
// =============================================================================

#include "GreedyMeshBuilder.h"
#include "Chunk.h"
#include "Block.h"
#include "ChunkConstants.h"
#include "BlockTextureAtlas.h"

#include <iostream>
#include <vector>
#include <cstring>

// =============================================================================
// Public Methods
// =============================================================================

ChunkMesh GreedyMeshBuilder::buildMesh(
    const Chunk& chunk,
    int chunkOriginX,
    int chunkOriginY,
    int chunkOriginZ,
    const NeighborBlockLookup& neighborLookup)
{
    ChunkMesh mesh;
    std::vector<GreedyQuad> allQuads;

    // Process each of the 6 face directions
    for (int faceIndex = 0; faceIndex < 6; ++faceIndex)
    {
        // Generate merged quads for this direction
        generateQuadsForDirection(chunk, faceIndex,
                                  chunkOriginX, chunkOriginY, chunkOriginZ,
                                  neighborLookup, allQuads);
    }


    // Convert all merged quads to mesh vertices and indices
    // The chunk origin offset is added to produce world-space vertex positions
    for (const auto& quad : allQuads)
    {
        addQuadToMesh(mesh, quad, chunkOriginX, chunkOriginY, chunkOriginZ);
    }

    return mesh;

}

// =============================================================================
// Private Methods - Quad Generation
// =============================================================================

void GreedyMeshBuilder::generateQuadsForDirection(
    const Chunk& chunk,
    int faceIndex,
    int chunkOriginX,
    int chunkOriginY,
    int chunkOriginZ,
    const NeighborBlockLookup& neighborLookup,
    std::vector<GreedyQuad>& quads)
{
    // Get the axis configuration for this face direction
    int normalAxis = FACE_AXES[faceIndex][0];  // Axis perpendicular to the face
    int widthAxis  = FACE_AXES[faceIndex][1];  // Axis for quad width
    int heightAxis = FACE_AXES[faceIndex][2];  // Axis for quad height

    // Get the chunk dimensions for each axis
    int dims[3] = {CHUNK_WIDTH, CHUNK_HEIGHT, CHUNK_DEPTH};
    int normalSize = dims[normalAxis];
    int widthSize  = dims[widthAxis];
    int heightSize = dims[heightAxis];

    // For each slice along the normal axis
    for (int slice = 0; slice < normalSize; ++slice)
    {
        // --- Step 1: Build a 2D mask for this slice ---
        // The mask stores the block type for each cell that has a visible face,
        // or BlockType::Air for cells that don't have a visible face.
        //
        // We use a 1D array indexed as [heightIndex * widthSize + widthIndex]
        // for cache-friendly linear access.
        std::vector<BlockType> mask(static_cast<size_t>(widthSize) * heightSize, BlockType::Air);

        for (int h = 0; h < heightSize; ++h)
        {
            for (int w = 0; w < widthSize; ++w)
            {
                // Convert (slice, w, h) to (x, y, z) based on the face axes
                int coords[3] = {0, 0, 0};
                coords[normalAxis] = slice;
                coords[widthAxis]  = w;
                coords[heightAxis] = h;

                int x = coords[0];
                int y = coords[1];
                int z = coords[2];

                const Block& block = chunk.getBlockUnsafe(x, y, z);

                // Only mark cells that have a solid block with a visible face
                if (block.isSolid() &&
                    isFaceVisible(chunk, x, y, z, faceIndex,
                                  chunkOriginX, chunkOriginY, chunkOriginZ,
                                  neighborLookup))
                {
                    mask[static_cast<size_t>(h) * widthSize + w] = block.type;
                }
            }
        }

        // --- Step 2: Greedy scan to find the largest rectangles ---
        // We use a "visited" array to track which cells have been consumed
        // by a merged quad.
        std::vector<bool> visited(static_cast<size_t>(widthSize) * heightSize, false);

        for (int h = 0; h < heightSize; ++h)
        {
            for (int w = 0; w < widthSize; ++w)
            {
                size_t maskIndex = static_cast<size_t>(h) * widthSize + w;

                // Skip if this cell is Air (no face) or already visited
                if (mask[maskIndex] == BlockType::Air || visited[maskIndex])
                {
                    continue;
                }

                BlockType blockType = mask[maskIndex];

                // --- Step 2a: Grow the quad as wide as possible ---
                int quadWidth = 1;
                while (w + quadWidth < widthSize)
                {
                    size_t checkIndex = static_cast<size_t>(h) * widthSize + (w + quadWidth);
                    if (mask[checkIndex] == blockType && !visited[checkIndex])
                    {
                        ++quadWidth;
                    }
                    else
                    {
                        break;
                    }
                }

                // --- Step 2b: Grow the quad as tall as possible ---
                int quadHeight = 1;
                bool canGrowHeight = true;
                while (h + quadHeight < heightSize && canGrowHeight)
                {
                    // Check that ALL cells in this row (for the full width) are valid
                    for (int dw = 0; dw < quadWidth; ++dw)
                    {
                        size_t checkIndex = static_cast<size_t>(h + quadHeight) * widthSize + (w + dw);
                        if (mask[checkIndex] != blockType || visited[checkIndex])
                        {
                            canGrowHeight = false;
                            break;
                        }
                    }

                    if (canGrowHeight)
                    {
                        ++quadHeight;
                    }
                }

                // --- Step 2c: Mark all cells in the merged quad as visited ---
                for (int dh = 0; dh < quadHeight; ++dh)
                {
                    for (int dw = 0; dw < quadWidth; ++dw)
                    {
                        size_t visitIndex = static_cast<size_t>(h + dh) * widthSize + (w + dw);
                        visited[visitIndex] = true;
                    }
                }

                // --- Step 2d: Convert the merged quad to world coordinates ---
                GreedyQuad quad;
                int coords[3] = {0, 0, 0};
                coords[normalAxis] = slice;
                coords[widthAxis]  = w;
                coords[heightAxis] = h;

                quad.x = coords[0];
                quad.y = coords[1];
                quad.z = coords[2];
                quad.width  = quadWidth;
                quad.height = quadHeight;
                quad.faceIndex = faceIndex;
                quad.blockType = blockType;

                quads.push_back(quad);
            }
        }
    }
}

// =============================================================================
// Private Methods - Face Visibility
// =============================================================================

bool GreedyMeshBuilder::isFaceVisible(
    const Chunk& chunk,
    int x, int y, int z,
    int faceIndex,
    int chunkOriginX,
    int chunkOriginY,
    int chunkOriginZ,
    const NeighborBlockLookup& neighborLookup)
{
    // Get the normal direction for this face
    int normalAxis = FACE_AXES[faceIndex][0];
    int normalSign = FACE_NORMAL_SIGN[faceIndex];

    // Calculate the neighbor position in local chunk coordinates
    int localNeighborX = x + (normalAxis == 0 ? normalSign : 0);
    int localNeighborY = y + (normalAxis == 1 ? normalSign : 0);
    int localNeighborZ = z + (normalAxis == 2 ? normalSign : 0);

    // If the neighbor is within this chunk, check it directly
    if (Chunk::isValidPosition(localNeighborX, localNeighborY, localNeighborZ))
    {
        const Block& neighbor = chunk.getBlockUnsafe(localNeighborX, localNeighborY, localNeighborZ);
        return !neighbor.isSolid();
    }

    // The neighbor is outside this chunk's bounds.
    // If we have a neighbor lookup function, use it to check the adjacent chunk.
    if (neighborLookup)
    {
        // Convert to world coordinates
        int worldX = chunkOriginX + localNeighborX;
        int worldY = chunkOriginY + localNeighborY;
        int worldZ = chunkOriginZ + localNeighborZ;

        // The neighbor lookup returns true if the block is solid.
        // The face is visible if the neighbor is NOT solid.
        return !neighborLookup(worldX, worldY, worldZ);
    }

    // No neighbor lookup available - face at chunk border is always visible
    return true;
}

// =============================================================================
// Private Methods - Mesh Generation
// =============================================================================

void GreedyMeshBuilder::addQuadToMesh(ChunkMesh& mesh, const GreedyQuad& quad,
                                       int chunkOriginX, int chunkOriginY, int chunkOriginZ)
{
    // Get the base vertex index for this quad's 4 vertices
    unsigned int baseIndex = static_cast<unsigned int>(mesh.getVertices().size());

    // Get the axis configuration for this face
    //   FACE_AXES[faceIndex] = {normalAxis, widthAxis, heightAxis}
    //   normalAxis: the axis perpendicular to the face (constant for the slice)
    //   widthAxis:  the axis we scan left-to-right first
    //   heightAxis: the axis we scan top-to-bottom second
    int normalAxis = FACE_AXES[quad.faceIndex][0];
    int widthAxis  = FACE_AXES[quad.faceIndex][1];
    int heightAxis = FACE_AXES[quad.faceIndex][2];

    // Determine the face position along the normal axis.
    // For positive faces (+X, +Y, +Z), the face is at block max + 1.
    // For negative faces (-X, -Y, -Z), the face is at block min.
    int normalOffset = (FACE_NORMAL_SIGN[quad.faceIndex] > 0) ? 1 : 0;

    // Base position of the quad in local chunk coordinates (minimum corner)
    // This is the position of the block at the minimum corner of the merged quad.
    float basePos[3] = {
        static_cast<float>(quad.x),
        static_cast<float>(quad.y),
        static_cast<float>(quad.z)
    };
    // Offset the base position along the normal axis so the face sits on the
    // correct side of the block (0 for - faces, 1 for + faces).
    basePos[normalAxis] += static_cast<float>(normalOffset);

    // Quad dimensions (in block units)
    float w = static_cast<float>(quad.width);
    float h = static_cast<float>(quad.height);

    // Get the UV coordinates for this block type and face
    float uMin, vMin, uMax, vMax;
    getBlockUV(quad.blockType, quad.faceIndex, uMin, vMin, uMax, vMax);

    // =========================================================================
    // Vertex Position Calculation for Greedy Quads
    // =========================================================================
    // The FACE_CORNERS array stores unit offsets (0 or 1) for each corner
    // of a single block face. For a merged quad spanning multiple blocks,
    // we need to scale these offsets by the quad dimensions.
    //
    // FACE_CORNERS[faceIndex][corner] = {offsetX, offsetY, offsetZ}
    // where each offset is 0 or 1 (unit block).
    //
    // For a merged quad of size (width × height) blocks:
    //   - The offset along the width axis is multiplied by quad.width
    //   - The offset along the height axis is multiplied by quad.height
    //   - The offset along the normal axis is always 0 (already set by basePos)
    //
    // Example: +Y face (top), widthAxis=X, heightAxis=Z
    //   Corner 0: FACE_CORNERS[2][0] = {0, 0, 0} → position += (0*w, 0, 0*h) = (0, 0, 0)
    //   Corner 1: FACE_CORNERS[2][1] = {1, 0, 0} → position += (1*w, 0, 0*h) = (w, 0, 0)
    //   Corner 2: FACE_CORNERS[2][2] = {1, 0, 1} → position += (1*w, 0, 1*h) = (w, 0, h)
    //   Corner 3: FACE_CORNERS[2][3] = {0, 0, 1} → position += (0*w, 0, 1*h) = (0, 0, h)
    //
    // This correctly places the 4 corners of the merged quad in local chunk space.
    // =========================================================================

    // Generate 4 vertices for this quad
    for (int corner = 0; corner < 4; ++corner)
    {
        MeshVertex vertex;

        // Start from the base position (local chunk coordinates)
        vertex.position.x = basePos[0];
        vertex.position.y = basePos[1];
        vertex.position.z = basePos[2];

        // Get the corner's unit offsets for each axis
        float cornerOffsetX = FACE_CORNERS[quad.faceIndex][corner][0];
        float cornerOffsetY = FACE_CORNERS[quad.faceIndex][corner][1];
        float cornerOffsetZ = FACE_CORNERS[quad.faceIndex][corner][2];

        // Scale the offset along the width axis by quad.width
        // If this axis IS the width axis, multiply by w; otherwise use the offset as-is
        // (which will be 0 for the normal axis, and the unit offset for the height axis)
        if (widthAxis == 0)       cornerOffsetX *= w;
        else if (heightAxis == 0) cornerOffsetX *= h;
        // else: normal axis, offset should be 0 (already set by basePos)

        if (widthAxis == 1)       cornerOffsetY *= w;
        else if (heightAxis == 1) cornerOffsetY *= h;
        // else: normal axis, offset should be 0

        if (widthAxis == 2)       cornerOffsetZ *= w;
        else if (heightAxis == 2) cornerOffsetZ *= h;
        // else: normal axis, offset should be 0

        // Add the scaled offsets to the base position
        vertex.position.x += cornerOffsetX;
        vertex.position.y += cornerOffsetY;
        vertex.position.z += cornerOffsetZ;

        // Offset by the chunk origin to produce world-space coordinates.
        // This is critical for multi-chunk worlds: each chunk's mesh vertices
        // are in world space, so no model matrix translation is needed during
        // rendering. The identity model matrix works for all chunks.
        vertex.position.x += static_cast<float>(chunkOriginX);
        vertex.position.y += static_cast<float>(chunkOriginY);
        vertex.position.z += static_cast<float>(chunkOriginZ);

        // =========================================================================
        // UV Coordinate Calculation for Greedy Quads
        // =========================================================================
        // We use a two-part UV system:
        //
        //   uv.x = offsetAlongWidth * w  (block-local, 0 to w)
        //   uv.y = offsetAlongHeight * h (block-local, 0 to h)
        //
        //   tileUV.x = tileCol  (tile column index in the atlas grid)
        //   tileUV.y = tileRow  (tile row index in the atlas grid)
        //
        // The fragment shader uses:
        //   fract(vUV) → position within a single block [0,1]
        //   vTileUV    → tile column/row in the atlas
        //   atlasUV = (vTileUV + fract(vUV)) * ATLAS_TILE_SIZE
        //
        // This correctly tiles the texture across merged quads because:
        //   - fract() wraps at each integer boundary (each block boundary)
        //   - vTileUV is constant for all vertices of the same block type/face
        //   - The atlas mapping is correct for every block in the merged quad
        //
        // Example: Grass top tile at col=0, row=0, merged quad width=2:
        //   Corner 0: uv.x = 0 * 2 = 0,   fract(0) = 0
        //   Corner 1: uv.x = 1 * 2 = 2,   fract(2) = 0
        //   Center of block 0: uv.x = 0.5, fract(0.5) = 0.5
        //   Center of block 1: uv.x = 1.5, fract(1.5) = 0.5
        //   atlasU = (0 + 0.5) * 0.25 = 0.125 ✓ (center of tile 0 for both blocks)
        // =========================================================================
        float tileWidth  = uMax - uMin;
        float tileHeight = vMax - vMin;

        // Extract the corner's offset along the width and height axes.
        // FACE_CORNERS stores offsets as (x, y, z) for each corner.
        // We index into it using the widthAxis and heightAxis to get
        // the correct offset for this face's orientation.
        float offsetAlongWidth  = FACE_CORNERS[quad.faceIndex][corner][widthAxis];
        float offsetAlongHeight = FACE_CORNERS[quad.faceIndex][corner][heightAxis];

        // Get the tile column and row for this block type and face
        int tileCol, tileRow;
        getBlockTileCoords(quad.blockType, quad.faceIndex, tileCol, tileRow);

        // UV in block-local space [0, w] × [0, h]:
        //   uv.x = offsetAlongWidth * w  (0 to w)
        //   uv.y = offsetAlongHeight * h (0 to h)
        //
        // The fragment shader uses fract(vUV) to get [0,1] within each block,
        // then maps to atlas coordinates using the tile column/row.
        vertex.uv.x = offsetAlongWidth * w;
        vertex.uv.y = (1.0f - offsetAlongHeight) * h;

        // Store tile column and row for the fragment shader to use
        // when mapping from block-local UV to atlas coordinates.
        vertex.tileUV.x = static_cast<float>(tileCol);
        vertex.tileUV.y = static_cast<float>(tileRow);

        mesh.getVertices().push_back(vertex);
    }

    // Add 6 indices for the two triangles

    // Triangle 1: corner 0, 1, 2
    mesh.getIndices().push_back(baseIndex + 0);
    mesh.getIndices().push_back(baseIndex + 1);
    mesh.getIndices().push_back(baseIndex + 2);

    // Triangle 2: corner 0, 2, 3
    mesh.getIndices().push_back(baseIndex + 0);
    mesh.getIndices().push_back(baseIndex + 2);
    mesh.getIndices().push_back(baseIndex + 3);
}

// =============================================================================
// Private Methods - Color
// =============================================================================

glm::vec3 GreedyMeshBuilder::getBlockColor(BlockType type)
{
    // =========================================================================
    // Block Type Colors
    // =========================================================================
    // These colors are designed to be visually distinct so the player can
    // easily identify different block types at a glance.
    //
    // Color choices:
    //   Grass: Bright green with slight yellow tint (lush vegetation)
    //   Dirt:  Rich brown (earth/soil)
    //   Stone: Medium gray with slight blue tint (rock)
    //
    // These colors are intentionally more saturated than real-world equivalents
    // to improve readability in the game world. They will be replaced by
    // textures in a future milestone.
    //
    // The colors are in linear RGB space (not sRGB), which means they will
    // appear slightly different on screen due to gamma correction. This is
    // acceptable for the current debug visualization pass.
    // =========================================================================

    switch (type)
    {
        case BlockType::Grass:
            // Bright green with slight yellow tint
            // RGB: (0.25, 0.75, 0.15) — lush grass color
            return glm::vec3(0.25f, 0.75f, 0.15f);

        case BlockType::Dirt:
            // Rich brown
            // RGB: (0.55f, 0.35f, 0.15f) — earth/soil color
            return glm::vec3(0.55f, 0.35f, 0.15f);

        case BlockType::Stone:
            // Medium gray with slight blue tint
            // RGB: (0.45f, 0.45f, 0.50f) — rock color
            return glm::vec3(0.45f, 0.45f, 0.50f);

        case BlockType::Wood:
            // Brown (placeholder)
            return glm::vec3(0.40f, 0.25f, 0.10f);

        case BlockType::Leaves:
            // Dark green (placeholder)
            return glm::vec3(0.10f, 0.50f, 0.10f);

        case BlockType::Air:
        default:
            // Magenta as a debug color (should never be rendered)
            // If you see magenta blocks, something is wrong with face culling
            return glm::vec3(1.0f, 0.0f, 1.0f);
    }
}
