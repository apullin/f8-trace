cmake_minimum_required(VERSION 3.13)

project(f8-trace C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(f8-trace
    src/main.cpp
    src/f8_exec.c
    src/f8_state.c
    src/f8_disasm.c
)

target_include_directories(f8-trace PRIVATE include)
