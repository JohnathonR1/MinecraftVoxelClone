// =============================================================================
// WorldConfig.h
// =============================================================================
// Purpose: Centralized configuration variables for procedural terrain generation.
//
// This file provides:
//   1. DEFAULT_WORLD_SEED  - Fallback seed for new worlds
//   2. BASE_TERRAIN_HEIGHT - Base Y level for terrain surface
//   3. TERRAIN_HEIGHT_VARIATION - Maximum height deviation from base
//   4. NOISE_SCALE         - Frequency scaling factor for Perlin noise
//   5. MIN_WORLD_Y         - Minimum world Y coordinate for terrain blocks
//   6. MAX_WORLD_Y         - Maximum world Y coordinate for terrain blocks
//
// Why these variables exist:
//   - Centralizes all terrain generation tuning parameters in one place
//   - Makes it easy to tweak world generation without hunting through code
//   - Same seed + same config = same world (deterministic generation)
//   - Different seed = completely different world
//
// How to change the terrain:
//   - Choose a different seed when creating a world for a new layout
//   - Increase BASE_TERRAIN_HEIGHT for taller terrain
//   - Increase TERRAIN_HEIGHT_VARIATION for more dramatic hills/valleys
//   - Decrease NOISE_SCALE for larger, smoother features
//   - Increase NOISE_SCALE for more frequent, smaller features
//   - Change MIN_WORLD_Y / MAX_WORLD_Y to control world depth/height
// =============================================================================

#pragma once

// =============================================================================
// World Generation Configuration
// =============================================================================

/**
 * @brief Fallback seed used when a caller does not provide one.
 *
 * Normal gameplay loads the selected seed from world metadata. Keeping a
 * named default makes simple tools and tests easy to construct without making
 * every world share one global terrain generator.
 */
constexpr int DEFAULT_WORLD_SEED = 42;

/**
 * @brief Base Y level for the terrain surface.
 *
 * This is the "sea level" around which terrain height varies.
 * With CHUNK_HEIGHT=16, a base of 8 places terrain in the middle of chunks.
 * The terrain surface will oscillate around this value.
 */
constexpr int BASE_TERRAIN_HEIGHT = 8;

/**
 * @brief Maximum height deviation from BASE_TERRAIN_HEIGHT.
 *
 * Controls how dramatic the hills and valleys are.
 *   - Small value (1-2): Gentle rolling hills
 *   - Medium value (3-5): Noticeable hills and valleys
 *   - Large value (6+): Extreme terrain (mountains/deep valleys)
 *
 * The actual terrain height at any point is:
 *   height = BASE_TERRAIN_HEIGHT + (noiseValue * TERRAIN_HEIGHT_VARIATION)
 */
constexpr int TERRAIN_HEIGHT_VARIATION = 3;

/**
 * @brief Frequency scaling factor for Perlin noise.
 *
 * Controls how "stretched" or "compressed" the noise features are.
 *   - Small value (0.01-0.02): Very large, smooth features (gentle hills)
 *   - Medium value (0.03-0.05): Balanced hills and flat areas
 *   - Large value (0.1+): Many small, frequent features (rough terrain)
 *
 * This value is multiplied by the world coordinates before sampling noise.
 */
constexpr float NOISE_SCALE = 0.04f;

// =============================================================================
// World Depth Limits
// =============================================================================

/**
 * @brief Minimum world Y coordinate for terrain block generation.
 *
 * Chunks entirely below this Y level will generate only Air blocks.
 * This prevents the world from extending infinitely downward with solid stone.
 *
 * The terrain surface is at approximately BASE_TERRAIN_HEIGHT (8).
 * MIN_WORLD_Y = -64 provides 72 blocks of depth below the surface
 * (8 - (-64) = 72 blocks), which is similar to Minecraft's default
 * world depth.
 *
 * Chunks at Y levels above MIN_WORLD_Y but below the terrain surface
 * will contain the expected block layers (Grass, Dirt, Stone).
 */
constexpr int MIN_WORLD_Y = -64;

/**
 * @brief Maximum world Y coordinate for terrain block generation.
 *
 * Chunks entirely above this Y level will generate only Air blocks.
 * This prevents the world from extending infinitely upward.
 *
 * The terrain surface is at approximately BASE_TERRAIN_HEIGHT (8).
 * MAX_WORLD_Y = 64 provides 56 blocks of space above the surface
 * (64 - 8 = 56 blocks), which is sufficient for tall mountains
 * and building.
 */
constexpr int MAX_WORLD_Y = 64;
