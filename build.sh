#!/usr/bin/env bash
# Build everything (C++ back end + Qt GUI). Output goes to build/bin/
set -e
cd "$(dirname "$0")"
rm -f build/CMakeCache.txt          # forget results of an earlier failed configure
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
echo
echo "Done. Run the app with:   ./build/bin/sync_playground"
