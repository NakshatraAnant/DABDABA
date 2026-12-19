// Lists every backend RPC and who may call it, read from the backend source itself so the page cannot
// drift from the code: the registry, each RPC's wrapper (clientRpc or serverRpc) and its handler.
import fs from 'node:fs';
import path from 'node:path';

export function readRpcs(root) {
  const base = path.join(root, 'Server/nakama/src');
  const registry = [...fs.readFileSync(path.join(base, 'registry.ts'), 'utf8').matchAll(/^\t([a-z_]+): rpc\w+,/gm)].map((m) => m[1]);
  const found = new Map();
  for (const file of fs.readdirSync(path.join(base, 'rpc')).filter((f) => f.endsWith('.ts'))) {
    const text = fs.readFileSync(path.join(base, 'rpc', file), 'utf8');
    for (const m of text.matchAll(/(clientRpc|serverRpc)\('([a-z_]+)', ctx, logger, nk, payload, (.*)\);/g)) {
      const name = m[3].match(/^\w+$|^\w+(?=, \{)/)?.[0];
      const start = name ? text.indexOf(`function ${name}(`) : -1;
      const body = start < 0 ? m[3] : text.slice(start, text.indexOf('\n}', start));
      found.set(m[2], { kind: m[1], file: `Server/nakama/src/rpc/${file}`, body, banned: /allowBanned: true/.test(m[3]) });
    }
  }

  const contracts = fs.readFileSync(path.join(root, 'docs/dev/CONTRACTS.md'), 'utf8');
  const notes = new Map();
  for (const line of contracts.split(/\r?\n/)) {
    const cols = line.startsWith('| `') ? line.split(/(?<!\\)\|/).slice(1, -1).map((c) => c.trim()) : [];
    if (cols.length < 2) continue;
    const ids = [...cols[0].matchAll(/`([a-z_]+)`/g)].map((m) => m[1]);
    for (const id of ids) if (!notes.has(id)) notes.set(id, { request: cols[1], result: cols[2] ?? '' });
  }

  return registry.map((id) => {
    const r = found.get(id);
    if (!r) throw new Error(`RPC ${id} is in registry.ts but no wrapper was found for it`);
    let who = 'Signed-in player';
    if (r.kind === 'serverRpc') who = 'Game server only';
    else if (/requireModerator\(/.test(r.body)) who = 'Moderator';
    else if (/(reviewer|subordinate)\(/.test(r.body)) who = 'Faction officer';
    return { id, who, banned: r.banned, file: r.file, ...(notes.get(id) ?? { request: '', result: '' }) };
  });
}
