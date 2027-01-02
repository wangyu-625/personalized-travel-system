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
# S4 数据访问层：dbmanager（纯 C + SQLite，不依赖 Qt，可独立单测）
# ---------------------------------------------------------------------------
find_package(SQLite3 QUIET)
if(NOT SQLite3_FOUND)
    # 回退：直接找库（MinGW/MSYS 环境常见）
    find_library(SQLITE3_LIBRARIES NAMES sqlite3 sqlite3.lib)
    find_path(SQLITE3_INCLUDE_DIRS NAMES sqlite3.h)
endif()

add_library(dbmanager STATIC "${CMAKE_CURRENT_SOURCE_DIR}/src/app/dbmanager.c")
target_include_directories(dbmanager PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
if(SQLite3_FOUND)
    if(TARGET SQLite3::SQLite3)
        target_link_libraries(dbmanager PUBLIC SQLite3::SQLite3)
    else()
        target_link_libraries(dbmanager PUBLIC SQLite::SQLite3)
    endif()
elseif(SQLITE3_LIBRARIES AND SQLITE3_INCLUDE_DIRS)
    target_include_directories(dbmanager PUBLIC ${SQLITE3_INCLUDE_DIRS})
    target_link_libraries(dbmanager PUBLIC ${SQLITE3_LIBRARIES})
else()
    message(WARNING "sqlite3 not found: dbmanager target will not link (install sqlite3 dev libs).")
endif()
target_compile_options(dbmanager PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall -Wextra>
    $<$<C_COMPILER_ID:MSVC>:/W3>
)
# dbmanager 调用 algo_core 的 huff_encode/huff_decode（日记压缩落盘），
# 显式声明依赖，保证静态库链接顺序正确。
target_link_libraries(dbmanager PUBLIC algo_core)

# ---------------------------------------------------------------------------
# 可执行：Qt6 就绪时构建 GUI（U1 主框架 + S6 services），否则控制台空壳，
# 保证 W1 起「无 Qt 也能 cmake --build」的性质不被破坏。
# ---------------------------------------------------------------------------
find_package(Qt6 QUIET COMPONENTS Widgets Sql Network)

set(APP_SRCS src/app/main.cpp)
if(Qt6_FOUND)
    list(APPEND APP_SRCS
        src/app/services/convert.cpp
        src/app/services/services.cpp
        src/app/ui/mapcanvas.cpp
        src/app/ui/navpage.cpp
        src/app/ui/mainwindow.cpp
        src/app/ui/mainwindow.h   # 含 Q_OBJECT，交给 AUTOMOC
    )
endif()

add_executable(travel_app ${APP_SRCS})
set_target_properties(travel_app PROPERTIES OUTPUT_NAME "run")
target_link_libraries(travel_app PRIVATE algo_core dbmanager)
target_include_directories(travel_app PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/services"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/ui"
)

if(Qt6_FOUND)
    target_compile_definitions(travel_app PRIVATE HAVE_QT6)
    target_link_libraries(travel_app PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network)
else()
    message(STATUS "Qt6 not found: building console stub only (GUI target enabled once Qt6 is installed).")
endif()
