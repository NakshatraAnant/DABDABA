// The photo-match test (docs/07_Look_bible.md): 12 game pictures against 12 real photos, shown to five people who live
// in Mumbai. The answers are in data/look_scores.json; the Dev Portal's Look page writes them.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

export const TIERS = ['standard', 'high', 'ultra'];
/** Standard is checked for readability, not realism. */
export const SCORED_TIERS = ['high', 'ultra'];
export const PEOPLE = 5;
/** How long both pictures are shown. */
export const SECONDS = 5;
/** A shot passes when no more than this many of the five picked out the game. */
export const SPOTTED_MAX = 2;
export const ANSWERS = ['game', 'photo', 'unsure'];
const PICTURE = /^[a-z_]+(@[a-z_]+)?\.(png|jpe?g|webp)$/;

export const paths = (root) => ({
  scores: path.join(root, 'data/look_scores.json'),
  photos: path.join(root, 'References/photomatch'),
  captures: path.join(root, 'Game/Saved/LookCapture'),
});

/** Short fingerprint of a picture, so that a new picture needs a new test. */
export const fingerprint = (file) => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex').slice(0, 12);

/** Pictures in a folder by name without extension. */
export function picturesIn(dir) {
  if (!fs.existsSync(dir)) return new Map();
  return new Map(fs.readdirSync(dir).filter((f) => PICTURE.test(f)).sort().map((f) => [f.slice(0, f.lastIndexOf('.')), path.join(dir, f)]));
}

export const readScores = (file) => (fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')).answers : []);

/** The result of one shot on one tier. `now` holds the fingerprints of the pictures on this PC, where there are any. */
export function shotResult(answers, shot, tier, now = {}) {
  const all = answers.filter((a) => a.shot === shot && a.tier === tier);
  const last = all.at(-1);
  // Only answers about the same two pictures count together, and the newest pair is the one that matters.
  const capture = now.capture ?? last?.capture;
  const photo = now.photo ?? last?.photo;
  const same = all.filter((a) => a.capture === capture && a.photo === photo);
  const people = new Set(same.map((a) => a.person)).size;
  const spotted = same.filter((a) => a.answer === 'game').length;
  const state = people < PEOPLE ? (people ? 'testing' : all.length ? 'changed' : 'untested') : spotted <= SPOTTED_MAX ? 'pass' : 'fail';
  return { people, spotted, state };
}

/** Shots that still need a passing score, as "High: Sea face at sunset (not tested)". Empty means the gate is open. */
export function photoMatchProblems(shots, answers, fingerprints = () => ({})) {
  const why = { changed: 'the picture changed since the test', testing: 'not every person has answered', untested: 'not tested', fail: 'too many people picked out the game' };
  return SCORED_TIERS.flatMap((tier) => shots.map((s) => [s, shotResult(answers, s.id, tier, fingerprints(s.id, tier)).state])
    .filter(([, state]) => state !== 'pass').map(([s, state]) => `${tier[0].toUpperCase()}${tier.slice(1)}: ${s.name} (${why[state]})`));
}

/** The fingerprints of the pictures on this PC. A build machine has none, and then the recorded answers decide. */
export function fingerprintsOnDisk(root) {
  const at = paths(root);
  const photos = picturesIn(at.photos);
  const captures = new Map(TIERS.map((t) => [t, picturesIn(path.join(at.captures, t))]));
  const of = (file) => (file ? fingerprint(file) : undefined);
  return (shot, tier) => ({ capture: of(captures.get(tier).get(shot)), photo: of(photos.get(shot)) });
}

/** What is wrong with one answer, or null. */
export function answerError(a, shots) {
  if (!a || typeof a !== 'object') return 'not an answer';
  const known = ['shot', 'tier', 'person', 'answer', 'capture', 'photo', 'date'];
  const extra = Object.keys(a).find((k) => !known.includes(k));
  if (extra) return `${extra} must not be stored`; // No names: the testers are only numbers.
  if (!shots.some((s) => s.id === a.shot)) return 'unknown shot';
  if (!SCORED_TIERS.includes(a.tier)) return 'this tier is not scored';
  if (!Number.isInteger(a.person) || a.person < 1 || a.person > PEOPLE) return `person must be 1 to ${PEOPLE}`;
  if (!ANSWERS.includes(a.answer)) return 'unknown answer';
  if (!/^[0-9a-f]{12}$/.test(a.capture) || !/^[0-9a-f]{12}$/.test(a.photo)) return 'the pictures are missing';
  if (!/^\d{4}-\d{2}-\d{2}$/.test(a.date)) return 'the date is missing';
  return null;
}

export function validateScores(answers, shots) {
  const errors = [];
  const seen = new Set();
  answers.forEach((a, i) => {
    const error = answerError(a, shots);
    if (error) errors.push(`look_scores answer ${i + 1}: ${error}`);
    const key = [a?.shot, a?.tier, a?.person, a?.capture, a?.photo].join();
    if (seen.has(key)) errors.push(`look_scores answer ${i + 1}: this person already answered for these pictures`);
    seen.add(key);
  });
  return errors;
}

export function writeScores(file, answers) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, `{\n  "answers": [${answers.map((a) => `\n    ${JSON.stringify(a)}`).join(',')}${answers.length ? '\n  ' : ''}]\n}\n`);
}
