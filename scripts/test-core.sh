#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for t in tests/*_test.cpp; do
  n=$(basename "$t" .cpp)
  "${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -Werror -pthread -Itests/mock "$t" -o "$tmp/$n"
  "$tmp/$n"
done
