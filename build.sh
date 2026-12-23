#!/usr/bin/env bash
# Compila en Release (Mac). El plugin se copia solo a ~/Library/Audio/Plug-Ins
set -euo pipefail
cd "$(dirname "$0")"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
