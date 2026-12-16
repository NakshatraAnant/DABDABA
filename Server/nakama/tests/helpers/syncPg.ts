// Synchronous facade over the PGlite worker (see pgWorker.mjs).
import { MessageChannel, Worker, receiveMessageOnPort } from 'node:worker_threads';
import { fileURLToPath } from 'node:url';

export interface PgResult {
	rows: Record<string, unknown>[];
	affected: number;
}

export class SyncPg {
	private worker: Worker;

	constructor() {
		this.worker = new Worker(fileURLToPath(new URL('./pgWorker.mjs', import.meta.url)));
	}

	private call(op: 'exec' | 'query', sql: string, params: unknown[]): PgResult {
		const sab = new SharedArrayBuffer(4);
		const flag = new Int32Array(sab);
		const { port1, port2 } = new MessageChannel();
		this.worker.postMessage({ op, sql, params, sab, port: port2 }, [port2]);
		const waited = Atomics.wait(flag, 0, 0, 60000);
		if (waited === 'timed-out') throw new Error(`PGlite timed out on: ${sql.slice(0, 120)}`);
		const msg = receiveMessageOnPort(port1);
		port1.close();
		if (!msg) throw new Error('PGlite worker returned nothing');
		const res = msg.message as { ok: boolean; rows: Record<string, unknown>[]; affected: number; message?: string };
		if (!res.ok) throw new Error(res.message);
		return { rows: res.rows, affected: res.affected };
	}

	exec(sql: string): PgResult {
		return this.call('exec', sql, []);
	}

	query(sql: string, params: unknown[] = []): PgResult {
		return this.call('query', sql, params);
	}

	async close(): Promise<void> {
		await this.worker.terminate();
	}
}
