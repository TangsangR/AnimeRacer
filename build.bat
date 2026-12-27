@echo off
setlocal
cd /d "%~dp0"

rem Native C++ build - no engine, no runtime redistributables, no extra DLLs.
set CXX=g++
set FLAGS=-std=c++17 -O2 -mwindows -static-libgcc -static-libstdc++ -I src -I deps

%CXX% %FLAGS% src/main.cpp src/game.cpp src/render.cpp src/glb.cpp src/json.cpp src/audio.cpp ^
  -o AnimeRacer.exe -lopengl32 -lglu32 -lwinmm -luser32 -lgdi32 -lkernel32

if errorlevel 1 (
  echo.
  echo BUILD FAILED
  exit /b 1
)
echo.
echo BUILD OK -^> AnimeRacer.exe
dir AnimeRacer.exe
endlocal
