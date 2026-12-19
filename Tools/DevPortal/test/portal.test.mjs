import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { after, before, test } from 'node:test';
import { ROOT, build, dataFiles, docGroups, sortable, tablesIn } from '../build.mjs';
import { createServer } from '../server.mjs';
import { renderMarkdown } from '../src/markdown.mjs';
import { readRpcs } from '../src/rpcs.mjs';

const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'dabdaba-portal-'));
const site = path.join(temp, 'site');
const html = (s) => renderMarkdown(s, (h) => h).html;
const htmlIn = (dir) => fs.readdirSync(dir, { recursive: true }).filter((f) => f.endsWith('.html'));
before(() => build(site, path.join(temp, 'no-results')));
after(() => fs.rmSync(temp, { recursive: true, force: true }));

test('markdown: tables, nested lists, tasks, code and links', () => {
  assert.match(html('| A | B |\n| --- | --- |\n| `x\\|y` | **b** |'), /<td><code>x\|y<\/code><\/td><td><strong>b<\/strong><\/td>/);
  assert.match(html('- one\n  - two\n- three'), /<li>one\n<ul><li>two<\/li><\/ul><\/li><li>three<\/li>/);
  assert.match(html('1. a\n\n```\ncode\n```\n\n2. b'), /<ol start="2"><li>b/);
  assert.match(html('- [x] done'), /☑ done/);
  assert.match(html('[a](b.md) `c_d_e` f_g_h'), /<a href="b.md">a<\/a> <code>c_d_e<\/code> f_g_h/);
});

test('markdown: HTML and script links in a document are never live', () => {
  assert.doesNotMatch(html('<script>alert(1)</script> <img src=x onerror=y>'), /<(script|img)/);
  assert.doesNotMatch(html('[x](javascript:alert(1))'), /href/);
  assert.doesNotMatch(html('[x](https://a"onclick="b)'), /"onclick/);
});

test('every document, data file and mockup has a page', () => {
  for (const file of docGroups().flatMap(([, f]) => f)) assert.ok(fs.existsSync(path.join(site, 'docs', `${file}.html`)), file);
  for (const { id } of dataFiles()) assert.ok(fs.existsSync(path.join(site, `data/${id}.html`)), id);
  assert.deepEqual(htmlIn(path.join(site, 'mockups/files')), htmlIn(path.join(ROOT, 'design/mockups')));
});

test('every link inside the portal leads to a page that exists', () => {
  const broken = new Set();
  for (const file of htmlIn(site)) {
    for (const [, href] of fs.readFileSync(path.join(site, file), 'utf8').matchAll(/(?:href|src)="(\/[^"#]*)/g)) {
      if (!fs.existsSync(path.join(site, href, href.endsWith('/') ? 'index.html' : ''))) broken.add(`${file} -> ${href}`);
    }
  }
  assert.deepEqual([...broken], []);
});

test('no row of any content table is lost', () => {
  for (const { file } of dataFiles()) {
    const json = JSON.parse(fs.readFileSync(path.join(ROOT, file), 'utf8'));
    for (const { name, rows } of tablesIn(json)) assert.equal(sortable(rows).split('<tr>').length - 2, rows.length, `${file} ${name}`);
  }
});

test('the RPC list matches the registry and names the right callers', () => {
  const rpcs = new Map(readRpcs(ROOT).map((r) => [r.id, r]));
  const registered = fs.readFileSync(path.join(ROOT, 'Server/nakama/src/main.ts'), 'utf8').match(/registerRpc\(/g).length;
  assert.equal(rpcs.size, registered);
  for (const r of rpcs.values()) assert.equal(r.who === 'Game server only', r.id.startsWith('srv_'), r.id);
  for (const id of ['mod_queue', 'mod_action']) assert.equal(rpcs.get(id).who, 'Moderator');
  for (const id of ['faction_review', 'faction_promote', 'faction_remove', 'faction_log']) assert.equal(rpcs.get(id).who, 'Faction officer');
  assert.equal(rpcs.get('account_export_data').banned, true);
  assert.equal(rpcs.get('wallet_get').banned, false);
});

test('the server stays inside the portal folder', async () => {
  const server = createServer(site);
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  const base = `http://127.0.0.1:${server.address().port}`;
  try {
    assert.equal((await fetch(`${base}/`)).status, 200);
    assert.equal((await fetch(`${base}/docs/`)).status, 200);
    assert.equal((await fetch(`${base}/..%2f..%2fpackage.json`)).status, 404);
    assert.equal((await fetch(`${base}/%zz`)).status, 400);
    assert.equal((await fetch(`${base}/`, { method: 'POST' })).status, 405);
  } finally {
    server.close();
  }
});
