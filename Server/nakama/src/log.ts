// Structured logging: one JSON object per line so the log pipeline can index rpc, user and reason.
export type LogFields = { [key: string]: string | number | boolean | null | undefined };

export interface Log {
	info(event: string, fields?: LogFields): void;
	warn(event: string, fields?: LogFields): void;
	error(event: string, fields?: LogFields): void;
}

export function makeLog(logger: nkruntime.Logger, base: LogFields): Log {
	const line = (event: string, fields?: LogFields): string => {
		const out: LogFields = { event };
		for (const k of Object.keys(base)) out[k] = base[k];
		if (fields) for (const k of Object.keys(fields)) out[k] = fields[k];
		return JSON.stringify(out);
	};
	return {
		info: (e, f) => logger.info('%s', line(e, f)),
		warn: (e, f) => logger.warn('%s', line(e, f)),
		error: (e, f) => logger.error('%s', line(e, f)),
	};
}
