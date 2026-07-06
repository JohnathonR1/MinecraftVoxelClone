// =============================================================================
// TextureAtlasLayout.h
// =============================================================================
// Purpose: Single source of truth for texture atlas tile coordinates.
//
// This file defines the layout of the texture atlas grid.
// Each AtlasTile stores the (column, row) position of a texture in the atlas.
//
// To add a new texture, add a new constexpr AtlasTile entry here.
// No other file needs to be modified.
//
// Atlas Layout (4x4 grid, 16x16 tiles = 64x64 total):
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
// =============================================================================

#pragma once

/**
 * @struct AtlasTile
 * @brief Represents a single tile position in the texture atlas grid.
 *
 * Stores the (column, row) position of a texture tile in the atlas.
 * Column and row are zero-based indices into the atlas grid.
 */
struct AtlasTile
{
    int x;  ///< Column index in the atlas grid (0-based)
    int y;  ///< Row index in the atlas grid (0-based)
};

// =============================================================================
// Named Texture Tile Constants
// =============================================================================
// These are the single source of truth for texture atlas coordinates.
// To add a new texture, add a new constexpr AtlasTile entry here.
// =============================================================================

constexpr AtlasTile GRASS_TOP    = {0, 0};  ///< Grass block top face
constexpr AtlasTile GRASS_BOTTOM = {1, 0};  ///< Grass block bottom face (dirt)
constexpr AtlasTile GRASS_SIDE   = {3, 0};  ///< Grass block side face
constexpr AtlasTile DIRT         = {1, 0};  ///< Dirt block all faces
constexpr AtlasTile STONE        = {2, 0};  ///< Stone block all faces
constexpr AtlasTile BARK         = {2, 1};  ///< Tree bark texture (wood trunk)
constexpr AtlasTile LEAVES       = {3, 1};  ///< Leaves texture (tree foliage)
