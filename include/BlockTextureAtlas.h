// =============================================================================
// BlockTextureAtlas.h
// =============================================================================
// Purpose: Defines texture atlas tile coordinates for each block type and face.
//
// The texture atlas is a single image containing multiple block textures
// arranged in a grid. Each tile is TILE_SIZE × TILE_SIZE pixels.
//
// Atlas Layout (4×4 grid, 16×16 tiles = 64×64 total):
//
//   (0,0) grass_top    (1,0) dirt        (2,0) stone      (3,0) grass_side
//   (0,1) reserved     (1,1) reserved    (2,1) bark       (3,1) leaves
//   (0,2) reserved     (1,2) reserved    (2,2) reserved   (3,2) reserved
//   (0,3) reserved     (1,3) reserved    (2,3) reserved   (3,3) reserved
//
// Tile coordinates are specified as (column, row) in the grid.
// UV coordinates are computed as:
//   u_min = column / GRID_COLS
//   v_min = row    / GRID_ROWS
//   u_max = (column + 1) / GRID_COLS
//   v_max = (row + 1)    / GRID_ROWS
//
// Block → Tile Mapping:
//   Grass top    → (0, 0)
//   Grass side   → (3, 0)
//   Grass bottom → (1, 0)  (dirt)
//   Dirt all     → (1, 0)
//   Stone all    → (2, 0)
//   Wood all     → (2, 1)  (bark)
//   Leaves all   → (3, 1)  (leaves)
// =============================================================================

#pragma once

#include "Block.h"
#include "TextureAtlasLayout.h"
#include <glm/glm.hpp>

// =============================================================================
// Atlas Constants
// =============================================================================

/**
 * @brief Number of columns in the texture atlas grid.
 */
constexpr int ATLAS_GRID_COLS = 4;

/**
 * @brief Number of rows in the texture atlas grid.
 */
constexpr int ATLAS_GRID_ROWS = 4;

/**
 * @brief Size of each tile in pixels.
 */
constexpr int ATLAS_TILE_SIZE = 16;

/**
 * @brief Total atlas width in pixels.
 */
constexpr int ATLAS_WIDTH = ATLAS_GRID_COLS * ATLAS_TILE_SIZE;

/**
 * @brief Total atlas height in pixels.
 */
constexpr int ATLAS_HEIGHT = ATLAS_GRID_ROWS * ATLAS_TILE_SIZE;

/**
 * @brief Path to the atlas texture file (relative to working directory).
 */
constexpr const char* ATLAS_FILE_PATH = "assets/atlas.png";

// =============================================================================
// Face Index Constants
// =============================================================================

/**
 * @brief Face direction indices (matching GreedyMeshBuilder convention).
 */
enum BlockFace : int
{
    FACE_POS_X = 0,  ///< +X face (right)
    FACE_NEG_X = 1,  ///< -X face (left)
    FACE_POS_Y = 2,  ///< +Y face (top)
    FACE_NEG_Y = 3,  ///< -Y face (bottom)
    FACE_POS_Z = 4,  ///< +Z face (front)
    FACE_NEG_Z = 5   ///< -Z face (back)
};

// =============================================================================
// Texture Coordinate Lookup
// =============================================================================

/**
 * @brief Get the atlas tile column and row for a given block type and face.
 *
 * @param type     The block type.
 * @param face     The face direction (0-5, see BlockFace enum).
 * @param col      [out] The tile column in the atlas grid.
 * @param row      [out] The tile row in the atlas grid.
 */
inline void getBlockTileCoords(BlockType type, int face, int& col, int& row)
{
    switch (type)
    {
        case BlockType::Grass:
            if (face == FACE_POS_Y)
            {
                // Top face: grass top
                col = GRASS_TOP.x; row = GRASS_TOP.y;
            }
            else if (face == FACE_NEG_Y)
            {
                // Bottom face: dirt
                col = GRASS_BOTTOM.x; row = GRASS_BOTTOM.y;
            }
            else
            {
                // Side faces: grass side
                col = GRASS_SIDE.x; row = GRASS_SIDE.y;
            }
            break;

        case BlockType::Dirt:
            // All faces: dirt
            col = DIRT.x; row = DIRT.y;
            break;

        case BlockType::Stone:
            // All faces: stone
            col = STONE.x; row = STONE.y;
            break;

        case BlockType::Wood:
            // All faces: bark texture
            col = BARK.x; row = BARK.y;
            break;

        case BlockType::Leaves:
            // All faces: leaves texture
            col = LEAVES.x; row = LEAVES.y;
            break;

        case BlockType::Air:
        default:
            // Debug: magenta tile (should never be rendered)
            col = 0; row = 0;
            break;
    }
}

/**
 * @brief Get the UV coordinates (min and max) for a given block type and face.
 *
 * Returns the UV rectangle for the tile in the atlas.
 * UV coordinates are in the range [0, 1].
 *
 * @param type  The block type.
 * @param face  The face direction (0-5, see BlockFace enum).
 * @param uMin  [out] Minimum U coordinate.
 * @param vMin  [out] Minimum V coordinate.
 * @param uMax  [out] Maximum U coordinate.
 * @param vMax  [out] Maximum V coordinate.
 */
inline void getBlockUV(BlockType type, int face,
                       float& uMin, float& vMin,
                       float& uMax, float& vMax)
{
    int col, row;
    getBlockTileCoords(type, face, col, row);

    float tileW = 1.0f / static_cast<float>(ATLAS_GRID_COLS);
    float tileH = 1.0f / static_cast<float>(ATLAS_GRID_ROWS);

    uMin = static_cast<float>(col) * tileW;
    vMin = static_cast<float>(row) * tileH;
    uMax = uMin + tileW;
    vMax = vMin + tileH;
}
