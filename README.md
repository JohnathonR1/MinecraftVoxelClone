# Minecraft Voxel Engine

This project is a small Minecraft-inspired voxel game written in C++20. It uses
GLFW to create the window, GLAD to call OpenGL, and GLM for vector and matrix
math.

## Source of truth

- `include/` contains declarations and shared data definitions.
- `src/` contains the game implementation. `src/Renderer.cpp` is the only
  authoritative renderer implementation.
- `shaders/` contains the GLSL files copied beside the executable at build time.
- `VOXEL_MILESTONES.md` is the historical feature roadmap.

Generated executables, DLLs, build folders, and saved worlds are intentionally
not stored in Git.

## Prerequisites on Windows

Install:

1. Visual Studio 2022 with the **Desktop development with C++** workload.
2. CMake 3.20 or newer.
3. [vcpkg](https://github.com/microsoft/vcpkg) in a directory outside this
   repository.

Bootstrap vcpkg once, then set `VCPKG_ROOT` to its directory. For example, in
PowerShell:

```powershell
$env:VCPKG_ROOT = "C:\vcpkg"
```

The tracked `vcpkg.json` file is the dependency shopping list. Its
`builtin-baseline` locks the dependency versions used by local builds and CI.

## Configure and build

Run these commands from the repository root:

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-debug
```

For an optimized build, replace `windows-debug` with `windows-release`.

The Debug executable is created at:

```text
build/windows-msvc/Debug/MinecraftVoxelEngine.exe
```

The Release executable is in the corresponding `Release` directory. CMake
copies the shaders and required GLFW DLL beside the executable automatically.

## Run tests

After configuring and building, run:

```powershell
ctest --preset windows-debug
```

The tests are headless: they exercise CPU-only game systems without opening an
OpenGL window.

## Run the game

```powershell
& ".\build\windows-msvc\Debug\MinecraftVoxelEngine.exe"
```

Worlds are stored under `saves/` relative to the current working directory.
That directory is ignored by Git.

## UTF-8 notes for Windows PowerShell

The repository documentation is UTF-8. Windows PowerShell 5 may guess the wrong
encoding when reading a UTF-8 file without a byte-order mark. If punctuation
looks garbled, specify the encoding explicitly:

```powershell
Get-Content -Encoding utf8 .\VOXEL_MILESTONES.md
```
