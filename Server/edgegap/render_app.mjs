// Fills ${NAME} in edgegap_app.json from the environment. Usage: node render_app.mjs <application|version> [--redact]
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const SECRET = /TOKEN|KEY|PASSWORD/;
const [part, flag] = process.argv.slice(2);
const template = JSON.parse(readFileSync(fileURLToPath(new URL('./edgegap_app.json', import.meta.url)), 'utf8'));
if (!Object.hasOwn(template, part ?? '')) {
	console.error('usage: node render_app.mjs <application|version> [--redact]');
	process.exit(64);
}

const missing = new Set();
const fill = (value) => {
	if (Array.isArray(value)) return value.map(fill);
	if (value && typeof value === 'object') return Object.fromEntries(Object.entries(value).map(([k, v]) => [k, fill(v)]));
	if (typeof value !== 'string') return value;
	const number = /^\$\{([A-Z_]+):int\}$/.exec(value);
	if (number) {
		const found = process.env[number[1]] ?? '';
		if (!/^\d+$/.test(found)) missing.add(number[1]);
		return Number(found);
	}
	return value.replace(/\$\{([A-Z_]+)\}/g, (_, name) => {
		const found = process.env[name];
		if (!found) missing.add(name);
		return flag === '--redact' && SECRET.test(name) ? '***' : (found ?? '');
	});
};
const out = fill(template[part]);
if (missing.size > 0) {
	console.error(`not set: ${[...missing].join(', ')}`);
	process.exit(65);
}
process.stdout.write(JSON.stringify(out, null, flag === '--redact' ? 2 : 0) + '\n');
