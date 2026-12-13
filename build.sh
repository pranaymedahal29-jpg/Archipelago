#!/bin/sh
# Linux / macOS. Ubuntu needs: sudo apt install build-essential cmake xorg-dev libgl-dev
set -e
cd "$(dirname "$0")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
echo "Start it with: ./build/Archipelago"
