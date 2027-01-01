cmake_minimum_required(VERSION 3.18)

project(minify_ab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SIMDJSON_SOURCE_DIR "" CACHE PATH "simdjson source tree to benchmark")
if(NOT SIMDJSON_SOURCE_DIR)
  message(FATAL_ERROR "Pass -DSIMDJSON_SOURCE_DIR=<simdjson tree>")
endif()

set(SIMDJSON_DEVELOPER_MODE OFF CACHE BOOL "" FORCE)
add_subdirectory("${SIMDJSON_SOURCE_DIR}" simdjson EXCLUDE_FROM_ALL)

add_executable(minify_ab minify_ab.cpp)
target_link_libraries(minify_ab PRIVATE simdjson::simdjson)
