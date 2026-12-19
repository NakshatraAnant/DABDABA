// Builds the local portal as static pages. No dependencies and no network: node Tools/DevPortal/build.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { escapeHtml, inline, renderMarkdown } from './src/markdown.mjs';
import { readRpcs } from './src/rpcs.mjs';
import { copyPictures, lookBody, lookState, testBody } from './src/look.mjs';
import { storyBody } from './src/story.mjs';
import { loadSources } from '../DataBuild/build.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
export const ROOT = path.resolve(HERE, '../..');
export const OUT = path.join(HERE, 'out');
export const RESULTS = path.join(HERE, '.results');

const NAV = [['Home', '/'], ['Docs', '/docs/'], ['Story', '/story/'], ['Look', '/look/'], ['UI mockups', '/mockups/'], ['History map', '/history-map/'], ['Data', '/data/'], ['Backend', '/backend/']];
const read = (file) => fs.readFileSync(path.join(ROOT, file), 'utf8');
const words = (s) => { const t = s.replace(/_/g, ' '); return t[0].toUpperCase() + t.slice(1); };

function page(title, current, body) {
  const nav = NAV.map(([name, url]) => `<a href="${url}"${url === current ? ' aria-current="page"' : ''}>${name}</a>`).join('');
  return `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>${escapeHtml(title)} · DABDABA Dev Portal</title><link rel="icon" href="data:,"><link rel="stylesheet" href="/portal.css"><script src="/portal.js" defer></script></head>
<body><header><a class="name" href="/">DABDABA</a><nav aria-label="Main">${nav}</nav></header><main>${body}</main></body></html>\n`;
}

function listFiles(dir) {
  return fs.readdirSync(path.join(ROOT, dir), { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name, 'en', { numeric: true }))
    .flatMap((e) => (e.isDirectory() ? (/^(__pycache__|node_modules|\.)/.test(e.name) ? [] : listFiles(`${dir}/${e.name}`)) : [`${dir}/${e.name}`]));
}

/** Every document the portal shows, as [group, files]. */
export function docGroups() {
  const root = fs.readdirSync(ROOT).filter((f) => f.endsWith('.md')).sort();
  const docs = listFiles('docs').filter((f) => !/\.(pyc|png|jpg)$/.test(f));
  const inDir = (dir) => docs.filter((f) => path.posix.dirname(f) === dir);
  const dirs = [...new Set(docs.map((f) => path.posix.dirname(f)))].filter((d) => d !== 'docs');
  return [['Design', inDir('docs')], ['Project', root], ...dirs.map((d) => [words(d.replace('docs/', '').replaceAll('/', ' / ')), inDir(d)]), ['Legal', listFiles('legal').filter((f) => f.endsWith('.md'))]];
}
const docUrl = (file) => `/docs/${file}.html`;

function linkFrom(file, known) {
  return (href) => {
    if (/^(https?:|mailto:|#)/.test(href)) return href;
    const [target, hash] = href.split('#');
    const full = path.posix.normalize(path.posix.join(path.posix.dirname(file), decodeURIComponent(target)));
    return known.has(full) ? docUrl(full) + (hash ? `#${hash}` : '') : null;
  };
}

// ---- Data tables ------------------------------------------------------------------------------

function flat(v) {
  if (v === null) return '';
  if (Array.isArray(v)) return v.map((x) => (x && typeof x === 'object' ? `(${flat(x)})` : flat(x))).join(', ');
  if (typeof v === 'object') return Object.entries(v).map(([k, x]) => `${words(k)}: ${flat(x)}`).join('; ');
  return String(v);
}

function cell(value, column) {
  if (value === null || value === undefined || value === '') return '<td></td>';
  // A year is a label, not an amount, so it gets no thousands separator.
  if (typeof value === 'number') return `<td class="num" data-sort="${value}">${column !== 'year' && Math.abs(value) >= 10000 ? value.toLocaleString('en-IN') : value}</td>`;
  if (typeof value === 'boolean') return `<td>${value ? 'Yes' : 'No'}</td>`;
  const text = flat(value);
  return text.length > 260 ? `<td><details><summary>${escapeHtml(text.slice(0, 110))}…</summary>${escapeHtml(text)}</details></td>` : `<td>${escapeHtml(text)}</td>`;
}

const head = (names) => `<thead><tr>${names.map((n) => `<th scope="col"><button type="button">${escapeHtml(n)}</button></th>`).join('')}</tr></thead>`;

export function sortable(rows) {
  const columns = [...new Set(rows.flatMap((r) => Object.keys(r)))];
  return `<div class="scroll"><table class="sortable">${head(columns.map(words))}
<tbody>${rows.map((r) => `<tr>${columns.map((c) => cell(r[c], c)).join('')}</tr>`).join('\n')}</tbody></table></div>`;
}

/** Splits one content file into tables: each list of rows is one, and single settings share another. */
export function tablesIn(json) {
  if (Array.isArray(json)) return [{ name: 'Rows', rows: json }];
  const tables = [];
  const settings = [];
  for (const [key, value] of Object.entries(json)) {
    if (key === '$schema' || key === 'version') continue;
    if (Array.isArray(value) && value.length && value.every((v) => v && typeof v === 'object' && !Array.isArray(v))) tables.push({ name: words(key), rows: value });
    else if (value && typeof value === 'object' && !Array.isArray(value)) settings.push(...Object.entries(value).map(([k, v]) => ({ setting: `${words(key)}: ${k.replace(/_/g, ' ')}`, value: v })));
    else settings.push({ setting: words(key.replace('$', '')), value });
  }
  if (settings.length) tables.push({ name: 'Settings and notes', rows: settings });
  return tables;
}

const FIRST = ['prices', 'fines', 'vehicles', 'jobs', 'weapons', 'history_missions', 'india_history_places'];
export function dataFiles() {
  const files = [...fs.readdirSync(path.join(ROOT, 'data/tables')).filter((f) => f.endsWith('.json')).map((f) => `data/tables/${f}`), 'data/india_history_places.json'];
  const id = (f) => path.posix.basename(f, '.json');
  const rank = (f) => (FIRST.includes(id(f)) ? FIRST.indexOf(id(f)) : FIRST.length);
  return files.sort((a, b) => rank(a) - rank(b) || a.localeCompare(b)).map((file) => ({ id: id(file), title: id(file) === 'india_history_places' ? 'History places' : words(id(file)), file }));
}

// ---- Home ---------------------------------------------------------------------------------------

/** The line of a suite's log that says how many tests ran. */
function testCount(log) {
  const text = log.replace(/\u001b\[[0-9;]*m/g, '');
  const last = (re) => [...text.matchAll(re)].pop();
  const vitest = last(/Tests\s+(.*\d+ passed.*)/g);
  if (vitest) return vitest[1].trim();
  const node = last(/^\D{0,3}pass (\d+)$/gm);
  if (node) return `${node[1]} passed, ${last(/^\D{0,3}fail (\d+)$/gm)?.[1] ?? 0} failed`;
  const python = last(/^Ran (\d+) tests?/gm);
  if (python) return `${python[1]} tests run`;
  const other = last(/^(\d+ tests?, .*|=*\s*\d+ passed.*|Ran \d+ tests?.*|.* OK\b.*|OK\b.*)$/gm);
  return other ? other[1].replace(/=+/g, '').trim() : '';
}

function testResults(dir) {
  const file = path.join(dir, 'results.json');
  if (!fs.existsSync(file)) return '<p>No test run recorded yet. Run <code>bash Scripts/test_all.sh</code>.</p>';
  const { finished, suites } = JSON.parse(fs.readFileSync(file, 'utf8'));
  const log = (name) => { const f = path.join(dir, `${name}.log`); return fs.existsSync(f) ? fs.readFileSync(f, 'utf8') : ''; };
  const passed = suites.filter((s) => s.passed).length;
  const rows = suites.map((s) => `<tr><td>${escapeHtml(s.name)}</td><td class="${s.passed ? 'good' : 'bad'}">${s.passed ? 'Pass' : 'Fail'}</td><td>${escapeHtml(testCount(log(s.name)))}</td><td class="num">${s.seconds}</td></tr>`);
  const failures = suites.filter((s) => !s.passed).map((s) => `<h3>${escapeHtml(s.name)} output</h3><pre><code>${escapeHtml(log(s.name).split('\n').slice(-40).join('\n'))}</code></pre>`);
  return `<p><span class="${passed === suites.length ? 'good' : 'bad'}">${passed} of ${suites.length} suites passed</span> on ${new Date(finished).toLocaleString('en-IN', { dateStyle: 'long', timeStyle: 'short', timeZone: 'Asia/Kolkata' })} IST.</p>
<div class="scroll"><table><thead><tr><th>Suite</th><th>Result</th><th>Tests</th><th>Seconds</th></tr></thead><tbody>${rows.join('')}</tbody></table></div>${failures.join('')}`;
}

function home(known, resultsDir) {
  const progress = read('PROGRESS.md');
  const section = (name) => progress.match(new RegExp(`^## ${name}\\r?\\n([\\s\\S]*?)(?=^## |(?![\\s\\S]))`, 'm'))?.[1] ?? '';
  const show = (name) => renderMarkdown(section(name), linkFrom('PROGRESS.md', known)).html;
  return page('Home', '/', `<h1>DABDABA</h1><p>Online open-world roleplay set in India, for Android first. Rated 16+.</p>
<h2>Milestones</h2>${show('Milestones')}
<h2>Last test run</h2>${testResults(resultsDir)}
<h2>Local backend</h2><p id="backend-status" class="dim" role="status">Checking…</p>
<p id="backend-link" hidden><a href="http://localhost:7351">Open the Nakama console</a>. The sign-in details are in <code>Server/nakama/.env</code>.</p>
<p id="backend-help" hidden>It needs Docker Desktop, which needs WSL. Follow part 1, step 2 of <a href="${docUrl('MANUAL_STEPS.md')}">MANUAL_STEPS.md</a>, then run <code>Scripts/dev_up</code> again.</p>
<h2>Next</h2>${show('Next')}`);
}

/** The Look pages. The server calls this too, so a new picture or answer shows without a new build. */
export function buildLook(out = OUT, project = ROOT) {
  const state = lookState(project, JSON.parse(read('data/tables/look.json')).bookmarks);
  fs.mkdirSync(path.join(out, 'look'), { recursive: true });
  copyPictures(state, out);
  fs.writeFileSync(path.join(out, 'look/index.html'), page('Look', '/look/', lookBody(state, docUrl)));
  fs.writeFileSync(path.join(out, 'look/test.html'), page('Blind test', '/look/', testBody(state)));
}

// ---- Build --------------------------------------------------------------------------------------

export function build(out = OUT, resultsDir = RESULTS) {
  fs.rmSync(out, { recursive: true, force: true });
  const write = (url, html) => {
    const file = path.join(out, url.endsWith('/') ? `${url}index.html` : url);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, html);
  };
  for (const f of ['portal.css', 'portal.js', 'look.js']) write(`/${f}`, fs.readFileSync(path.join(HERE, 'src', f)));

  const groups = docGroups();
  const known = new Set(groups.flatMap(([, files]) => files));
  write('/', home(known, resultsDir));

  const docNav = (current) => `<nav class="side" aria-label="Documents">${groups.map(([name, files]) => `<h2>${name}</h2>${files.map((f) => `<a href="${docUrl(f)}"${f === current ? ' aria-current="page"' : ''}>${escapeHtml(path.posix.basename(f, '.md').replace(/_/g, ' '))}</a>`).join('')}`).join('')}</nav>`;
  for (const file of known) {
    const text = read(file);
    const body = file.endsWith('.md') ? renderMarkdown(text, linkFrom(file, known)).html : `<h1>${escapeHtml(path.posix.basename(file))}</h1><pre><code>${escapeHtml(text)}</code></pre>`;
    write(docUrl(file), page(path.posix.basename(file), '/docs/', `<div class="split">${docNav(file)}<article><p class="dim">${escapeHtml(file)}</p>${body}</article></div>`));
  }
  write('/docs/', page('Docs', '/docs/', `<div class="split">${docNav('')}<article><h1>Docs</h1><p>The design documents, every other file in <code>docs/</code>, the project files and the legal drafts.</p><ul>${groups[0][1].map((f) => `<li><a href="${docUrl(f)}">${escapeHtml(path.posix.basename(f, '.md').replace(/^\d+_/, '').replace(/_/g, ' '))}</a></li>`).join('')}</ul></article></div>`));

  buildLook(out);
  write('/story/', page('Story', '/story/', storyBody(loadSources(), docUrl)));

  const titles = JSON.parse(read('design/mockups/canvas.json')).boards;
  const order = Object.keys(titles);
  const mockups = fs.readdirSync(path.join(ROOT, 'design/mockups')).filter((f) => f.endsWith('.html')).sort((a, b) => order.indexOf(a) - order.indexOf(b));
  for (const f of mockups) write(`/mockups/files/${f}`, read(`design/mockups/${f}`));
  write('/mockups/files/support.js', fs.readFileSync(path.join(HERE, 'src/support.js')));
  const figures = mockups.map((f) => {
    const title = escapeHtml(titles[f]?.title ?? f);
    return `<figure><figcaption>${title} · <a href="/mockups/files/${f}">open alone</a></figcaption><div class="mock"><iframe src="/mockups/files/${f}" title="${title}"></iframe></div></figure>`;
  });
  write('/mockups/', page('UI mockups', '/mockups/', `<h1>UI mockups</h1><p>${mockups.length} screens at 844×390, the design size. These are the design files, not screenshots of the game.</p>${figures.join('')}`));

  write('/history-map/map.html', read('design/india_history_map.html'));
  write('/history-map/', page('History map', '/history-map/', '<h1>History map</h1><p><a href="/history-map/map.html">Open full screen</a></p><iframe class="map" src="/history-map/map.html" title="Map of Indian history places"></iframe>'));

  const files = dataFiles();
  const dataNav = (current) => `<nav class="side" aria-label="Tables">${files.map((f) => `<a href="/data/${f.id}.html"${f.id === current ? ' aria-current="page"' : ''}>${f.title}</a>`).join('')}</nav>`;
  const filter = '<div class="filter"><label for="filter">Filter rows</label><input id="filter" type="search" autocomplete="off"><span id="filter-count" class="dim" role="status"></span></div>';
  const contents = files.map((f) => ({ ...f, tables: tablesIn(JSON.parse(read(f.file))) }));
  for (const f of contents) {
    write(`/data/${f.id}.html`, page(f.title, '/data/', `<div class="split">${dataNav(f.id)}<div><h1>${f.title}</h1><p class="dim">${f.file}. Select a column heading to sort.</p>${filter}${f.tables.map((t) => `<h2>${escapeHtml(t.name)} (${t.rows.length})</h2>${sortable(t.rows)}`).join('')}</div></div>`));
  }
  const summary = (f) => f.tables.filter((t) => t.name !== 'Settings and notes').map((t) => `${t.rows.length} ${t.name.toLowerCase()}`).join(', ') || 'settings';
  write('/data/', page('Data', '/data/', `<div class="split">${dataNav('')}<div><h1>Data</h1><p>The game and the backend both read these tables.</p><ul>${contents.map((f) => `<li><a href="/data/${f.id}.html">${f.title}</a>: ${summary(f)}</li>`).join('')}</ul></div></div>`));

  const rpcs = readRpcs(ROOT);
  const callers = [...new Set(rpcs.map((r) => r.who))].map((w) => `${rpcs.filter((r) => r.who === w).length} ${w.toLowerCase()}`).join(', ');
  const md = (s) => inline(s, () => null);
  const rows = rpcs.map((r) => `<tr><td><code>${r.id}</code></td><td>${r.who}</td><td>${r.who === 'Game server only' ? '' : r.banned ? 'Yes' : 'No'}</td><td>${md(r.request)}</td><td>${md(r.result)}</td><td>${path.posix.basename(r.file)}</td></tr>`);
  write('/backend/', page('Backend', '/backend/', `<h1>Backend</h1><p>${rpcs.length} RPCs, read from the backend code: ${callers}. Moderators and faction officers must be signed in too. Banned players can only call the ones marked Yes.</p>
<p><span id="backend-status" class="dim" role="status">Checking…</span> <a id="backend-link" href="http://localhost:7351" hidden>Open the Nakama console</a><span id="backend-help" hidden>The <a href="/">home page</a> says how to start it.</span></p>${filter}
<div class="scroll"><table class="sortable">${head(['RPC', 'Who can call it', 'Banned players', 'Request', 'Reply or purpose', 'Code'])}<tbody>${rows.join('\n')}</tbody></table></div>`));
  return { docs: known.size, mockups: mockups.length, tables: files.length, rpcs: rpcs.length };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const r = build();
  console.log(`Portal built: ${r.docs} documents, ${r.mockups} mockups, ${r.tables} data files, ${r.rpcs} RPCs.`);
}
