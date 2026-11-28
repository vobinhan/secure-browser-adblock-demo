#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
dest=${1:-"$root/third_party"}
name='cef_binary_158.0.6+g23f1736+chromium-158.0.8127.89_linux64_minimal'
sha1='ec558d6b418d5e31c8ee630f53c3983128d1cbe0'
archive="$name.tar.bz2"
url="https://cef-builds.spotifycdn.com/${archive//+/%2B}"

mkdir -p -- "$dest"
dest=$(cd -- "$dest" && pwd)
if [[ -f "$dest/$name/Release/libcef.so" && -f "$dest/$name/cmake/FindCEF.cmake" ]]; then
    printf '%s\n' "$dest/$name"
    exit 0
fi
temp=$(mktemp -d -- "$dest/.cef-download.XXXXXXXX")
trap 'rm -rf -- "$temp"' EXIT
curl --fail --location --retry 2 --show-error --silent "$url" --output "$temp/$archive"
printf '%s  %s\n' "$sha1" "$temp/$archive" | sha1sum --check --status
tar -xjf "$temp/$archive" -C "$temp"
mv -T -- "$temp/$name" "$dest/$name"
printf '%s\n' "$dest/$name"
