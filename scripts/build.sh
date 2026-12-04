#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! ${1:-} =~ ^(all|sdk|app)$ ]]; then
    printf 'Usage: %s {all|sdk|app}\n' "$0" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
buildRoot="$root/build"
sdkPrefix="$buildRoot/sdk-install"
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
    local sdkConfig="$sdkPrefix/lib/cmake/SecureBrowser/SecureBrowserConfig.cmake"
    if [[ -z ${SecureBrowser_ROOT:-} && -z ${SecureBrowser_DIR:-} && ! -f "$sdkConfig" ]]; then
        printf 'Secure Browser SDK package is missing. Building and installing it before the App.\n'
        buildSdk
    fi

    local cefRoot=${CEF_ROOT:-}
    if [[ -z "$cefRoot" ]]; then
        cefRoot=$("$root/scripts/fetch-cef-linux64.sh")
    fi
    cefRoot=$(cd -- "$cefRoot" && pwd)

    local buildDir="$buildRoot/app"
    SecureBrowser_ROOT="${SecureBrowser_ROOT:-$sdkPrefix}" \
        cmake -S "$root/secure-browser-app" -B "$buildDir" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCEF_ROOT="$cefRoot"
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
