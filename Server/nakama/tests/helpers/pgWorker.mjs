// Runs PGlite (PostgreSQL compiled to WebAssembly, D-047) in a worker so the synchronous fake
// `nk.sqlQuery` / `nk.sqlExec` can wait for it with Atomics.wait, the way Nakama's own calls block.
import { parentPort } from 'node:worker_threads';
import { PGlite } from '@electric-sql/pglite';

const db = new PGlite();

parentPort.on('message', async ({ op, sql, params, sab, port }) => {
	const flag = new Int32Array(sab);
	let res;
	try {
		await db.waitReady;
		if (op === 'exec') {
			const out = await db.exec(sql);
			res = { ok: true, rows: [], affected: out.reduce((a, r) => a + (r.affectedRows || 0), 0) };
		} else {
			const out = await db.query(sql, params || []);
			res = { ok: true, rows: out.rows, affected: out.affectedRows || 0 };
		}
	} catch (e) {
		res = { ok: false, message: `${e.message}${e.code ? ` (SQLSTATE ${e.code})` : ''}`, code: e.code || null };
	}
	port.postMessage(res);
	port.close();
	Atomics.store(flag, 0, 1);
	Atomics.notify(flag, 0);
});
