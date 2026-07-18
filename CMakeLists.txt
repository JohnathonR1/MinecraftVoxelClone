cmake_minimum_required(VERSION 3.20)
project(MinecraftVoxelEngine VERSION 1.0.0 LANGUAGES CXX)

include(CTest)

# =============================================================================
# C++ Standard
# =============================================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# =============================================================================
# Build Type Defaults
# =============================================================================
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# =============================================================================
# Dependencies - Using vcpkg
# =============================================================================
# GLFW: Window creation, input handling, OpenGL context management
find_package(glfw3 CONFIG REQUIRED)

# GLAD: OpenGL function pointer loading (4.6 core profile)
find_package(glad CONFIG REQUIRED)

# GLM: Mathematics library for vectors, matrices, and transforms
find_package(glm CONFIG REQUIRED)

# stb_image: Image loading for future texture support (header-only)
# No find_package needed - we include the header directly

# =============================================================================
# Source Files
# =============================================================================
set(CORE_SOURCES
    src/Chunk.cpp
    src/ChunkGeneration.cpp
    src/ChunkSerializer.cpp
    src/WorldManager.cpp
)

set(GAME_SOURCES
    src/main.cpp
    src/Window.cpp
    src/InputManager.cpp
    src/Camera.cpp
    src/Shader.cpp
    src/Renderer.cpp
    src/ChunkMesh.cpp
    src/ChunkMeshBuilder.cpp
    src/GreedyMeshBuilder.cpp
    src/World.cpp
    src/Raycast.cpp
    src/PlayerController.cpp
    src/EntityManager.cpp
    src/TestMob.cpp
    src/MiningSystem.cpp
    src/HostileMob.cpp
)

set(HEADERS
    include/Window.h
    include/InputManager.h
    include/Camera.h
    include/Shader.h
    include/Renderer.h
    include/BitmapFont5x7.h
    include/Block.h
    include/ChunkConstants.h
    include/Chunk.h
    include/ChunkGeneration.h
    include/ChunkMesh.h
    include/ChunkMeshBuilder.h
    include/GreedyMeshBuilder.h
    include/ChunkPosition.h
    include/World.h
    include/Raycast.h
    include/PlayerController.h
    include/ChunkSerializer.h
    include/WorldManager.h
    include/Entity.h
    include/EntityManager.h
    include/TestMob.h
    include/MiningSystem.h
    include/HostileMob.h
)

# =============================================================================
# CPU-Only Core Library
# =============================================================================
add_library(VoxelCore STATIC ${CORE_SOURCES})

target_include_directories(VoxelCore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# =============================================================================
# Executable Target
# =============================================================================
add_executable(${PROJECT_NAME} ${GAME_SOURCES} ${HEADERS})

# =============================================================================
# Include Directories
# =============================================================================
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# =============================================================================
# Link Libraries
# =============================================================================
target_link_libraries(${PROJECT_NAME} PRIVATE
    VoxelCore
    glfw
    glad::glad
    glm::glm
)

# =============================================================================
# Copy Shaders to Build Directory
# =============================================================================
# Copy shaders to the build output directory so the executable can find them
# at runtime. This uses a post-build command to copy to the correct config dir.
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/shaders"
    COMMENT "Copying shaders to output directory..."
)

# =============================================================================
# Copy GLFW DLL to Build Directory (Windows only)
# =============================================================================
# GLFW is distributed as a shared library (DLL) on Windows.
# We need to copy it to the output directory for the executable to run.
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<SHELL_PATH:$<TARGET_FILE:glfw>>"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        COMMENT "Copying GLFW DLL to output directory..."
    )
endif()

# =============================================================================
# Compiler Warnings
# =============================================================================
function(enable_project_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

enable_project_warnings(VoxelCore)
enable_project_warnings(${PROJECT_NAME})

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
