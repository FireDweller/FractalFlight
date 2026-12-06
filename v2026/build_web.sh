#!/usr/bin/env bash
# Builds build/index.html: the C++ core compiled to WebAssembly and inlined
# into a single WebGL2 page that runs in any modern desktop or mobile browser.
#
# Needs: zig (pip install ziglang, or a system zig) and python3.
# glm is fetched automatically unless GLM_DIR points at an existing copy.
set -euo pipefail
cd "$(dirname "$0")"

if command -v zig >/dev/null 2>&1; then ZIG=(zig); else ZIG=(python3 -m ziglang); fi
GLM_DIR="${GLM_DIR:-build/_deps/glm}"
if [ ! -f "$GLM_DIR/glm/glm.hpp" ]; then
  git clone --quiet --depth 1 --branch 1.0.1 https://github.com/g-truc/glm "$GLM_DIR"
fi

mkdir -p build
"${ZIG[@]}" c++ -target wasm32-wasi -mexec-model=reactor -std=c++20 -O2 -fno-exceptions -fno-rtti -s \
  -I src -I "$GLM_DIR" src/core/*.cpp src/web/wasm_api.cpp -o build/fractalflight.wasm
python3 tools/embed_wasm.py web/index.html build/fractalflight.wasm build/index.html
