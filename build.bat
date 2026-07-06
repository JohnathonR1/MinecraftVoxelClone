@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64
cd /d "c:\Everything\CodeProjects\Minecraft\build2"
MSBuild.exe MinecraftVoxelEngine.sln /p:Configuration=Release


