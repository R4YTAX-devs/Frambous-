cmake_minimum_required(VERSION 3.22)
project(game C CXX)

include(FetchContent)
set(PLATFORM "Android" CACHE STRING "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
FetchContent_MakeAvailable(raylib)

add_library(game SHARED main.cpp)
target_compile_options(game PRIVATE -O3)
target_link_options(game PRIVATE -u ANativeActivity_onCreate)
target_link_libraries(game raylib)
