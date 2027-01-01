cmake_minimum_required(VERSION 3.28)

project(minify_ab LANGUAGES C CXX)

set(SIMDJSON_SOURCE_DIR "" CACHE PATH "simdjson source tree to benchmark, or empty to benchmark Jsonifier")

if(SIMDJSON_SOURCE_DIR)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(SIMDJSON_DEVELOPER_MODE OFF CACHE BOOL "" FORCE)
  add_subdirectory("${SIMDJSON_SOURCE_DIR}" simdjson EXCLUDE_FROM_ALL)
  add_executable(minify_ab minify_ab.cpp)
  target_link_libraries(minify_ab PRIVATE simdjson::simdjson)
else()
  set(CMAKE_CXX_STANDARD 23)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  include(FetchContent)
  FetchContent_Declare(
    jsonifier
    GIT_REPOSITORY https://github.com/nihilai-collective/jsonifier.git
    GIT_TAG 951e1d3c29931fc4aa3530f11e7432dac5f99a98
  )
  FetchContent_MakeAvailable(jsonifier)
  add_executable(minify_ab minify_jsonifier.cpp)
  target_link_libraries(minify_ab PRIVATE Jsonifier::Jsonifier)
endif()
