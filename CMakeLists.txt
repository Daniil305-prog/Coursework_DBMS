cmake_minimum_required(VERSION 3.10)
project(MiniDB LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Ядро СУБД собираем как библиотеку, чтобы её использовали и программа, и тесты
add_library(minidb_core STATIC
    src/Value.cpp
    src/Condition.cpp
    src/Aggregate.cpp
    src/Table.cpp
    src/Database.cpp
    src/BinaryStorage.cpp
    src/Lexer.cpp
    src/Script.cpp
    src/Query.cpp
    src/Command.cpp
    src/Parser.cpp
)
target_include_directories(minidb_core PUBLIC src)

add_executable(minidb src/main.cpp)
target_link_libraries(minidb PRIVATE minidb_core)

add_executable(minidb_tests tests/test_minidb.cpp)
target_link_libraries(minidb_tests PRIVATE minidb_core)

enable_testing()
add_test(NAME minidb_tests COMMAND minidb_tests)

if(MSVC)
    target_compile_options(minidb_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(minidb_core PRIVATE -Wall -Wextra -pedantic)
endif()
