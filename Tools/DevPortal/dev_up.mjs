// Scripts/dev_up: runs the tests, starts the backend if Docker works, builds the portal and opens it.
// Options: --skip-tests, --no-open.
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { ROOT, build } from './build.mjs';
import { PORT, listen, nakamaRunning } from './server.mjs';

const has = (flag) => process.argv.includes(flag);
const run = (command, args, options = {}) => spawnSync(command, args, { cwd: ROOT, stdio: 'inherit', ...options }).status === 0;

/** On Windows a plain "bash" can be WSL's, so use the one that comes with Git. */
function bash() {
  if (process.platform !== 'win32') return 'bash';
  const gitCore = spawnSync('git', ['--exec-path'], { encoding: 'utf8' }).stdout?.trim();
  const file = gitCore && path.resolve(gitCore, '../../../bin/bash.exe');
  if (!file || !fs.existsSync(file)) throw new Error('Git Bash was not found. Install Git for Windows.');
  return file;
}

async function startBackend() {
  if (await nakamaRunning()) return 'Nakama is already running: http://localhost:7351';
  const docker = spawnSync('docker', ['info'], { stdio: 'ignore', timeout: 20000 });
  if (docker.status !== 0) return 'Backend not started: Docker is not running. See part 1, step 2 of MANUAL_STEPS.md.';
  const nakama = path.join(ROOT, 'Server/nakama');
  const npm = (script) => run(`npm run ${script}`, [], { cwd: nakama, shell: true });
  if (!fs.existsSync(path.join(nakama, '.env')) && !npm('dev-env')) return 'Backend not started: could not make Server/nakama/.env.';
  if (!npm('build') || !run('docker', ['compose', 'up', '-d', '--build'], { cwd: nakama })) return 'Backend not started: see the messages above.';
  for (let i = 0; i < 45; i++) {
    if (await nakamaRunning()) return 'Nakama is running: http://localhost:7351 (sign-in details in Server/nakama/.env)';
    await new Promise((r) => setTimeout(r, 2000));
  }
  return 'Nakama did not answer within 90 seconds. Run "docker compose logs nakama" in Server/nakama.';
}

try {
  if (!has('--skip-tests')) {
    console.log('Running every test (about a minute)...');
    if (!run(bash(), ['Scripts/test_all.sh'])) console.log('Some tests failed. The portal shows which.');
  }
  const backend = await startBackend();
  const r = build();
  const state = await listen();
  const url = `http://localhost:${PORT}`;
  console.log(`\nPortal ${state}: ${url} (${r.docs} documents, ${r.tables} data files, ${r.rpcs} RPCs)\n${backend}`);
  if (!has('--no-open')) {
    const opener = { win32: 'explorer.exe', darwin: 'open' }[process.platform] ?? 'xdg-open';
    spawn(opener, [url], { stdio: 'ignore', detached: true }).on('error', () => console.log(`Open ${url} in your browser.`)).unref();
  }
  if (state === 'started') console.log('Press Ctrl+C to stop the portal. Nakama keeps running until "docker compose down" in Server/nakama.');
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
