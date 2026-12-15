#!/usr/bin/env bash
# Runs the Python test suites (map pipeline). Uses local Python 3.11+ when present, otherwise Pyodide (D-047).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
PY=""
for c in python3 python; do
  if command -v "$c" >/dev/null 2>&1 && "$c" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 11) else 1)' 2>/dev/null; then PY="$c"; break; fi
done
if [ -n "$PY" ]; then
  (cd Tools/MapPipeline && "$PY" -m unittest discover -s tests -t . -v)
else
  (cd Tools/TestRunners && [ -d node_modules ] || npm ci --no-audit --no-fund)
  node Tools/TestRunners/run_python_tests.mjs Tools/MapPipeline
fi
