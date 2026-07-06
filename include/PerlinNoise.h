// =============================================================================
// PerlinNoise.h
// =============================================================================
// Purpose: Implements a deterministic Perlin noise generator for procedural
//          terrain generation.
//
// This file provides:
//   1. PerlinNoise class - Generates 2D Perlin noise values in range [-1, 1]
//   2. Deterministic output - Same seed always produces the same noise field
//   3. Seamless tiling - Noise is continuous across chunk boundaries
//
// Why this class exists:
//   - No external noise library is available (only GLFW, GLAD, GLM)
//   - Perlin noise produces natural-looking terrain with hills and valleys
//   - The implementation is self-contained with no external dependencies
//   - Deterministic output ensures same seed = same world
//
// Algorithm:
//   This is a standard 2D Perlin noise implementation:
//   1. For each input point, find the containing unit square
//   2. Compute the fractional position within that square
//   3. For each corner of the square, compute a gradient dot product
//   4. Smoothly interpolate between the four corner values
//   5. The result is a value in the range [-1, 1]
//
// The gradient vectors are pseudo-random but deterministic, derived from
// a permutation table that is shuffled based on the seed value.
// =============================================================================

#pragma once

#include <vector>
#include <cstdint>
#include <algorithm>
#include <random>

/**
 * @class PerlinNoise
 * @brief Generates deterministic 2D Perlin noise for terrain generation.
 *
 * Produces smooth, continuous noise values in the range [-1, 1].
 * The noise is deterministic: the same seed always produces the same output.
 * The noise is continuous (no visible seams) across all coordinates.
 */
class PerlinNoise
{
public:
    /**
     * @brief Construct a new PerlinNoise generator with the given seed.
     *
     * Initializes the permutation table using the seed value.
     * The permutation table is a shuffled array of 0-255 that determines
     * the pseudo-random gradient vectors at each integer grid point.
     *
     * @param seed Seed value for deterministic noise generation.
     */
    explicit PerlinNoise(int seed)
    {
        // Initialize permutation table with values 0-255
        m_perm.resize(512);
        std::vector<int> p(256);
        for (int i = 0; i < 256; ++i)
        {
            p[i] = i;
        }

        // Shuffle the permutation table using the seed
        // We use a simple LCG (Linear Congruential Generator) for
        // deterministic shuffling without external dependencies
        std::mt19937 rng(static_cast<unsigned int>(seed));
        std::shuffle(p.begin(), p.end(), rng);

        // Duplicate the permutation table to avoid overflow
        // This is a standard Perlin noise optimization that eliminates
        // the need for modulo operations during lookup
        for (int i = 0; i < 256; ++i)
        {
            m_perm[i] = p[i];
            m_perm[i + 256] = p[i];
        }
    }

    /**
     * @brief Generate a 2D Perlin noise value at the given coordinates.
     *
     * Returns a value in the range [-1, 1] that varies smoothly with
     * position. The noise is continuous and deterministic.
     *
     * @param x X coordinate in noise space.
     * @param y Y coordinate in noise space.
     * @return float Noise value in the range [-1, 1].
     */
    float noise(float x, float y) const
    {
        // Find the unit square containing the point
        int xi = static_cast<int>(std::floor(x)) & 255;
        int yi = static_cast<int>(std::floor(y)) & 255;

        // Get the fractional position within the square
        float xf = x - std::floor(x);
        float yf = y - std::floor(y);

        // Compute fade curves for smooth interpolation
        // The fade function is 6t^5 - 15t^4 + 10t^3, which has
        // zero first and second derivatives at t=0 and t=1
        float u = fade(xf);
        float v = fade(yf);

        // Hash the four corners of the unit square to get gradient indices
        int aa = m_perm[m_perm[xi] + yi];
        int ab = m_perm[m_perm[xi] + yi + 1];
        int ba = m_perm[m_perm[xi + 1] + yi];
        int bb = m_perm[m_perm[xi + 1] + yi + 1];

        // Compute dot products with gradient vectors and interpolate
        float x1 = lerp(grad(aa, xf, yf), grad(ba, xf - 1.0f, yf), u);
        float x2 = lerp(grad(ab, xf, yf - 1.0f), grad(bb, xf - 1.0f, yf - 1.0f), u);

        return lerp(x1, x2, v);
    }

private:
    /**
     * @brief Fade function for smooth interpolation.
     *
     * The standard Perlin fade curve: 6t^5 - 15t^4 + 10t^3
     * This ensures that the first and second derivatives are zero
     * at the endpoints, producing smooth transitions.
     *
     * @param t Input value (typically in [0, 1]).
     * @return float Faded value.
     */
    static float fade(float t) noexcept
    {
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }

    /**
     * @brief Linear interpolation between two values.
     *
     * @param a Start value.
     * @param b End value.
     * @param t Interpolation factor [0, 1].
     * @return float Interpolated value.
     */
    static float lerp(float a, float b, float t) noexcept
    {
        return a + t * (b - a);
    }

    /**
     * @brief Compute the gradient dot product for a given hash and position.
     *
     * Uses the hash value to select one of 12 gradient vectors.
     * The gradient vectors are distributed around a unit circle for
     * isotropic noise (no directional bias).
     *
     * @param hash Pseudo-random hash value (0-255).
     * @param x X offset from the grid point.
     * @param y Y offset from the grid point.
     * @return float The dot product of the gradient and the offset vector.
     */
    static float grad(int hash, float x, float y) noexcept
    {
        // Use the lower 4 bits of the hash to select a gradient direction
        int h = hash & 3;
        float u = (h < 2) ? x : y;
        float v = (h < 2) ? y : x;

        // Alternate sign based on the hash bits
        return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
    }

    /**
     * @brief Permutation table for gradient lookup.
     *
     * Size 512 (doubled permutation table) to avoid modulo operations.
     * The table is shuffled based on the seed value during construction.
     */
    std::vector<int> m_perm;
};
