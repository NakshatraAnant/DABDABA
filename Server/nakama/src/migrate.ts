// Applies migrations/NNN_*.sql in order at InitModule start, tracked in dabdaba_schema_migrations
// (D-009). Each migration and its tracking row run as one multi-statement simple query, which
// Postgres executes as a single implicit transaction: a failed migration leaves nothing behind.
// Every migration is written to be idempotent, so two Nakama nodes starting together are safe.
import m001 from '../migrations/001_ledger.sql';
import m002 from '../migrations/002_accounts.sql';
import m003 from '../migrations/003_assets.sql';
import m004 from '../migrations/004_jobs_factions_law.sql';
import m005 from '../migrations/005_store.sql';
import m006 from '../migrations/006_moderation_history.sql';
import m007 from '../migrations/007_garage_licence_passes.sql';
import m008 from '../migrations/008_integrity.sql';
import m009 from '../migrations/009_adults_factions_guides.sql';
import m010 from '../migrations/010_police_cases.sql';
import m011 from '../migrations/011_campaign.sql';
import { Db, str } from './db';
import { sha256Hex } from './domain/crypto';

export const MIGRATIONS: { id: string; sql: string }[] = [
	{ id: '001_ledger', sql: m001 },
	{ id: '002_accounts', sql: m002 },
	{ id: '003_assets', sql: m003 },
	{ id: '004_jobs_factions_law', sql: m004 },
	{ id: '005_store', sql: m005 },
	{ id: '006_moderation_history', sql: m006 },
	{ id: '007_garage_licence_passes', sql: m007 },
	{ id: '008_integrity', sql: m008 },
	{ id: '009_adults_factions_guides', sql: m009 },
	{ id: '010_police_cases', sql: m010 },
	{ id: '011_campaign', sql: m011 },
];

export interface MigrationReport {
	applied: string[];
	skipped: string[];
}

export function runMigrations(db: Db): MigrationReport {
	db.exec(
		'CREATE TABLE IF NOT EXISTS dabdaba_schema_migrations (id text PRIMARY KEY, checksum text NOT NULL, applied_at timestamptz NOT NULL DEFAULT now())',
	);
	const done: { [id: string]: string } = {};
	for (const row of db.query('SELECT id, checksum FROM dabdaba_schema_migrations')) done[str(row, 'id')] = str(row, 'checksum');
	const report: MigrationReport = { applied: [], skipped: [] };
	for (const m of MIGRATIONS) {
		const checksum = sha256Hex(m.sql);
		if (done[m.id] !== undefined) {
			report.skipped.push(m.id);
			continue;
		}
		// Ids and checksums are our own constants ([0-9a-z_]), so inlining them is safe and keeps the
		// whole migration in one parameterless (simple protocol, multi-statement) call.
		const tracking = `INSERT INTO dabdaba_schema_migrations (id, checksum) VALUES ('${m.id}', '${checksum}') ON CONFLICT (id) DO NOTHING;`;
		db.exec(`SELECT pg_advisory_xact_lock(7243001);\n${m.sql}\n;${tracking}`);
		report.applied.push(m.id);
	}
	return report;
}
