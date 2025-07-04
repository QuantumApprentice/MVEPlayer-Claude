cmake_minimum_required(VERSION 3.25)
project(QMVEPlayer_Claude)

set(CMAKE_CXX_STANDARD 17)

# Find SDL2
# find_package(SDL2 REQUIRED)

set(EXE_NAME "QMVEPlayer_Claude")
add_executable(${EXE_NAME})

target_sources(
    ${EXE_NAME} PRIVATE
    main.cpp
)

# Link SDL2 libraries
# target_link_libraries(${EXE_NAME} PRIVATE SDL2::SDL2main SDL2::SDL2)
