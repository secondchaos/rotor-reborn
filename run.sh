#!/bin/sh
# Builds the game (Release) if necessary and starts it.
# Usage: ./run.sh [game options], e.g. ./run.sh --level hov1
set -e
cd "$(dirname "$0")"
if [ ! -x build-release/rcstuntcopter ]; then
    cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release >/dev/null
fi
cmake --build build-release -j"$(nproc 2>/dev/null || echo 4)" >/dev/null
exec ./build-release/rcstuntcopter "$@"
