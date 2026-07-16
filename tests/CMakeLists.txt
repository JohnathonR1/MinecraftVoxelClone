add_executable(VoxelCoreTests
    VoxelCoreTests.cpp
)

target_link_libraries(VoxelCoreTests PRIVATE VoxelCore)
enable_project_warnings(VoxelCoreTests)

add_test(NAME voxel_core_tests COMMAND VoxelCoreTests)

# Serializer tests use paths relative to the current directory. Keeping their
# temporary saves inside the build tree prevents tests from touching real worlds.
set_tests_properties(voxel_core_tests PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)
