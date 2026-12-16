// Checks build/index.js the way Nakama's JavaScript runtime will load it (D-049):
//  - a plain script: no import/export statements,
//  - InitModule and every function it registers are top-level function declarations,
//  - evaluated as a script, InitModule registers every RPC id with a function of the same name.
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const file = path.join(root, 'build', 'index.js');
const src = fs.readFileSync(file, 'utf8');
const problems = [];
if (/^\s*(import|export)\s/m.test(src)) problems.push('bundle contains import/export statements');
if (!/^function InitModule\(ctx, logger, nk, initializer\)/m.test(src)) problems.push('InitModule is not a top-level function with the parameters (ctx, logger, nk, initializer)');
const init = src.slice(src.indexOf('function InitModule('));
const regs = [...init.matchAll(/initializer\.register(\w+)\((?:["']([a-z_A-Z]+)["'], )?([A-Za-z0-9_$]+)\)/g)];
const ids = new Set();
for (const [, kind, id, fn] of regs) {
	if (src.indexOf(String.fromCharCode(10) + 'function ' + fn + '(') < 0) problems.push(`${kind} ${id || ''}: ${fn} is not a top-level function`);
	if (id && kind === 'Rpc') {
		if (ids.has(id)) problems.push(`duplicate RPC id ${id}`);
		ids.add(id);
	}
}

// Evaluate the script with a recording initializer and a database that reports no migrations yet.
const registered = {};
const ctx = vm.createContext({ console });
vm.runInContext(src, ctx, { filename: 'index.js' });
const nk = { sqlExec: () => ({ rowsAffected: 0 }), sqlQuery: () => [], uuidv4: () => '00000000-0000-4000-8000-000000000000' };
const logger = { info() {}, warn() {}, error() {}, debug() {} };
const initializer = {
	registerRpc: (id, fn) => (registered[id] = fn.name),
	registerRtBefore: (id, fn) => (registered[`rt:${id}`] = fn.name),
	registerPurchaseNotificationGoogle: (fn) => (registered['purchase_notification_google'] = fn.name),
};
if (typeof ctx.InitModule !== 'function') problems.push('InitModule is not a global after evaluating the script');
else ctx.InitModule({ env: {} }, logger, nk, initializer);
for (const id of ids) if (!registered[id]) problems.push(`RPC ${id} was not registered at run time`);
for (const [id, name] of Object.entries(registered)) if (typeof ctx[name] !== 'function') problems.push(`${id}: ${name} is not a global function`);

if (problems.length > 0) {
	console.error('Bundle check FAILED:\n  ' + problems.join('\n  '));
	process.exit(1);
}
console.log(`Bundle check OK: ${ids.size} RPCs, ${Object.keys(registered).length - ids.size} hooks, all top-level.`);
