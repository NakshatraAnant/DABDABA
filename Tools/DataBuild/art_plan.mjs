// Writes ART_PRODUCTION.md from data/art_plan.json, so the sums are always right.
import fs from 'node:fs';
import path from 'node:path';

const SOURCES = { fab: 'Fab or Megascans', scan: 'Street scan', metahuman: 'MetaHuman', artist: 'Artist', record: 'Recorded' };
const PRIORITY = { 1: 'First', 2: 'Second', 3: 'After launch' };
const OTHER_TIERS = {
  surface: 'Textures 512 / 1K / 2K',
  decal: 'Textures 256 / 512 / 1K',
  garment: 'Inside the character budget',
  set: 'Street prop budget for each piece, 60 draw calls at most',
  animation: '30 frames a second, compressed; far people share',
  effect: '300 / 1,000 / 3,000 particles on screen',
  far_crowd: '800 triangles, 256 texture; cards 2 triangles',
  audio: '48 kHz masters, compressed for phones; 32 sounds at once',
  lut: '32 x 32 x 32 table',
  ui: 'Up to 1K, shared sheets',
  none: '',
};

export const rupees = (n) => `₹${n.toLocaleString('en-IN')}`;
const lakh = (n) => `₹${(n / 100000).toFixed(1)} lakh`;
const size = (n) => (n >= 1000 ? `${n / 1000}k` : String(n));
const texture = (n) => (n >= 1024 ? `${n / 1024}K` : String(n));
export const cost = (row) => row.n * row.unit;
export const rowsOf = (plan) => plan.sections.flatMap((s) => s.rows);

export function tierText(key, assets) {
  if (key in OTHER_TIERS) return OTHER_TIERS[key];
  const of = ['standard', 'high', 'ultra'].map((t) => assets[key][t]);
  const shared = of.every(([, t]) => t === 0);
  return `${of.map(([tris]) => size(tris)).join(' / ')} triangles; ${shared ? 'shared kit textures' : of.map(([, t]) => texture(t)).join(' / ')}`;
}

export function totals(plan) {
  const sum = (p) => rowsOf(plan).filter((r) => r.p === p).reduce((s, r) => s + cost(r), 0);
  const [first, second, later] = [sum(1), sum(2), sum(3)];
  const withReserve = (n) => Math.round(n * (1 + plan.reserve_percent / 100));
  return { first, second, later, must: withReserve(first), launch: withReserve(first + second) };
}

export function artPlanErrors(plan, assets) {
  const errors = [];
  const names = new Set();
  for (const s of plan.sections) for (const r of s.rows) {
    const at = `art_plan ${s.id} "${r.name}"`;
    if (names.has(r.name)) errors.push(`${at}: listed twice`);
    names.add(r.name);
    if (!SOURCES[r.src]) errors.push(`${at}: unknown source ${r.src}`);
    if (!PRIORITY[r.p]) errors.push(`${at}: unknown priority ${r.p}`);
    if (!(r.tier in OTHER_TIERS) && !assets[r.tier]) errors.push(`${at}: unknown tier budget ${r.tier}`);
    if (!Number.isInteger(r.n) || r.n < 1 || !Number.isInteger(r.unit) || r.unit < 0) errors.push(`${at}: needs a count and a price`);
    if (!r.how) errors.push(`${at}: says nothing about how to get it`);
  }
  const t = totals(plan);
  if (t.must > plan.budget_rupees) errors.push(`art_plan: the first set costs ${rupees(t.must)}, more than the budget of ${rupees(plan.budget_rupees)}`);
  return errors;
}

export function renderArtPlan(plan, assets) {
  const t = totals(plan);
  const over = t.launch - plan.budget_rupees;
  const part = (id, test = () => true) => plan.sections.find((s) => s.id === id).rows.filter((r) => r.p < 3 && test(r)).reduce((sum, r) => sum + cost(r), 0);
  const tables = plan.sections.map((s) => `## ${s.title}

${rupees(s.rows.reduce((sum, r) => sum + cost(r), 0))}

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
${[...s.rows].sort((a, b) => a.p - b.p).map((r) => `| ${r.name} | ${r.n} | ${SOURCES[r.src]} | ${r.how} | ${tierText(r.tier, assets)} | ${PRIORITY[r.p]} | ${rupees(cost(r))} |`).join('\n')}`);
  const bySource = Object.entries(SOURCES).map(([id, name]) => [name, rowsOf(plan).filter((r) => r.src === id && r.p < 3).reduce((sum, r) => sum + cost(r), 0)]);
  return `# Art production plan

<!-- Written by Tools/DataBuild from data/art_plan.json. Change that file, then run node Tools/DataBuild/build.mjs. -->

**All launch art costs about ${lakh(t.launch)}, which is ${over > 0 ? `${lakh(over)} more than` : 'within'} the ${lakh(plan.budget_rupees)} budget.** The First set alone needs ${lakh(t.must)}. Both figures include a ${plan.reserve_percent}% reserve. Servers, lawyers, historians, test phones and marketing are not in them, so the budget does not cover everything as planned.

Ways to close the gap:

| Choice | Saves about |
| --- | ---: |
| Release Quit India as the first chapter after launch, not at launch | ${rupees(part('ch_quit_india'))} |
| Dress the six zones yourself with the PCG tools | ${rupees(part('people', (r) => /^Level dressing/.test(r.name)))} |
| Order the Second set only after the closed test | ${rupees(t.second)} |

My advice is the first and the third. Kalinga alone shows what the history chapters are.

**These prices are my estimates, not quotes.** Public pay figures for 3D artists in India differ several times over, and I found only one public price for a day of motion capture (₹30,000, without clean-up). Get three quotes for each large item before you commit.

| Part | Cost |
| --- | ---: |
| First: needed for the Prologue, Act 1, both chapters and the photo-match test | ${rupees(t.first)} |
| Second: needed before launch, after the first set works on phones | ${rupees(t.second)} |
| Reserve, ${plan.reserve_percent}% | ${rupees(t.launch - t.first - t.second)} |
| **Launch total** | **${rupees(t.launch)}** |
| After launch, without the levels and people of the other 11 chapters | ${rupees(t.later)} |

| Launch cost by source | Cost |
| --- | ---: |
${bySource.map(([name, sum]) => `| ${name} | ${rupees(sum)} |`).join('\n')}

## How to work

1. **Make one corner first.** Finish 50 metres of Bazaar Lanes with one stall, one chawl front, the auto and five people. Check it on three phones and against its photo before ordering anything else.
2. **Then go zone by zone:** Bazaar Lanes, Chawl Blocks, Terminus Square, Business Strip, Sea Face, Harbour Docks. This follows the story.
3. **Then the chapters.** Order Kalinga and Quit India art only after the historians have signed the scripts.
4. **The Second set comes last.** The story and the photo-match test do not need it.

## Rules for every asset

- No real brands, car designs, police badges, State Emblem, readable number plates or faces of passers-by.
- Use the exact asset names in the manual steps. The game finds assets by path.
- Keep the licence, the source and the date of each asset. Keep a signed agreement with each artist and actor that gives DABDABA all rights.
- Buy nothing on Fab without the founder's yes. **Check the price of Megascans first:** the design documents call it free, but Epic has charged for parts of it since 2025.
- The PBR check (\`Tools/LookCheck\`) must pass before an asset is merged.

${tables.join('\n\n')}
`;
}

/** Asset paths the game uses that need an artist. Paths made by the editor scripts and by the engine are left out. */
export function usedAssetPaths(root) {
  const dirs = ['Game/Source', 'Game/Content/Python', 'Game/Config', 'Tools/MapPipeline/config', 'Tools/MapPipeline/mappipeline', 'Tools/MapPipeline/pcg_rules', 'data/tables'];
  const made = /^\/Game\/(Maps|Data|Localization|PCG|Story|Dir|UI\/Strings|World\/Look\/(MPC|Eras)|World\/Weather\/M)/;
  const found = new Set();
  for (const dir of dirs) for (const f of fs.readdirSync(path.join(root, dir), { recursive: true })) {
    if (!/\.(h|cpp|py|ini|json)$/.test(f)) continue;
    for (const [p] of fs.readFileSync(path.join(root, dir, f), 'utf8').matchAll(/\/Game\/[A-Za-z0-9_/]+/g)) if (!made.test(p) && !/^\/Game\/(World|History|World\/(Look|Weather|Vehicles))?\/?$/.test(p)) found.add(p);
  }
  return [...found].sort();
}
