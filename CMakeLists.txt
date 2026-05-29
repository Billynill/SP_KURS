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

add_library(sp_query
    src/query/ast.cpp
    src/query/lexer.cpp
    src/query/parser.cpp
    src/query/json.cpp
    src/query/eval.cpp
    src/query/semantic.cpp
    src/query/engine.cpp
    src/query/rbac/crypto.cpp
    src/query/rbac/jwt.cpp
    src/query/rbac/auth_store.cpp
)

target_include_directories(sp_query PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(sp_query PUBLIC sp_storage)

if(MSVC)
    target_compile_options(sp_query PRIVATE /W4)
else()
    target_compile_options(sp_query PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(storage_demo tests/storage_demo.cpp)
target_link_libraries(storage_demo PRIVATE sp_storage)

add_executable(sp_dbms src/main.cpp)
target_link_libraries(sp_dbms PRIVATE sp_query)

add_executable(query_smoke tests/query_smoke.cpp)
target_link_libraries(query_smoke PRIVATE sp_query)

enable_testing()
add_test(NAME storage_demo COMMAND storage_demo)
add_test(NAME query_smoke COMMAND query_smoke)
