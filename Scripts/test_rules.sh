#!/usr/bin/env bash
# Builds and runs the engine-free DabdabaRules unit tests (DECISIONS.md D-003, D-047).
# Uses a local g++ or clang++ when present; otherwise clang compiled to WebAssembly (Tools/TestRunners).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RULES="Game/Source/DabdabaRules"
cd "$ROOT"
CXX=""
if command -v g++ >/dev/null 2>&1; then CXX=g++; elif command -v clang++ >/dev/null 2>&1; then CXX=clang++; fi
if [ -n "$CXX" ]; then
  mkdir -p "$RULES/Tests/bin"
  $CXX -std=c++20 -O1 -fno-exceptions -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wno-sign-conversion \
    -I "$RULES/Public" -I "$RULES/Tests" "$RULES"/Private/Rules/*.cpp "$RULES"/Tests/*.cpp -o "$RULES/Tests/bin/rules_tests"
  "$RULES/Tests/bin/rules_tests" "${1:-}"
else
  (cd Tools/TestRunners && [ -d node_modules ] || npm ci --no-audit --no-fund)
  node Tools/TestRunners/run_rules_tests.mjs "${1:-}"
fi
