cmake_minimum_required(VERSION 3.10)

include("${CMAKE_BINARY_DIR}/parent_cache_dump.cmake")
include("${CMAKE_BINARY_DIR}/framework_config.cmake")

project(getvtflibsver CXX)

set(CMAKE_CXX_STANDARD 17)

add_executable(getvtflibsver getvtflibsver.cpp)
target_compile_definitions(getvtflibsver PRIVATE ${FRAMEWORK_DEFS})
target_include_directories(getvtflibsver PRIVATE ${IMPORTED_FRAMEWORK_INCLUDES})
message(STATUS getvtflibsver PRIVATE ${IMPORTED_FRAMEWORK_INCLUDES})

