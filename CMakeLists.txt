cmake_minimum_required(VERSION 3.16)
project(synth LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(raylib REQUIRED)

add_executable(synth main.cpp)
add_executable(render_wav temp/render_wav.cpp)

target_link_libraries(synth PRIVATE raylib)