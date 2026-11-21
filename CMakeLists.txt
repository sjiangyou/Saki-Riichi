cmake_minimum_required(VERSION 3.20)

project(Riichi VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(Riichi
    src/Riichi.cpp
    src/Player.cpp
    src/Wall.cpp
    src/Hand.cpp
)
