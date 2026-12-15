#!/usr/bin/env node
// Runs a Python unittest suite inside Pyodide (CPython compiled to WebAssembly) for machines without Python
// (DECISIONS.md D-047). The repository is mounted read-write at /repo.
// Usage: node run_python_tests.mjs [package dir relative to repo, default Tools/MapPipeline] [test name pattern]

import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadPyodide } from 'pyodide';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const pkg = (process.argv[2] ?? 'Tools/MapPipeline').split(String.fromCharCode(92)).join('/');
const pattern = process.argv[3] ?? 'test*.py';

const pyodide = await loadPyodide();
pyodide.FS.mkdirTree('/repo');
pyodide.FS.mount(pyodide.FS.filesystems.NODEFS, { root: ROOT }, '/repo');
pyodide.setStdout({ batched: (line) => console.log(line) });
pyodide.setStderr({ batched: (line) => console.error(line) });

let ok = false;
try {
  ok = await pyodide.runPythonAsync(`
import os, sys, unittest
pkg_dir = '/repo/${pkg}'
os.chdir(pkg_dir)
sys.path.insert(0, pkg_dir)
sys.dont_write_bytecode = True
suite = unittest.defaultTestLoader.discover(os.path.join(pkg_dir, 'tests'), pattern='${pattern}', top_level_dir=pkg_dir)
result = unittest.TextTestRunner(stream=sys.stdout, verbosity=2).run(suite)
result.wasSuccessful() and result.testsRun > 0
`);
} catch (error) {
  // Print only the Python traceback, not the whole WebAssembly module source.
  console.error(String(error.message ?? error));
}
process.exit(ok ? 0 : 1);
