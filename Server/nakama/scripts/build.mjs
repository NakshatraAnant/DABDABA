// Bundles the module into one flat ES2015 script for Nakama's JavaScript runtime (DECISIONS.md D-049).
// ESM format with scope hoisting puts every module-level function at the top level of build/index.js,
// which Nakama needs to find the functions passed to initializer.register*. Nothing is minified so
// those names survive.
import { build } from 'esbuild';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import fs from 'node:fs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
if (!fs.existsSync(path.join(root, 'src', 'generated', 'data.ts'))) {
	console.error('src/generated/data.ts is missing: run `node Tools/DataBuild/build.mjs` from the repository root first.');
	process.exit(1);
}
await build({
	entryPoints: [path.join(root, 'src', 'main.ts')],
	outfile: path.join(root, 'build', 'index.js'),
	bundle: true,
	format: 'esm',
	target: 'es2015',
	platform: 'neutral',
	minify: false,
	keepNames: false,
	treeShaking: true,
	legalComments: 'none',
	loader: { '.sql': 'text' },
	logLevel: 'info',
});
