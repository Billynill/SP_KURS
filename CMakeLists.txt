cmake_minimum_required(VERSION 3.14)
project(sp_dbms LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(sp_storage
    src/storage/types.cpp
    src/storage/string_pool.cpp
    src/storage/schema.cpp
    src/storage/record_io.cpp
    src/storage/bstar_tree.cpp
    src/storage/table.cpp
    src/storage/database.cpp
    src/storage/system_catalog.cpp
)

target_include_directories(sp_storage PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MSVC)
    target_compile_options(sp_storage PRIVATE /W4)
else()
    target_compile_options(sp_storage PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(storage_demo tests/storage_demo.cpp)
target_link_libraries(storage_demo PRIVATE sp_storage)

enable_testing()
add_test(NAME storage_demo COMMAND storage_demo)
