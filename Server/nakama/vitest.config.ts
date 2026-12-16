import { defineConfig } from 'vitest/config';
import { readFileSync } from 'node:fs';

// Migrations are plain .sql files; the esbuild bundle inlines them with the `text` loader and
// this plugin does the same for the tests, so both run the exact same SQL.
export default defineConfig({
	plugins: [
		{
			name: 'sql-as-text',
			load(id: string) {
				if (id.endsWith('.sql')) return `export default ${JSON.stringify(readFileSync(id, 'utf8'))};`;
				return null;
			},
		},
	],
	test: {
		testTimeout: 60000,
		hookTimeout: 60000,
		pool: 'forks',
	},
});
