#!/usr/bin/env bash
# Runs the tests, starts the backend if Docker works, and opens the Dev Portal at http://localhost:4000.
# Options: --skip-tests, --no-open.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
exec node Tools/DevPortal/dev_up.mjs "$@"
