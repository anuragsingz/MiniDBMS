cmake_minimum_required(VERSION 3.12)
project(MiniDBMS VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(MINIDBMS_CORE_SOURCES
    src/Types.cpp
    src/Lexer.cpp
    src/Parser.cpp
    src/IndexManager.cpp
    src/RecordManager.cpp
    src/Table.cpp
    src/StorageEngine.cpp
    src/DatabaseManager.cpp
    src/QueryExecutor.cpp
    src/QueryProcessor.cpp
)

add_library(minidbms_core STATIC ${MINIDBMS_CORE_SOURCES})
target_include_directories(minidbms_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(minidbms src/main.cpp)
target_link_libraries(minidbms PRIVATE minidbms_core)

enable_testing()
add_executable(test_minidbms tests/test_minidbms.cpp)
target_link_libraries(test_minidbms PRIVATE minidbms_core)
add_test(NAME MiniDBMSTests COMMAND test_minidbms)
