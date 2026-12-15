#!/usr/bin/env node
// Builds and runs the BharatRules native tests with clang compiled to WebAssembly (DECISIONS.md D-047).
// Same flags as Scripts/test_rules.sh: warnings are errors. Usage: node run_rules_tests.mjs [name-filter]

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { WASI } from 'node:wasi';
import { runClang } from '@yowasp/clang';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const RULES = path.join(ROOT, 'Game', 'Source', 'BharatRules');

function collect(dir, exts, out = {}) {
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      if (entry.name !== 'bin') collect(full, exts, out);
    } else if (exts.some((e) => entry.name.endsWith(e))) {
      out[path.relative(RULES, full).split(path.sep).join('/')] = fs.readFileSync(full, 'utf8');
    }
  }
  return out;
}

const files = {
  ...collect(path.join(RULES, 'Public'), ['.h']),
  ...collect(path.join(RULES, 'Private', 'Rules'), ['.h', '.cpp']),
  ...collect(path.join(RULES, 'Tests'), ['.h', '.cpp']),
};
const sources = Object.keys(files).filter((f) => f.endsWith('.cpp'));

// The YoWASP virtual filesystem takes a directory tree of nested objects.
const tree = {};
for (const [rel, text] of Object.entries(files)) {
  const parts = rel.split('/');
  let node = tree;
  for (const dir of parts.slice(0, -1)) node = node[dir] ??= {};
  node[parts.at(-1)] = text;
}

const args = ['clang++', '-std=c++20', '-O1', '-fno-exceptions', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-Wshadow',
  '-Wconversion', '-Wno-sign-conversion', '-IPublic', '-ITests', ...sources, '-o', 'rules_tests.wasm'];

let output;
try {
  output = await runClang(args, tree);
} catch (error) {
  console.error('Compilation failed:\n' + (error.stderr ?? error.message ?? String(error)));
  process.exit(1);
}
const wasm = output['rules_tests.wasm'];
if (!wasm) {
  console.error('Compiler produced no binary.');
  process.exit(1);
}

const filter = process.argv[2];
const wasi = new WASI({ version: 'preview1', args: ['rules_tests', ...(filter ? [filter] : [])], returnOnExit: true });
const instance = await WebAssembly.instantiate(await WebAssembly.compile(wasm), { wasi_snapshot_preview1: wasi.wasiImport });
const code = wasi.start(instance);
process.exit(code);
