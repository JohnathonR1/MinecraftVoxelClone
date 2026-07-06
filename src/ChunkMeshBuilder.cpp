// =============================================================================
// ChunkMeshBuilder.cpp
// =============================================================================
// Implementation of the ChunkMeshBuilder class.
//
// This file handles:
//   - Iterating through all blocks in a chunk
//   - Checking each of the 6 neighboring positions for face visibility
//   - Generating vertex and index data for visible faces only
//   - Assigning per-face UV coordinates based on block type and face
//   - Reporting mesh statistics for debugging
// =============================================================================

#include "ChunkMeshBuilder.h"
#include "Chunk.h"
#include "Block.h"
#include "ChunkConstants.h"
#include "BlockTextureAtlas.h"

#include <iostream>

// =============================================================================
// Public Methods
// =============================================================================

ChunkMesh ChunkMeshBuilder::buildMesh(const Chunk& chunk)
{
    ChunkMesh mesh;

    // Track statistics for debugging
    int solidBlockCount = 0;
    int visibleFaceCount = 0;
    int faceCountByType[6] = {0, 0, 0, 0, 0, 0};

    // Iterate through every block in the chunk
    // We use the unsafe accessor for performance (we know bounds are valid)
    for (int y = 0; y < CHUNK_HEIGHT; ++y)
    {
        for (int z = 0; z < CHUNK_DEPTH; ++z)
        {
            for (int x = 0; x < CHUNK_WIDTH; ++x)
            {
                const Block& block = chunk.getBlockUnsafe(x, y, z);

                // Skip air blocks - they have no visible faces
                if (!block.isSolid())
                {
                    continue;
                }

                ++solidBlockCount;

                // Check all 6 neighboring positions
                // Face order: +X, -X, +Y, -Y, +Z, -Z
                const int neighborOffsets[6][3] = {
                    { 1,  0,  0},  // +X (right)
                    {-1,  0,  0},  // -X (left)
                    { 0,  1,  0},  // +Y (top)
                    { 0, -1,  0},  // -Y (bottom)
                    { 0,  0,  1},  // +Z (front)
                    { 0,  0, -1},  // -Z (back)
                };

                for (int face = 0; face < 6; ++face)
                {
                    int nx = x + neighborOffsets[face][0];
                    int ny = y + neighborOffsets[face][1];
                    int nz = z + neighborOffsets[face][2];

                    if (isFaceVisible(chunk, x, y, z, nx - x, ny - y, nz - z))
                    {
                        addFace(mesh, x, y, z, face, block.type);
                        ++visibleFaceCount;
                        ++faceCountByType[face];
                    }
                }
            }
        }
    }

    // Print mesh statistics for debugging
    const char* faceNames[6] = {"+X", "-X", "+Y", "-Y", "+Z", "-Z"};
    std::cout << "[ChunkMeshBuilder] Mesh generation complete:" << std::endl;
    std::cout << "  Solid blocks:    " << solidBlockCount << std::endl;
    std::cout << "  Visible faces:   " << visibleFaceCount << std::endl;
    for (int i = 0; i < 6; ++i)
    {
        std::cout << "    " << faceNames[i] << " faces: " << faceCountByType[i] << std::endl;
    }
    std::cout << "  Vertices:        " << mesh.getVertexCount() << std::endl;
    std::cout << "  Triangles:       " << mesh.getTriangleCount() << std::endl;

    // Calculate face culling efficiency
    if (solidBlockCount > 0)
    {
        int totalPossibleFaces = solidBlockCount * 6;
        float culledFaces = static_cast<float>(totalPossibleFaces - visibleFaceCount);
        float cullPercentage = (culledFaces / totalPossibleFaces) * 100.0f;
        std::cout << "  Faces culled:    " << static_cast<int>(culledFaces)
                  << " (" << cullPercentage << "%)" << std::endl;
    }

    return mesh;
}

// =============================================================================
// Private Methods
// =============================================================================

bool ChunkMeshBuilder::isFaceVisible(const Chunk& chunk, int x, int y, int z,
                                     int nx, int ny, int nz)
{
    // Calculate the neighbor's position
    int neighborX = x + nx;
    int neighborY = y + ny;
    int neighborZ = z + nz;

    // If the neighbor is outside the chunk bounds, the face is visible
    // (this is the chunk border, which will be adjacent to another chunk
    //  or the edge of the world in future milestones)
    if (!Chunk::isValidPosition(neighborX, neighborY, neighborZ))
    {
        return true;
    }

    // If the neighbor is Air, the face is visible
    // (the block is exposed to empty space)
    const Block& neighbor = chunk.getBlockUnsafe(neighborX, neighborY, neighborZ);
    return !neighbor.isSolid();
}

void ChunkMeshBuilder::addFace(ChunkMesh& mesh, int x, int y, int z,
                               int faceIndex, BlockType blockType)
{
    // Get the vertex index where these 4 new vertices will start
    unsigned int baseIndex = static_cast<unsigned int>(mesh.getVertices().size());

    // Get the UV coordinates for this block type and face
    float uMin, vMin, uMax, vMax;
    getBlockUV(blockType, faceIndex, uMin, vMin, uMax, vMax);

    // Get the tile column and row for this block type and face
    int tileCol, tileRow;
    getBlockTileCoords(blockType, faceIndex, tileCol, tileRow);

    // Add 4 vertices for this face's corners
    for (int corner = 0; corner < 4; ++corner)
    {
        MeshVertex vertex;
        vertex.position.x = static_cast<float>(x) + FACE_CORNERS[faceIndex][corner][0];
        vertex.position.y = static_cast<float>(y) + FACE_CORNERS[faceIndex][corner][1];
        vertex.position.z = static_cast<float>(z) + FACE_CORNERS[faceIndex][corner][2];

        // Compute UV coordinates for this corner.
        // UVs are in block-local space [0, 1] x [0, 1] for a single-block face.
        // Corner 0 → (0, 0)  — bottom-left of block face
        // Corner 1 → (1, 0)  — bottom-right of block face
        // Corner 2 → (1, 1)  — top-right of block face
        // Corner 3 → (0, 1)  — top-left of block face
        //
        // The fragment shader uses fract(vUV) to get the position within
        // the block [0, 1], then maps to atlas coordinates using vTileUV.
        vertex.uv.x = (corner == 0 || corner == 3) ? 0.0f : 1.0f;
        vertex.uv.y = (corner == 0 || corner == 1) ? 1.0f : 0.0f;

        // Store the tile column and row for the fragment shader.
        // These are constant for all vertices of the same block type/face.
        vertex.tileUV.x = static_cast<float>(tileCol);
        vertex.tileUV.y = static_cast<float>(tileRow);

        mesh.getVertices().push_back(vertex);
    }

    // Add 6 indices for the two triangles that make up this quad
    // Triangle 1: corner 0, 1, 2
    mesh.getIndices().push_back(baseIndex + 0);
    mesh.getIndices().push_back(baseIndex + 1);
    mesh.getIndices().push_back(baseIndex + 2);

    // Triangle 2: corner 0, 2, 3
    mesh.getIndices().push_back(baseIndex + 0);
    mesh.getIndices().push_back(baseIndex + 2);
    mesh.getIndices().push_back(baseIndex + 3);
}
