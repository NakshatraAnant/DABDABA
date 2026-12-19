#!/usr/bin/env node
// Builds and runs the DabdabaRules native tests with clang compiled to WebAssembly (DECISIONS.md D-047).
// Same flags as Scripts/test_rules.sh: warnings are errors.
// Usage: node run_rules_tests.mjs [--only Prefix1,Prefix2] [test-name-filter]
//   --only compiles just the .cpp files whose names start with a prefix (plus the shared GameClock, RulesCommon
//   and TestMain), so one area can be tested while another area's files are being written.

import fs from 'node:fs';
import crypto from 'node:crypto';
import os from 'node:os';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { WASI } from 'node:wasi';
import { runClang } from '@yowasp/clang';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const RULES = path.join(ROOT, 'Game', 'Source', 'DabdabaRules');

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
const argv = process.argv.slice(2);
const onlyIndex = argv.indexOf('--only');
const only = onlyIndex >= 0 ? argv.splice(onlyIndex, 2)[1].split(',').map((p) => p.trim()).filter(Boolean) : null;
const shared = ['GameClock', 'RulesCommon', 'TestMain'];
const wanted = (file) => {
  if (!only) return true;
  const base = file.split('/').at(-1);
  return [...shared, ...only].some((prefix) => base.startsWith(prefix));
};
const sources = Object.keys(files).filter((f) => f.endsWith('.cpp') && wanted(f));

// The YoWASP virtual filesystem takes a directory tree of nested objects.
const tree = {};
for (const [rel, text] of Object.entries(files)) {
  const parts = rel.split('/');
  let node = tree;
  for (const dir of parts.slice(0, -1)) node = node[dir] ??= {};
  node[parts.at(-1)] = text;
}

const args = ['clang++', '-std=c++20', '-O1', '-fno-exceptions', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-Wshadow',
  '-Wconversion', '-Wno-sign-conversion', '-IPublic', '-ITests'];
const objectName = (file) => file.replace(/[/.]/g, '_') + '.o';

// Compiled objects are kept by content: the file, every project header it reaches, the flags and the compiler version.
const CACHE = path.join(ROOT, 'Tools', 'TestRunners', '.cache');
const compilerVersion = JSON.parse(fs.readFileSync(path.join(ROOT, 'Tools', 'TestRunners', 'node_modules', '@yowasp', 'clang', 'package.json'), 'utf8')).version;
function cacheKey(file) {
  const seen = new Set();
  const visit = (name) => {
    if (seen.has(name)) return;
    seen.add(name);
    for (const [, include] of files[name].matchAll(/^\s*#\s*include\s*"([^"]+)"/gm)) {
      const candidates = [path.posix.join(path.posix.dirname(name), include), `Public/${include}`, `Tests/${include}`];
      for (const found of candidates) if (files[found] !== undefined) visit(found);
    }
  };
  visit(file);
  const hash = crypto.createHash('sha256').update(JSON.stringify([compilerVersion, args, file]));
  for (const name of [...seen].sort()) hash.update(JSON.stringify([name, files[name]]));
  return path.join(CACHE, `${hash.digest('hex')}.o`);
}

// Child mode: compile the files named in --compile into the cache, then stop.
const compileIndex = argv.indexOf('--compile');
if (compileIndex >= 0) {
  for (const file of argv[compileIndex + 1].split(',')) {
    try {
      const built = await runClang([...args, '-c', file, '-o', objectName(file)], tree);
      // Written under another name first, so a stopped run never leaves half an object behind.
      const target = cacheKey(file);
      fs.writeFileSync(`${target}.${process.pid}`, built[objectName(file)]);
      fs.renameSync(`${target}.${process.pid}`, target);
    } catch (error) {
      console.error(`Compilation of ${file} failed:\n` + (error.stderr ?? error.message ?? String(error)));
      process.exit(1);
    }
  }
  process.exit(0);
}

// Clang in WebAssembly uses one core, so several processes compile at once. Half the cores: each needs a lot of memory.
fs.mkdirSync(CACHE, { recursive: true });
const changed = sources.filter((file) => !fs.existsSync(cacheKey(file)));
const jobs = Math.min(changed.length, Math.max(1, Math.min(4, Math.floor(os.availableParallelism() / 2))));
const shards = Array.from({ length: jobs }, () => []);
changed.forEach((file, i) => shards[i % jobs].push(file));
const WEEK_MS = 7 * 24 * 3600 * 1000;
for (const name of fs.readdirSync(CACHE)) {
  const full = path.join(CACHE, name);
  if (Date.now() - fs.statSync(full).mtimeMs > WEEK_MS) fs.rmSync(full, { force: true });
}
const codes = await Promise.all(shards.map((shard) => new Promise((resolve) => {
  const child = spawn(process.execPath, [fileURLToPath(import.meta.url), '--compile', shard.join(',')], { stdio: ['ignore', 'ignore', 'inherit'] });
  child.on('close', resolve);
})));
if (codes.some((code) => code !== 0)) process.exit(1);
const objects = Object.fromEntries(sources.map((file) => [objectName(file), new Uint8Array(fs.readFileSync(cacheKey(file)))]));

let output;
try {
  output = await runClang(['clang++', ...Object.keys(objects), '-o', 'rules_tests.wasm'], objects);
} catch (error) {
  console.error('Compilation failed:\n' + (error.stderr ?? error.message ?? String(error)));
  process.exit(1);
}
const wasm = output['rules_tests.wasm'];
if (!wasm) {
  console.error('Compiler produced no binary.');
  process.exit(1);
}

const filter = argv[0];
const wasi = new WASI({ version: 'preview1', args: ['rules_tests', ...(filter ? [filter] : [])], returnOnExit: true });
const instance = await WebAssembly.instantiate(await WebAssembly.compile(wasm), { wasi_snapshot_preview1: wasi.wasiImport });
const code = wasi.start(instance);
process.exit(code);
