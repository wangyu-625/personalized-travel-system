cmake_minimum_required(VERSION 3.16)
project(PersonalizedTravelSystem VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ---------------------------------------------------------------------------
# algo_core: 纯 C11 静态库，三人的 src/core/*.c 全部自动纳入
# ---------------------------------------------------------------------------
file(GLOB CORE_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.c")

add_library(algo_core STATIC ${CORE_SRCS})
target_include_directories(algo_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_options(algo_core PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall -Wextra>
    $<$<C_COMPILER_ID:MSVC>:/W3>
)

# ---------------------------------------------------------------------------
# 可执行空壳：Qt6 就绪时构建 GUI，否则构建控制台空壳，保证 W1 即可 cmake --build
# ---------------------------------------------------------------------------
find_package(Qt6 QUIET COMPONENTS Widgets Sql Network)

add_executable(travel_app src/app/main.cpp)
set_target_properties(travel_app PROPERTIES OUTPUT_NAME "run")
target_link_libraries(travel_app PRIVATE algo_core)

if(Qt6_FOUND)
    target_compile_definitions(travel_app PRIVATE HAVE_QT6)
    target_link_libraries(travel_app PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network)
else()
    message(STATUS "Qt6 not found: building console stub only (GUI target enabled once Qt6 is installed).")
endif()
