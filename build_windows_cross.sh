#!/usr/bin/env bash
# Cross-compiles the portable Windows exe from Linux (MinGW-w64, static), and runs the
# native test-suite. Requires: cmake, g++, g++-mingw-w64-x86-64-posix
set -euo pipefail
cd "$(dirname "$0")"
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DTAL_BUILD_APP=OFF
cmake --build build-linux -j"$(nproc)"
./build-linux/tal_tests
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=tools/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j"$(nproc)"
mkdir -p dist
x86_64-w64-mingw32-strip -o dist/TarkoffAimSensFinder.exe build-win/TarkoffAimSensFinder.exe
echo "Done: dist/TarkoffAimSensFinder.exe"
