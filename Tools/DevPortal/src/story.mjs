// The Story page: the mission graph, act by act, and how far each history chapter is from being allowed to ship.
import { escapeHtml } from './markdown.mjs';
import { chapterHash, isApproved } from '../../DataBuild/validate_campaign.mjs';

const BOX = { w: 190, h: 62, dx: 240, dy: 82 };

/** Places an act's missions in columns: each stands one column right of the last mission it needs inside the act. */
export function layout(missions) {
  const here = new Map(missions.map((m) => [m.id, m]));
  const columns = new Map();
  const columnOf = (m) => {
    if (!columns.has(m.id)) columns.set(m.id, Math.max(-1, ...m.requires.filter((r) => here.has(r)).map((r) => columnOf(here.get(r)))) + 1);
    return columns.get(m.id);
  };
  const used = [];
  return missions.map((m) => { const column = columnOf(m); used[column] = (used[column] ?? -1) + 1; return { mission: m, column, row: used[column] }; });
}

const lines = (title) => {
  const out = [''];
  for (const word of title.split(' ')) {
    if (out.length < 2 && `${out.at(-1)} ${word}`.trim().length > 22) out.push(word);
    else out[out.length - 1] = `${out.at(-1)} ${word}`.trim();
  }
  return out.map((l) => (l.length > 26 ? `${l.slice(0, 25)}…` : l));
};

export function graph(act, missions, titles) {
  const places = layout(missions);
  const at = new Map(places.map((p) => [p.mission.id, { x: 10 + p.column * BOX.dx, y: 10 + p.row * BOX.dy }]));
  const width = 20 + BOX.w + Math.max(...places.map((p) => p.column)) * BOX.dx;
  const height = 20 + BOX.h + Math.max(...places.map((p) => p.row)) * BOX.dy;
  const edges = missions.flatMap((m) => m.requires.filter((r) => at.has(r)).map((r) => {
    const [a, b] = [at.get(r), at.get(m.id)];
    const [x1, y1, x2, y2] = [a.x + BOX.w, a.y + BOX.h / 2, b.x, b.y + BOX.h / 2];
    return `<path d="M${x1} ${y1} C${x1 + 25} ${y1} ${x2 - 25} ${y2} ${x2} ${y2}"/>`;
  }));
  const nodes = places.map(({ mission: m }) => {
    const { x, y } = at.get(m.id);
    const text = lines(m.title);
    const kind = `${m.kind === 'history' ? 'History' : 'Present day'}, ${m.playable ? 'playable' : 'outline'}`;
    return `<a href="#${m.id}"><g class="${m.playable ? 'playable' : 'outline'}"><rect x="${x}" y="${y}" width="${BOX.w}" height="${BOX.h}" rx="4"/>
${text.map((t, i) => `<text x="${x + 10}" y="${y + 20 + i * 16}">${escapeHtml(t)}</text>`).join('')}<text class="kind" x="${x + 10}" y="${y + 54}">${kind}</text></g></a>`;
  });
  const outside = missions.flatMap((m) => m.requires.filter((r) => !at.has(r)).map((r) => `${m.title} needs ${titles.get(r)}`));
  return `<div class="scroll graph"><svg width="${width}" height="${height}" viewBox="0 0 ${width} ${height}" role="group" aria-label="Missions of ${escapeHtml(act.title)}">${edges.join('')}${nodes.join('')}</svg></div>
${outside.length ? `<p class="dim">From earlier acts: ${escapeHtml(outside.join('; '))}.</p>` : ''}`;
}

/** One row a chapter: is it written, and may it ship? */
export function chapterRows(sources) {
  const reviews = new Map(sources['campaign_reviews.json'].reviews.map((r) => [r.id, r]));
  return sources['campaign.json'].missions.filter((m) => m.kind === 'history').map((m) => {
    const review = reviews.get(m.id);
    const hash = chapterHash(sources, m.id);
    const signed = new Set(review.sign_offs.filter((s) => s.script_hash === hash).map((s) => s.reviewer.trim().toLowerCase())).size;
    return { mission: m, review, hash, signed, old: review.sign_offs.length - review.sign_offs.filter((s) => s.script_hash === hash).length, approved: isApproved(review, hash) };
  });
}

export function storyBody(sources, docUrl) {
  const campaign = sources['campaign.json'];
  const history = new Map(sources['history_missions.json'].missions.map((m) => [m.id, m]));
  const titles = new Map(campaign.missions.map((m) => [m.id, m.title]));
  const playable = campaign.missions.filter((m) => m.playable).length;
  const rows = chapterRows(sources);
  const blocked = rows.filter((r) => r.mission.playable && !r.approved);
  const state = (v) => (v === 'needed' ? '<span class="bad">Needed</span>' : escapeHtml(v.replace(/_/g, ' ')));
  const chapters = rows.map(({ mission: m, review, hash, signed, old, approved }) => {
    const h = history.get(m.history_mission);
    const doc = `docs/story/${m.id}.md`;
    return `<tr><td>${m.playable ? `<a href="${docUrl(doc)}">${escapeHtml(m.title)}</a>` : escapeHtml(m.title)}</td><td>${escapeHtml(h.date_label)}</td><td>${m.playable ? 'Full script' : 'Outline'}</td>
<td class="${approved ? 'good' : 'bad'}">${approved ? 'Approved' : 'Needs historian review'}</td><td>${signed} of ${review.sign_offs_required}${old ? ` (${old} for an older script)` : ''}</td><td>${state(review.community_reading)}</td><td>${state(review.legal_check)}</td><td><code>${hash}</code></td></tr>`;
  });
  const acts = campaign.acts.map((act) => {
    const missions = campaign.missions.filter((m) => m.act === act.id);
    const list = missions.map((m) => `<li id="${m.id}"><strong>${escapeHtml(m.title)}</strong> (${escapeHtml(m.title_hi)}) <code>${m.id}</code>${m.beats.length ? `<br>${escapeHtml(m.beats.join(' '))}` : ''}
<ul>${m.objectives.map((o) => `<li>${escapeHtml(o.title)}</li>`).join('')}</ul></li>`);
    return `<h2 id="${act.id}">${act.number ? `Act ${act.number}: ` : 'Prologue: '}${escapeHtml(act.title)}</h2><p class="dim">${act.release === 'launch' ? 'At launch' : escapeHtml(act.release.replace('_', ' ').replace(/^s/, 'S'))}</p>
${graph(act, missions, titles)}<details><summary>Objectives of these ${missions.length} missions</summary><ul>${list.join('')}</ul></details>`;
  });
  const endings = campaign.endings.map((e) => `<li><strong>${escapeHtml(e.title)}</strong>: ${escapeHtml(e.summary)}</li>`);
  return `<h1>Story</h1><p>${campaign.missions.length} missions, ${playable} playable and ${campaign.missions.length - playable} in outline. Read the scripts: <a href="${docUrl('docs/story/prologue.md')}">Prologue</a>, <a href="${docUrl('docs/story/act_1.md')}">Act 1</a>, <a href="${docUrl('docs/story/outline.md')}">everything else</a>.</p>
<h2>History chapters</h2><p>${blocked.length ? `<span class="bad">${blocked.length} playable ${blocked.length === 1 ? 'chapter' : 'chapters'} cannot ship yet</span>: ${escapeHtml(blocked.map((r) => r.mission.title).join(', '))}.` : '<span class="good">Every playable chapter may ship.</span>'} A chapter needs two historians, a community reading and a legal check. Changing its script cancels the signatures.</p>
<div class="scroll"><table><thead><tr>${['Chapter', 'When', 'Written', 'Review', 'Signed', 'Community reading', 'Legal check', 'Script hash'].map((t) => `<th scope="col">${t}</th>`).join('')}</tr></thead><tbody>${chapters.join('\n')}</tbody></table></div>
${acts.join('')}<h2>Endings</h2><ul>${endings.join('')}</ul>`;
}
