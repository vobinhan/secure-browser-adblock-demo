#!/usr/bin/env bash
set -euo pipefail

if [[ "${1:-}" == "--help" || "${1:-}" == "-h" ]]; then
  printf 'Usage: %s [install_dir]\n' "${0##*/}"
  exit 0
fi
if (( $# > 1 )); then
  printf 'Usage: %s [install_dir]\n' "${0##*/}" >&2
  exit 2
fi

repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$repo_dir/build/sdk"
if [[ ! -f "$build_dir/cmake_install.cmake" || ! -f "$build_dir/libsecure_browser_static.a" ||
      ! -f "$build_dir/libsecure_browser.so" || ! -x "$build_dir/secure_browser_subprocess" ]]; then
  printf 'Build the SDK first with %s/scripts/rebuild-sdk.sh\n' "$repo_dir" >&2
  exit 1
fi

install_dir="${1:-$repo_dir/stage/secure-browser-sdk-browser-linux-x86_64}"
if [[ "$install_dir" != /* ]]; then
  install_dir="$PWD/$install_dir"
fi

sandbox_path="$install_dir/bin/chrome-sandbox"
sandbox_backup=""
if [[ -L "$sandbox_path" || -u "$sandbox_path" ]]; then
  sandbox_backup="$(mktemp -d "$install_dir/bin/.sdk-sandbox.XXXXXX")"
  restore_sandbox() {
    if [[ -e "$sandbox_backup/chrome-sandbox" || -L "$sandbox_backup/chrome-sandbox" ]]; then
      mv -Tf -- "$sandbox_backup/chrome-sandbox" "$sandbox_path"
    fi
    rmdir -- "$sandbox_backup"
  }
  trap restore_sandbox EXIT
  mv -- "$sandbox_path" "$sandbox_backup/chrome-sandbox"
fi

cmake --install "$build_dir" --prefix "$install_dir"
if [[ -n "$sandbox_backup" ]]; then
  restore_sandbox
  trap - EXIT
fi

# Remove files shipped by the standalone AdBlock API in older SDK packages.
lib_dir="$(sed -n 's/^CMAKE_INSTALL_LIBDIR:[^=]*=//p' "$build_dir/CMakeCache.txt")"
include_dir="$(sed -n 's/^CMAKE_INSTALL_INCLUDEDIR:[^=]*=//p' "$build_dir/CMakeCache.txt")"
if [[ -n "$lib_dir" && -n "$include_dir" ]]; then
  if [[ "$lib_dir" != /* ]]; then
    lib_dir="$install_dir/$lib_dir"
  fi
  if [[ "$include_dir" != /* ]]; then
    include_dir="$install_dir/$include_dir"
  fi
  rm -f -- "$lib_dir/libsecure_browser_adblock.a" \
    "$lib_dir/libsecure_browser_adblock.so" "$lib_dir/libsecure_browser_adblock.so.1" \
    "$lib_dir/libsecure_browser_adblock.so.1.0.0" "$include_dir/secure_browser_adblock/adblock.h"
  rmdir -- "$include_dir/secure_browser_adblock" 2>/dev/null || true
fi
printf 'SDK installed in %s\n' "$install_dir"
