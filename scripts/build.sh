#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! ${1:-} =~ ^(all|sdk|app)$ ]]; then
    printf 'Usage: %s {all|sdk|app}\n' "$0" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
buildRoot="$root/build"
sdkPrefix="$buildRoot/sdk-install"
sdkPackageDir="$sdkPrefix/lib/cmake/SecureBrowser"
jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-4}

buildSdk() {
    local buildDir="$buildRoot/sdk"
    cmake -S "$root/secure-browser-sdk" -B "$buildDir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$sdkPrefix" \
        -DCMAKE_INSTALL_LIBDIR=lib
    cmake --build "$buildDir" --parallel "$jobs"
    cmake --install "$buildDir"
}

buildApp() {
    if [[ ! -f "$sdkPackageDir/SecureBrowserConfig.cmake" ]]; then
        printf 'SDK package is missing. Run %s sdk or %s all first.\n' "$0" "$0" >&2
        return 1
    fi

    local cefRoot=${CEF_ROOT:-}
    if [[ -z "$cefRoot" ]]; then
        cefRoot=$("$root/scripts/fetch-cef-linux64.sh")
    fi
    if [[ ! -d "$cefRoot" ]]; then
        printf 'CEF directory does not exist: %s\n' "$cefRoot" >&2
        return 1
    fi
    cefRoot=$(cd -- "$cefRoot" && pwd)

    local buildDir="$buildRoot/app"
    cmake -S "$root/secure-browser-app" -B "$buildDir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCEF_ROOT="$cefRoot" \
        -DSecureBrowser_DIR="$sdkPackageDir"
    cmake --build "$buildDir" --parallel "$jobs"
    printf 'App: %s/bin/secure_browser_demo\n' "$buildDir"
}

case "$1" in
    all)
        buildSdk
        buildApp
        ;;
    sdk) buildSdk ;;
    app) buildApp ;;
esac
