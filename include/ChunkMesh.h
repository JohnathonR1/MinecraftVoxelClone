// =============================================================================
// ChunkMesh.h
// =============================================================================
// Purpose: Represents a renderable mesh generated from a Chunk's voxel data.
//
// A ChunkMesh owns the GPU resources (VAO, VBO, EBO) needed to render the
// visible faces of a chunk. It is created by ChunkMeshBuilder, which converts
// the voxel data into vertex and index data, and then this class uploads
// that data to the GPU.
//
// Why this class exists:
//   - Separates GPU resource management from mesh generation logic
//   - Owns OpenGL objects with proper RAII-style cleanup
//   - Provides a clean render() interface for the Renderer
//   - Can be reused (rebuild mesh when chunk data changes)
//
// How it communicates with other systems:
//   - ChunkMeshBuilder creates the vertex/index data and calls upload()
//   - Renderer calls render() during the main render pass
//   - The main loop destroys and rebuilds meshes when chunks change
// =============================================================================

#pragma once

#include <vector>
#include <glm/glm.hpp>

/**
 * @struct MeshVertex
 * @brief A single vertex in the chunk mesh.
 *
 * Contains position (x, y, z), UV texture coordinates (u, v), and tile
 * coordinates (tileCol, tileRow) for texture atlas sampling.
 *
 * UV Coordinate System:
 *   uv stores the position within the block face in "block-local" space.
 *   For a single-block face, uv ranges from [0,0] to [1,1].
 *   For a greedy-merged quad spanning w×h blocks, uv ranges from
 *   [0,0] to [w,h]. The fragment shader uses fract(vUV) to get the
 *   position within a single block [0,1].
 *
 *   tileUV stores the tile column and row in the atlas grid.
 *   The fragment shader maps from block-local UV to atlas coordinates:
 *     atlasU = (tileCol + fract(uv.x)) * ATLAS_TILE_SIZE
 *     atlasV = (tileRow + fract(uv.y)) * ATLAS_TILE_SIZE
 *
 * This matches the vertex shader's input layout:
 *   layout(location = 0) in vec3 aPosition;
 *   layout(location = 1) in vec2 aUV;
 *   layout(location = 2) in vec2 aTileUV;
 */
struct MeshVertex
{
    glm::vec3 position;  ///< Vertex position in world space
    glm::vec2 uv;        ///< Block-local UV coordinates (0 to w, 0 to h)
    glm::vec2 tileUV;    ///< Tile column/row in the atlas grid (col, row)
};

/**
 * @class ChunkMesh
 * @brief Manages GPU resources for a renderable chunk mesh.
 *
 * Stores vertex and index data on the CPU side, and manages the
 * corresponding OpenGL buffer objects (VAO, VBO, EBO) on the GPU side.
 */
class ChunkMesh
{
public:
    /**
     * @brief Construct an empty ChunkMesh.
     *
     * No GPU resources are allocated until upload() is called.
     */
    ChunkMesh();

    /**
     * @brief Destroy the ChunkMesh and free GPU resources.
     */
    ~ChunkMesh();

    // Delete copy semantics (manages unique OpenGL resources)
    ChunkMesh(const ChunkMesh&) = delete;
    ChunkMesh& operator=(const ChunkMesh&) = delete;

    // Allow move semantics
    ChunkMesh(ChunkMesh&& other) noexcept;
    ChunkMesh& operator=(ChunkMesh&& other) noexcept;

    // =========================================================================
    // Data Access
    // =========================================================================

    /**
     * @brief Get a reference to the vertex data vector.
     *
     * Used by ChunkMeshBuilder to populate the mesh data.
     *
     * @return std::vector<MeshVertex>& Reference to the vertices.
     */
    std::vector<MeshVertex>& getVertices() { return m_vertices; }

    /**
     * @brief Get a reference to the index data vector.
     *
     * Used by ChunkMeshBuilder to populate the mesh data.
     *
     * @return std::vector<unsigned int>& Reference to the indices.
     */
    std::vector<unsigned int>& getIndices() { return m_indices; }

    /**
     * @brief Get the number of vertices in this mesh.
     *
     * @return size_t Vertex count.
     */
    size_t getVertexCount() const { return m_vertices.size(); }

    /**
     * @brief Get the number of indices in this mesh.
     *
     * @return size_t Index count.
     */
    size_t getIndexCount() const { return m_indices.size(); }

    /**
     * @brief Get the number of triangles in this mesh.
     *
     * Each triangle is defined by 3 indices.
     *
     * @return size_t Triangle count.
     */
    size_t getTriangleCount() const { return m_indices.size() / 3; }

    // =========================================================================
    // GPU Management
    // =========================================================================

    /**
     * @brief Upload vertex and index data to the GPU.
     *
     * Creates or updates the VAO, VBO, and EBO with the current
     * vertex and index data. Must be called after the mesh data
     * has been populated by ChunkMeshBuilder.
     *
     * After calling upload(), the CPU-side data can be cleared
     * to save memory (the GPU has its own copy).
     */
    void upload();

    /**
     * @brief Render the mesh using indexed drawing.
     *
     * Binds the VAO and issues a glDrawElements call.
     * The shader must be bound and uniforms set before calling this.
     */
    void render() const;

    /**
     * @brief Check if the mesh has valid GPU resources.
     *
     * @return true if the mesh has been uploaded and is ready to render.
     */
    bool isValid() const { return m_vao != 0; }

    /**
     * @brief Free GPU resources without destroying the CPU data.
     *
     * Allows the mesh to be rebuilt and re-uploaded later.
     */
    void cleanup();

private:
    /**
     * @brief Create OpenGL buffer objects and upload data.
     *
     * Sets up VAO, VBO, and EBO with the current vertex and index data.
     */
    void createBuffers();

    /**
     * @brief Delete OpenGL buffer objects.
     */
    void destroyBuffers();

    // =========================================================================
    // CPU-side Data
    // =========================================================================

    std::vector<MeshVertex>    m_vertices;  ///< Vertex data (positions + colors)
    std::vector<unsigned int>  m_indices;   ///< Index data (triangle definitions)

    // =========================================================================
    // GPU-side Resources (OpenGL handles)
    // =========================================================================

    unsigned int m_vao;  ///< Vertex Array Object handle
    unsigned int m_vbo;  ///< Vertex Buffer Object handle
    unsigned int m_ebo;  ///< Element Buffer Object handle
};
