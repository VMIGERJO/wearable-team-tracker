#!/usr/bin/env bash
# Compiles the C++ code to WebAssembly. Uses em++ from the PATH, or else installs the pinned
# version in demo/.emsdk (about 1.5 GB). GitHub and Cloudflare run this; a Mac does not need to.
set -euo pipefail
cd "$(dirname "$0")/.."
version=7.0.5

if ! command -v em++ >/dev/null; then
  if [ ! -d .emsdk ]; then
    git clone --quiet --depth 1 --branch "$version" https://github.com/emscripten-core/emsdk.git .emsdk
  fi
  .emsdk/emsdk install "$version"
  .emsdk/emsdk activate "$version"
  # shellcheck disable=SC1091
  source .emsdk/emsdk_env.sh
fi

core=../core
simulation=../simulation
board=../boards/t_beam_supreme
mkdir -p src/wasm ../build

# The code that this project shares with others. The same version as in ../CMakeLists.txt.
kit_commit=45a96c7648900676676a0a248dac4c52c9fa19c6
kit_hash=1f295d1efb76f7cad4c934cf11c6471353b583cc4e05b44278689fac702fdd9d
kit=../build/device-kit-$kit_commit
if [ ! -d "$kit" ]; then
  curl --fail --silent --show-error --location --output "$kit.tar.gz" \
    "https://github.com/VMIGERJO/device-kit/archive/$kit_commit.tar.gz"
  echo "$kit_hash  $kit.tar.gz" | shasum -a 256 --check --quiet
  tar xzf "$kit.tar.gz" -C ../build
fi

kit_sources=("$kit"/src/{duty_cycle,hash_log,lora,radio_keys}.cpp)
flags=(-std=c++17 -Oz -flto -Wall -Wextra -Werror -sSTANDALONE_WASM --no-entry
  -I "$core/include" -I "$kit/include")
em++ "${flags[@]}" -fno-exceptions -fno-rtti -I "$board" \
  cpp/device.cpp "$core"/src/*.cpp "${kit_sources[@]}" -o src/wasm/device.wasm
# The teammates run the same team code, so this has the core too.
em++ "${flags[@]}" -fwasm-exceptions -I "$kit/testing" -I "$simulation" \
  cpp/hardware.cpp "$core"/src/*.cpp "${kit_sources[@]}" "$simulation/simulated_net.cpp" \
  "$simulation/simulated_team.cpp" "$simulation/simulated_walk.cpp" \
  "$kit/testing/simulated_flash.cpp" -o src/wasm/hardware.wasm
ls -l src/wasm
