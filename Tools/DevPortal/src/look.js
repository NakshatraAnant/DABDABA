// The blind test: shows each pair for a few seconds in a random order, then asks which one is the game.
const root = document.querySelector('#blind');
const [question, note, pair, choices, next, finished] = ['#question', '#note', '.pair', '#choices', '#next', '#finished'].map((s) => root.querySelector(s));
const images = [...pair.querySelectorAll('img')];
const wanted = new URLSearchParams(location.search);
const tier = wanted.get('tier');
const person = Number(wanted.get('person'));
const data = JSON.parse(document.querySelector('#pairs').textContent);
const seconds = Number(root.dataset.seconds);
const done = new Set(data.done);
const queue = (data.pairs[tier] ?? []).filter((p) => !done.has([p.shot, tier, person, p.capture.id, p.photo.id].join()));
for (let i = queue.length - 1; i > 0; i--) {
  const j = Math.floor(Math.random() * (i + 1));
  [queue[i], queue[j]] = [queue[j], queue[i]];
}
const total = queue.length;
let current = null;
let sides = [];

function end(text) {
  question.textContent = text;
  note.textContent = '';
  next.hidden = true;
  finished.hidden = false;
}

async function show() {
  current = queue.shift();
  sides = Math.random() < 0.5 ? ['game', 'photo'] : ['photo', 'game'];
  next.hidden = true;
  note.textContent = `Pair ${total - queue.length} of ${total}`;
  // Both must be ready before the clock starts, or the slower one gives itself away.
  await Promise.all(images.map((img, i) => { img.src = sides[i] === 'game' ? current.capture.url : current.photo.url; return img.decode(); }));
  pair.hidden = false;
  setTimeout(() => { pair.hidden = true; choices.hidden = false; choices.querySelector('button').focus(); }, seconds * 1000);
}

async function answer(side) {
  choices.hidden = true;
  const body = { shot: current.shot, tier, person, answer: side === '' ? 'unsure' : sides[Number(side)], capture: current.capture.id, photo: current.photo.id };
  const reply = await fetch('/api/look-score', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) }).catch(() => null);
  if (!reply?.ok) return end(`The answer was not saved: ${reply ? await reply.text() : 'the portal has stopped'}`);
  if (!queue.length) return end('Thank you. That was the last pair.');
  next.textContent = 'Show the next pair';
  next.hidden = false;
  next.focus();
}

next.addEventListener('click', () => show().catch(() => end('A picture could not be shown. Open the Look page again.')));
choices.addEventListener('click', (e) => { if (e.target.dataset.side !== undefined) answer(e.target.dataset.side); });
if (!total) end(data.pairs[tier]?.length ? 'This person has answered every pair.' : 'There are no pairs to show yet.');
