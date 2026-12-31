@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo Failed to initialize Visual Studio 18 x64 environment.
    exit /b 1
)
if not exist build mkdir build
cl /nologo /std:c++20 /O2 /EHsc /W3 /DNOMINMAX /Fe:Syxhold.exe /Fo:build\ ^
    src\main.cpp src\map.cpp src\sim.cpp src\atlas.cpp src\renderer.cpp src\ui.cpp src\audio.cpp src\save.cpp ^
    user32.lib gdi32.lib opengl32.lib winmm.lib
if errorlevel 1 exit /b 1
echo Build succeeded: Syxhold.exe
