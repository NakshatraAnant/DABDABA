// Writes .env for local development and CI: .env.example with a fresh random value for every required
// key. Refuses to touch an existing .env. Production keys belong in the host's secret store instead.
import { randomBytes } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const target = path.join(root, '.env');
if (fs.existsSync(target)) {
	console.error('.env already exists; delete it first if you want new keys.');
	process.exit(1);
}
const [head, required, rest] = fs.readFileSync(path.join(root, '.env.example'), 'utf8').replace(/\r/g, '').split(/(?<=# Required\n)([\s\S]*?\n\n)/);
const filled = required.replace(/^([A-Z_]+)=$/gm, (_m, name) => `${name}=${name === 'NAKAMA_CONSOLE_USERNAME' ? 'admin' : randomBytes(24).toString('hex')}`);
fs.writeFileSync(target, head + filled + rest, { mode: 0o600 });
console.log('Wrote .env with new random development keys.');
