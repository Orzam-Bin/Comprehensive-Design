# cmake needs this line
cmake_minimum_required(VERSION 3.5)

# Define project name
project(myplacement)

# 任务4 的二次方程求解器要做上亿次浮点运算，默认（无优化标志）会慢好几倍。
# 没指定构建类型时一律用 Release。
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- 任务5：FFTW3 ----
# ePlace 的密度梯度需要 DCT-II/DCT-III。系统 FFTW3 已在课程环境确认可用；
# 换机器时如果找不到，按下面的提示安装，不要静默降级。
find_path(FFTW3_INCLUDE_DIR fftw3.h)
find_library(FFTW3_LIBRARY NAMES fftw3)
if(NOT FFTW3_INCLUDE_DIR OR NOT FFTW3_LIBRARY)
    message(FATAL_ERROR
        "任务5 需要 FFTW3（找不到 fftw3.h 或 libfftw3）。\n"
        "  Debian/Ubuntu: sudo apt install libfftw3-dev")
endif()
message(STATUS "FFTW3 include: ${FFTW3_INCLUDE_DIR}")
message(STATUS "FFTW3 library: ${FFTW3_LIBRARY}")

# Declare the executable target built from your sources
add_executable(
    myplace
    ${PROJECT_SOURCE_DIR}/src/myplace_main.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/myplace.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/sparse_solver.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/quadratic.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/clustering.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/eplace.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/density.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/density_grad.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/wirelength.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/dct.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/abacus.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/legalize.cpp
    ${PROJECT_SOURCE_DIR}/src/PlaceData/bookshelf.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/plot.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/transform.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/render.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/gdsii.cpp
)
include_directories (
    ${PROJECT_SOURCE_DIR}/src/MyPlace
    ${PROJECT_SOURCE_DIR}/src/PlaceData
    ${PROJECT_SOURCE_DIR}/src/Plot
    ${PROJECT_SOURCE_DIR}/src/Common
    ${PROJECT_SOURCE_DIR}/third_party/CImg
    ${FFTW3_INCLUDE_DIR}
    )

target_link_libraries(myplace "-lpthread -lm -ldl -lX11")
target_link_libraries(myplace ${FFTW3_LIBRARY})

# ---- 任务4 单元测试 ----
# 测试只覆盖算法层，所以不链接 myplace_main.cpp 与 Plot/，
# 这样它也不需要 CImg 和 X11。
enable_testing()
add_executable(
    myplace_tests
    ${PROJECT_SOURCE_DIR}/tests/unit/test_task4.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/myplace.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/sparse_solver.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/quadratic.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/clustering.cpp
)
add_test(NAME task4_unit_tests COMMAND myplace_tests)

# ---- 任务5 单元测试（骨架） ----
# 目前只验证测试框架与公共数据结构；density / dct / wirelength 等模块
# 加进来之后，把对应的 .cpp 和测试用例补到下面。
add_executable(
    task5_tests
    ${PROJECT_SOURCE_DIR}/tests/unit/test_task5.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/myplace.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/sparse_solver.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/quadratic.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/clustering.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/eplace.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/density.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/density_grad.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/wirelength.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/dct.cpp
)
target_link_libraries(task5_tests ${FFTW3_LIBRARY})
add_test(NAME task5_unit_tests COMMAND task5_tests)

# ---- 任务6 单元测试 ----
# 先只验证 CImg/BMP 可用；后续 commit 再把 transform / render / plot 源加进来。
# 只链接 CImg 需要的系统库，不引入 libpng 等新依赖。
add_executable(
    task6_tests
    ${PROJECT_SOURCE_DIR}/tests/unit/test_task6.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/transform.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/render.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/plot.cpp
    ${PROJECT_SOURCE_DIR}/src/Plot/gdsii.cpp
)
target_link_libraries(task6_tests "-lpthread -lm -ldl -lX11")
add_test(NAME task6_unit_tests COMMAND task6_tests)

# ---- 任务7 单元测试 ----
# 合法化只依赖 PlaceData 与 myplace.cpp 的 HPWL/边界工具，
# 不需要 CImg、FFTW3 或解析层。
add_executable(
    task7_tests
    ${PROJECT_SOURCE_DIR}/tests/unit/test_task7.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/myplace.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/abacus.cpp
    ${PROJECT_SOURCE_DIR}/src/MyPlace/legalize.cpp
)
add_test(NAME task7_unit_tests COMMAND task7_tests)
