#!/bin/bash
# Сборка и запуск юнит-тестов без CMake (для MSYS2 / Linux / macOS)
set -e
cd "$(dirname "$0")"
g++ -std=c++17 -Wall -Wextra -Isrc tests/test_minidb.cpp \
    $(ls src/*.cpp | grep -v main.cpp) -o minidb_tests
./minidb_tests
