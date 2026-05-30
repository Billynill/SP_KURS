cmake_minimum_required(VERSION 3.14)
project(sp_dbms LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- Storage engine (existing module) ---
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

# --- Infrastructure: networking, cluster, client-server, logging, telemetry ---
add_library(sp_infra
    src/common/safe.cpp
    src/common/guid.cpp
    src/common/protocol.cpp
    src/net/socket.cpp
    src/logging/access_log.cpp
    src/telemetry/metrics.cpp
    src/server/query_executor.cpp
    src/server/async_jobs.cpp
    src/server/request_handler.cpp
    src/server/tcp_server.cpp
    src/entrypoint/shard_router.cpp
    src/entrypoint/heartbeat.cpp
    src/entrypoint/entrypoint_handler.cpp
    src/client/dbms_client.cpp
)

target_include_directories(sp_infra PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(sp_infra PUBLIC sp_storage)

if(WIN32)
    target_link_libraries(sp_infra PUBLIC ws2_32)
endif()

function(sp_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

sp_warnings(sp_storage)

# --- Query engine: lexer, parser, executor, RBAC ---
add_library(sp_query
    src/query/ast.cpp
    src/query/lexer.cpp
    src/query/parser.cpp
    src/query/semantic.cpp
    src/query/eval.cpp
    src/query/json.cpp
    src/query/engine.cpp
    src/query/rbac/crypto.cpp
    src/query/rbac/jwt.cpp
    src/query/rbac/auth_store.cpp
)

target_include_directories(sp_query PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(sp_query PUBLIC sp_storage)
sp_warnings(sp_query)

target_link_libraries(sp_infra PUBLIC sp_query)
sp_warnings(sp_infra)

add_executable(storage_demo tests/storage_demo.cpp)
target_link_libraries(storage_demo PRIVATE sp_storage)
sp_warnings(storage_demo)

add_executable(sp_storage_node src/storage_main.cpp)
target_link_libraries(sp_storage_node PRIVATE sp_infra)
sp_warnings(sp_storage_node)

add_executable(sp_entrypoint src/entrypoint_main.cpp)
target_link_libraries(sp_entrypoint PRIVATE sp_infra)
sp_warnings(sp_entrypoint)

add_executable(sp_client src/client_main.cpp)
target_link_libraries(sp_client PRIVATE sp_infra)
sp_warnings(sp_client)

add_executable(sp_dbms src/main.cpp)
target_link_libraries(sp_dbms PRIVATE sp_query)
sp_warnings(sp_dbms)

add_executable(query_smoke tests/query_smoke.cpp)
target_link_libraries(query_smoke PRIVATE sp_query)
sp_warnings(query_smoke)

enable_testing()
add_test(NAME storage_demo COMMAND storage_demo)
add_test(NAME query_smoke COMMAND query_smoke)
