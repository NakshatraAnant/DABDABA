#!/usr/bin/env bash
# Validates data/tables and regenerates Unreal and Nakama data (docs/dev/CONTRACTS.md section 2).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
node Tools/DataBuild/build.mjs "$@"
