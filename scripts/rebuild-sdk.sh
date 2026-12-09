#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$repo_dir/build/sdk"

cmake -S "$repo_dir/secure-browser-sdk" -B "$build_dir" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_BROWSER=ON \
  -DSB_BUNDLE_CEF=ON

cmake --build "$build_dir" --clean-first --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-6}"
