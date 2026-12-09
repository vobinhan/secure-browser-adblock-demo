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

sdk_version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build_dir/CMakeCache.txt")"
if [[ -z "$sdk_version" ]]; then
  printf 'Could not read the SDK version from %s/CMakeCache.txt\n' "$build_dir" >&2
  exit 1
fi
install_dir="${1:-$repo_dir/stage/secure-browser-sdk-browser-$sdk_version-linux-x86_64}"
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
printf 'SDK %s installed in %s\n' "$sdk_version" "$install_dir"
