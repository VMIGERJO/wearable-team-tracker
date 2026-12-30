#!/usr/bin/env bash
# What Cloudflare runs before it publishes the demo. A failure keeps the old version online.
set -euo pipefail
cd "$(dirname "$0")"

# Cloudflare's build machine has a compiler, but no CMake.
if ! command -v cmake >/dev/null; then
  python3 -m venv ../build/tools
  ../build/tools/bin/pip install --quiet cmake==4.5.2
  PATH="$PWD/../build/tools/bin:$PATH"
fi

cmake -S .. -B ../build
cmake --build ../build --parallel 4
ctest --test-dir ../build --parallel 4 --output-on-failure
bun run wasm
bun run check
