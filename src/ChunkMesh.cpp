// =============================================================================
// ChunkMesh.cpp
// =============================================================================
// Implementation of the ChunkMesh class.
//
// This file handles:
//   - OpenGL buffer creation (VAO, VBO, EBO) for chunk mesh data
//   - Uploading vertex and index data to the GPU
//   - Rendering the mesh via indexed drawing
//   - Proper cleanup of GPU resources
// =============================================================================

#include "ChunkMesh.h"

#include <glad/glad.h>

#include <iostream>
#include <chrono>   // PROFILING: high_resolution_clock for mesh upload timing

// PROFILING: Extern declarations for profiling globals defined in World.cpp.
// These are used to accumulate mesh upload timing during block edit operations.
extern bool g_profilingActive;
extern double g_profMeshUpload;


// =============================================================================
// Constructor / Destructor
// =============================================================================

ChunkMesh::ChunkMesh()
    : m_vao(0)
    , m_vbo(0)
    , m_ebo(0)
{
}

ChunkMesh::~ChunkMesh()
{
    destroyBuffers();
}

// =============================================================================
// Move Semantics
// =============================================================================

ChunkMesh::ChunkMesh(ChunkMesh&& other) noexcept
    : m_vertices(std::move(other.m_vertices))
    , m_indices(std::move(other.m_indices))
    , m_vao(other.m_vao)
    , m_vbo(other.m_vbo)
    , m_ebo(other.m_ebo)
{
    // Invalidate the source object's GPU handles so its destructor
    // doesn't delete the resources we just took ownership of
    other.m_vao = 0;
    other.m_vbo = 0;
    other.m_ebo = 0;
}

ChunkMesh& ChunkMesh::operator=(ChunkMesh&& other) noexcept
{
    if (this != &other)
    {
        // Free our current GPU resources
        destroyBuffers();

        // Move CPU data
        m_vertices = std::move(other.m_vertices);
        m_indices  = std::move(other.m_indices);

        // Steal GPU resources
        m_vao = other.m_vao;
        m_vbo = other.m_vbo;
        m_ebo = other.m_ebo;

        // Invalidate the source
        other.m_vao = 0;
        other.m_vbo = 0;
        other.m_ebo = 0;
    }
    return *this;
}

// =============================================================================
// GPU Management
// =============================================================================

void ChunkMesh::upload()
{
    // PROFILING: Start timer for mesh upload (VAO/VBO/EBO creation + data transfer)
    auto profUploadStart = std::chrono::high_resolution_clock::now();

    // If we already have GPU resources, free them before creating new ones
    if (m_vao != 0)
    {
        destroyBuffers();
    }

    // Only create buffers if we have data to upload
    if (m_vertices.empty())
    {
        return;
    }

    createBuffers();

    // PROFILING: Record mesh upload time
    auto profUploadEnd = std::chrono::high_resolution_clock::now();
    if (g_profilingActive)
    {
        g_profMeshUpload += std::chrono::duration<double, std::milli>(profUploadEnd - profUploadStart).count();
    }

}


void ChunkMesh::render() const
{
    if (m_vao == 0 || m_indices.empty())
    {
        return;  // Nothing to render
    }

    // Bind the VAO (which also binds the VBO and EBO)
    glBindVertexArray(m_vao);

    // Issue the indexed draw call
    // GL_TRIANGLES: each set of 3 indices forms one triangle
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(m_indices.size()),
                   GL_UNSIGNED_INT, nullptr);

    // Unbind the VAO
    glBindVertexArray(0);
}

void ChunkMesh::cleanup()
{
    destroyBuffers();

    // Optionally clear CPU data too
    m_vertices.clear();
    m_vertices.shrink_to_fit();
    m_indices.clear();
    m_indices.shrink_to_fit();
}

// =============================================================================
// Private Methods
// =============================================================================

void ChunkMesh::createBuffers()
{
    // --- Generate and bind the Vertex Array Object (VAO) ---
    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);

    // --- Generate and bind the Vertex Buffer Object (VBO) ---
    glGenBuffers(1, &m_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

    // Upload vertex data to the GPU
    glBufferData(GL_ARRAY_BUFFER,
                 m_vertices.size() * sizeof(MeshVertex),
                 m_vertices.data(),
                 GL_STATIC_DRAW);

    // --- Generate and bind the Element Buffer Object (EBO) ---
    glGenBuffers(1, &m_ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);

    // Upload index data to the GPU
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 m_indices.size() * sizeof(unsigned int),
                 m_indices.data(),
                 GL_STATIC_DRAW);

    // --- Set up vertex attribute pointers ---
    // These match the vertex shader's input layout:
    //   layout(location = 0) in vec3 aPosition;
    //   layout(location = 1) in vec2 aUV;
    //   layout(location = 2) in vec2 aTileUV;

    // Attribute 0: Position (vec3)
    //   - Location: 0
    //   - Size: 3 components (x, y, z)
    //   - Type: GL_FLOAT
    //   - Stride: sizeof(MeshVertex) = 28 bytes (vec3 + vec2 + vec2)
    //   - Offset: 0 (position is at the start of MeshVertex)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                          sizeof(MeshVertex), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(0);

    // Attribute 1: UV (vec2)
    //   - Location: 1
    //   - Size: 2 components (u, v)
    //   - Type: GL_FLOAT
    //   - Stride: sizeof(MeshVertex) = 28 bytes
    //   - Offset: offsetof(MeshVertex, uv) = 12 bytes (after glm::vec3 position)
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE,
                          sizeof(MeshVertex),
                          reinterpret_cast<void*>(sizeof(glm::vec3)));
    glEnableVertexAttribArray(1);

    // Attribute 2: Tile UV (vec2) - tile column/row in the atlas grid
    //   - Location: 2
    //   - Size: 2 components (tileCol, tileRow)
    //   - Type: GL_FLOAT
    //   - Stride: sizeof(MeshVertex) = 28 bytes
    //   - Offset: offsetof(MeshVertex, tileUV) = 20 bytes (after vec3 + vec2)
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE,
                          sizeof(MeshVertex),
                          reinterpret_cast<void*>(sizeof(glm::vec3) + sizeof(glm::vec2)));
    glEnableVertexAttribArray(2);

    // --- Unbind the VAO ---
    glBindVertexArray(0);
}

void ChunkMesh::destroyBuffers()
{
    // Delete OpenGL resources in reverse order of creation
    if (m_ebo != 0)
    {
        glDeleteBuffers(1, &m_ebo);
        m_ebo = 0;
    }

    if (m_vbo != 0)
    {
        glDeleteBuffers(1, &m_vbo);
        m_vbo = 0;
    }

    if (m_vao != 0)
    {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}
