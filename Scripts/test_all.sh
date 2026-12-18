#!/usr/bin/env bash
# Runs every test that needs no Unreal Engine, all suites at the same time. Exits non-zero if any suite fails.
# Needs Node 24, and "npm ci" done once in Server/nakama and Tools/TestRunners.
# Unreal tests: Scripts\run_automation_tests.bat. Tests against a real Nakama: docs/manual/WS-C.md.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
LOGS="$(mktemp -d)"
trap 'rm -rf "$LOGS"' EXIT

NAMES=()
PIDS=()
run() {
	local NAME="$1"
	shift
	NAMES+=("$NAME")
	(
		START=$SECONDS
		STATUS=0
		("$@") || STATUS=$?
		echo "$((SECONDS - START))" >"$LOGS/$NAME.time"
		exit "$STATUS"
	) >"$LOGS/$NAME.log" 2>&1 &
	PIDS+=($!)
}
in_dir() { cd "$1" && shift && "$@"; }

run data-current node Tools/DataBuild/build.mjs --check
run data-tests in_dir Tools/DataBuild npm test
run backend in_dir Server/nakama npm run verify
run rules node Tools/TestRunners/run_rules_tests.mjs
run unreal-static node Tools/TestRunners/check_unreal_includes.mjs
run map-pipeline node Tools/TestRunners/run_python_tests.mjs Tools/MapPipeline
run history-tools node Tools/TestRunners/run_python_tests.mjs docs/history/tools
run perf in_dir Tools/Perf node --test

FAILED=0
for I in "${!PIDS[@]}"; do
	if wait "${PIDS[$I]}"; then
		echo "PASS  ${NAMES[$I]} ($(cat "$LOGS/${NAMES[$I]}.time") s)"
	else
		echo "FAIL  ${NAMES[$I]}"
		tail -n 40 "$LOGS/${NAMES[$I]}.log"
		FAILED=1
	fi
done
exit "$FAILED"
