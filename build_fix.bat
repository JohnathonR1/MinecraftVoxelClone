@echo off
cd /d "c:\Everything\CodeProjects\Minecraft\build2"
"C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" MinecraftVoxelEngine.sln /p:Configuration=Release
