// =============================================================================
// Vertex Shader
// =============================================================================
// This shader processes each vertex of the 3D geometry. It transforms vertex
// positions from object space to clip space using the Model-View-Projection
// (MVP) matrix, and passes UV texture coordinates to the fragment shader.
//
// It also computes the view-space position of each vertex for use in
// distance fog calculations in the fragment shader.
//
// OpenGL 4.6 Core Profile - GLSL 460
// =============================================================================

#version 460 core

// --- Input Attributes (from VBO) ---
// Vertex position in object/local space (x, y, z)
layout(location = 0) in vec3 aPosition;

// Vertex UV texture coordinates (u, v) - block-local space [0, w] x [0, h]
// For a single-block face, this is [0, 1] x [0, 1].
// For a greedy-merged quad spanning w x h blocks, this is [0, w] x [0, h].
// The fragment shader uses fract(vUV) to get the position within a single block.
layout(location = 1) in vec2 aUV;

// Tile UV coordinates (tileCol, tileRow) - which tile in the atlas grid to sample
// The fragment shader maps from block-local UV to atlas coordinates:
//   atlasU = (tileCol + fract(uv.x)) * ATLAS_TILE_SIZE
//   atlasV = (tileRow + fract(uv.y)) * ATLAS_TILE_SIZE
layout(location = 2) in vec2 aTileUV;

// --- Uniforms (set from C++ code) ---
// Model matrix: transforms from object space to world space
uniform mat4 uModel;

// View matrix: transforms from world space to camera/view space
uniform mat4 uView;

// Projection matrix: transforms from view space to clip space
uniform mat4 uProjection;

// --- Output to Fragment Shader ---
// UV texture coordinates interpolated across the triangle surface
// In block-local space: integer part = block index, fractional part = position within block
out vec2 vUV;

// Tile UV coordinates interpolated across the triangle surface
// tileCol = which column in the atlas grid, tileRow = which row in the atlas grid
out vec2 vTileUV;

// View-space position (for fog calculations in fragment shader)
// This is the vertex position after model and view transforms,
// but before projection. The fragment shader uses the distance
// from the camera (in view space) to compute fog blending.
out vec3 vViewPos;

// World-space position (for block boundary grid lines in fragment shader)
// This is the vertex position after the model transform only.
// The fragment shader uses fract(worldPos) to detect near-integer
// boundaries, which creates subtle grid lines between blocks.
out vec3 vWorldPos;

// =============================================================================
// Main Entry Point
// =============================================================================
void main()
{
    // Calculate the world-space position (model transform only)
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vWorldPos = worldPos.xyz;

    // Calculate the final clip-space position by applying the MVP transform:
    // 1. Model:    object space  -> world space
    // 2. View:     world space   -> view/camera space
    // 3. Projection: view space -> clip space (NDC)
    gl_Position = uProjection * uView * worldPos;

    // Calculate the view-space position for fog calculations.
    // The view-space position has the camera at the origin, with the
    // camera looking down the -Z axis. The distance from the origin
    // in view space is the distance from the camera.
    vec4 viewPos = uView * worldPos;
    vViewPos = viewPos.xyz;

    // Pass the UV coordinates to the fragment shader for interpolation
    vUV = aUV;

    // Pass the tile UV coordinates to the fragment shader for interpolation
    // These are constant across all vertices of the same block type/face
    vTileUV = aTileUV;
}
