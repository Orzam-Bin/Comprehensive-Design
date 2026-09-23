# cmake needs this line
cmake_minimum_required(VERSION 3.5)

# Define project name
project(myplacement)

# 任务4 的二次方程求解器要做上亿次浮点运算，默认（无优化标志）会慢好几倍。
# 没指定构建类型时一律用 Release。
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Declare the executable target built from your sources
add_executable(
    myplace
    myplace_main.cpp
    ${PROJECT_SOURCE_DIR}/MyPlace/myplace.cpp
    ${PROJECT_SOURCE_DIR}/MyPlace/sparse_solver.cpp
    ${PROJECT_SOURCE_DIR}/MyPlace/quadratic.cpp
    ${PROJECT_SOURCE_DIR}/MyPlace/clustering.cpp
    ${PROJECT_SOURCE_DIR}/PlaceData/bookshelf.cpp
    ${PROJECT_SOURCE_DIR}/Plot/plot.cpp
)
include_directories (
    ${PROJECT_SOURCE_DIR}/MyPlace
    ${PROJECT_SOURCE_DIR}/PlaceData
    ${PROJECT_SOURCE_DIR}/Plot
    ${PROJECT_SOURCE_DIR}/Common
    ${PROJECT_SOURCE_DIR}/Library/CImg
    )

target_link_libraries(myplace "-lpthread -lm -ldl -lX11")
