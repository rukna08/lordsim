cmake_minimum_required(VERSION 3.16)
project(Syxhold LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(Syxhold
    src/main.cpp
    src/map.cpp
    src/sim.cpp
    src/atlas.cpp
    src/renderer.cpp
    src/ui.cpp
    src/audio.cpp
    src/save.cpp
)

if(WIN32)
    target_compile_definitions(Syxhold PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(Syxhold PRIVATE opengl32 user32 gdi32 winmm)
endif()
