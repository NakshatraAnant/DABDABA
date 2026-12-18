# Runs the tests, starts the backend if Docker works, and opens the Dev Portal at http://localhost:4000.
# Options: --skip-tests, --no-open.
node (Join-Path $PSScriptRoot '..\Tools\DevPortal\dev_up.mjs') @args
exit $LASTEXITCODE
