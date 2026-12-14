#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
module="$(realpath "${1:?Pass the built four-filter Sound module}")"
data="$(realpath "${2:-$root/data}")"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -I"$inc" "$root/tests/verify-filter-model-links.cpp" $(pkg-config --libs libobs) -o "$work/probe"
"$work/probe" "$module" "$data"
