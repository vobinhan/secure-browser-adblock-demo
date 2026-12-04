#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! ${1:-} =~ ^(all|sdk|app)$ ]]; then
    printf 'Usage: %s {all|sdk|app}\n' "$0" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
buildRoot="$root/build-script"
if [[ -L "$buildRoot" ]]; then
    printf 'Build directory is a symbolic link: %s\n' "$buildRoot" >&2
    exit 1
fi

case "$1" in
    all) directories=(build-script build build-app build-sdk build-sdk-package stage) ;;
    sdk) directories=(build-script/sdk build-script/sdk-install build-sdk build-sdk-package stage) ;;
    app) directories=(build/app build-script/app build-app) ;;
esac

hasCleaned=false
for directory in "${directories[@]}"; do
    path="$root/$directory"
    if [[ -e "$path" || -L "$path" ]]; then
        rm -rf -- "$path"
        printf 'Cleaned %s/\n' "$directory"
        hasCleaned=true
    fi
done

if [[ "$hasCleaned" == false ]]; then
    printf 'Nothing to clean for %s.\n' "$1"
fi
