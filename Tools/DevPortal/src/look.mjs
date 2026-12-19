// The Look page: each game picture beside the real photo, and the blind test with five people.
import fs from 'node:fs';
import path from 'node:path';
import { escapeHtml } from './markdown.mjs';
import { PEOPLE, SCORED_TIERS, SECONDS, SPOTTED_MAX, TIERS, fingerprint, paths, photoMatchProblems, picturesIn, readScores, shotResult } from '../../DataBuild/photo_match.mjs';

const name = (tier) => tier[0].toUpperCase() + tier.slice(1);

/** Every picture on this PC, with the neutral address the portal serves it at: the blind test must not give it away. */
export function lookPictures(root) {
  const at = paths(root);
  const entry = (file) => { const id = fingerprint(file); return { file, id, url: `/look/pictures/${id}${path.extname(file)}` }; };
  const all = (dir) => new Map([...picturesIn(dir)].map(([k, file]) => [k, entry(file)]));
  return { photos: all(at.photos), captures: new Map(TIERS.map((t) => [t, all(path.join(at.captures, t))])) };
}

export function lookState(root, shots) {
  const pictures = lookPictures(root);
  const answers = readScores(paths(root).scores);
  const now = (shot, tier) => ({ capture: pictures.captures.get(tier).get(shot)?.id, photo: pictures.photos.get(shot)?.id });
  return { shots, pictures, answers, now, problems: photoMatchProblems(shots, answers, now) };
}

const WORDS = { pass: 'Pass', fail: 'Fail', testing: 'In progress', changed: 'Picture changed, test again', untested: 'Not tested' };
const verdict = (r) => `<span class="${r.state === 'pass' ? 'good' : r.state === 'fail' || r.state === 'changed' ? 'bad' : 'dim'}">${WORDS[r.state]}</span>${r.people ? ` (${r.spotted} of ${r.people} picked out the game)` : ''}`;
const picture = (p, label) => `<figure><figcaption>${label}</figcaption>${p ? `<a href="${p.url}"><img src="${p.url}" alt="${label}" loading="lazy"></a>` : '<div class="empty">No picture yet</div>'}</figure>`;

export function lookBody(state, docUrl) {
  const { shots, pictures, answers, now, problems } = state;
  const ready = (tier) => shots.filter((s) => now(s.id, tier).capture && now(s.id, tier).photo).length;
  const total = shots.length * SCORED_TIERS.length;
  const rows = shots.map((s) => `<tr><td><a href="#${s.id}">${s.number}. ${escapeHtml(s.name)}</a></td>${SCORED_TIERS.map((t) => `<td>${verdict(shotResult(answers, s.id, t, now(s.id, t)))}</td>`).join('')}</tr>`);
  const sections = shots.map((s) => {
    const others = TIERS.flatMap((t) => [...pictures.captures.get(t)].filter(([k]) => k.startsWith(`${s.id}@`)).map(([k, p]) => picture(p, `${name(t)}, ${k.split('@')[1].replace(/_/g, ' ')}`)));
    return `<section id="${s.id}"><h2>${s.number}. ${escapeHtml(s.name)}</h2><div class="shots">${picture(pictures.photos.get(s.id), 'Real photo')}${TIERS.map((t) => picture(pictures.captures.get(t).get(s.id), `Game, ${name(t)}`)).join('')}</div>
${others.length ? `<details><summary>In other light (${others.length})</summary><div class="shots">${others.join('')}</div></details>` : ''}</section>`;
  });
  const people = Array.from({ length: PEOPLE }, (_, i) => `<option value="${i + 1}">Person ${i + 1}</option>`).join('');
  return `<h1>Look</h1><p>${problems.length ? `<span class="bad">${total - problems.length} of ${total} scores pass.</span> The release checklist stays closed until all do.` : `<span class="good">All ${total} scores pass.</span>`}</p>
<p>Photos go in <code>References/photomatch/</code> and game pictures come from the capture tool. <a href="${docUrl('docs/manual/M14_photo_match.md')}">Read the steps</a>.</p>
<div class="scroll"><table><thead><tr><th scope="col">Shot</th>${SCORED_TIERS.map((t) => `<th scope="col">${name(t)}</th>`).join('')}</tr></thead><tbody>${rows.join('')}</tbody></table></div>
<h2 id="blind-test">Blind test</h2><p>Ask ${PEOPLE} people who live in Mumbai, one at a time. Each sees a photo and a game picture side by side for ${SECONDS} seconds, then says which is the game. A shot passes when at most ${SPOTTED_MAX} of the ${PEOPLE} get it right. Do not let them see this page first. Their names are not stored.</p>
<form action="/look/test.html" class="filter"><label for="tier">Tier</label><select id="tier" name="tier">${SCORED_TIERS.map((t) => `<option value="${t}">${name(t)} (${ready(t)} of ${shots.length} pairs ready)</option>`).join('')}</select>
<label for="person">Who</label><select id="person" name="person">${people}</select><button>Start the test</button></form>
${sections.join('\n')}`;
}

/** The page the tester sees. It says nothing about which picture is which. */
export function testBody(state) {
  const small = (p) => ({ id: p.id, url: p.url });
  const pairs = Object.fromEntries(SCORED_TIERS.map((t) => [t, state.shots.flatMap((s) => {
    const [capture, photo] = [state.pictures.captures.get(t).get(s.id), state.pictures.photos.get(s.id)];
    return capture && photo ? [{ shot: s.id, capture: small(capture), photo: small(photo) }] : [];
  })]));
  const done = state.answers.map((a) => [a.shot, a.tier, a.person, a.capture, a.photo].join());
  return `<div id="blind" data-seconds="${SECONDS}"><h1 id="question">Which one is the game?</h1><p id="note" role="status">You see two pictures for ${SECONDS} seconds. One is a real photo and one is from a game.</p>
<div class="pair" hidden><img alt="Left picture"><img alt="Right picture"></div>
<div id="choices" class="filter" hidden><button type="button" data-side="0">Left is the game</button><button type="button" data-side="1">Right is the game</button><button type="button" data-side="">I can’t tell</button></div>
<button type="button" id="next">Show the first pair</button><p id="finished" hidden><a href="/look/">Back to the results</a></p></div>
<script type="application/json" id="pairs">${JSON.stringify({ pairs, done }).replace(/</g, '\\u003c')}</script><script src="/look.js" defer></script>`;
}

/** Copies the pictures that are in use, under their neutral addresses. */
export function copyPictures(state, out) {
  const all = [...state.pictures.photos.values(), ...[...state.pictures.captures.values()].flatMap((m) => [...m.values()])];
  const dir = path.join(out, 'look/pictures');
  const keep = new Set(all.map((p) => path.basename(p.url)));
  if (fs.existsSync(dir)) for (const f of fs.readdirSync(dir)) if (!keep.has(f)) fs.rmSync(path.join(dir, f));
  if (all.length) fs.mkdirSync(dir, { recursive: true });
  for (const p of all) if (!fs.existsSync(path.join(out, p.url))) fs.copyFileSync(p.file, path.join(out, p.url));
}
