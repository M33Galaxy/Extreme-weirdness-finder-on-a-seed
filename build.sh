#!/bin/bash
# Build script for weirdness_extreme_filter

mkdir -p build
cd build
cmake ..
cmake --build . --config Release

if [ $? -eq 0 ]; then
    echo "Build successful!"
    echo "Executable: ./weirdness_extreme_filter"
else
    echo "Build failed!"
    exit 1
fi
