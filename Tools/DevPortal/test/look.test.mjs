import assert from 'node:assert/strict';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { after, test } from 'node:test';
import { loadSources } from '../../DataBuild/build.mjs';
import { createServer } from '../server.mjs';

const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'dabdaba-look-'));
after(() => fs.rmSync(temp, { recursive: true, force: true }));
const put = (file, text) => { fs.mkdirSync(path.dirname(path.join(temp, file)), { recursive: true }); fs.writeFileSync(path.join(temp, file), text); };
const shots = loadSources()['look.json'].bookmarks;

test('the Look page pairs pictures, and the blind test saves answers', async () => {
  put('References/photomatch/docks_dawn.jpg', 'photo');
  put('References/photomatch/README.md', 'text');
  put('Game/Saved/LookCapture/high/docks_dawn.png', 'capture');
  put('Game/Saved/LookCapture/high/docks_dawn@noon.png', 'noon');
  const server = createServer(path.join(temp, 'site'), temp);
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  const base = `http://127.0.0.1:${server.address().port}`;
  const post = (body, headers = {}) => fetch(`${base}/api/look-score`, { method: 'POST', headers: { 'Content-Type': 'application/json', ...headers }, body: JSON.stringify(body) });
  try {
    const look = await (await fetch(`${base}/look/`)).text();
    for (const s of shots) assert.ok(look.includes(`id="${s.id}"`), s.id);
    assert.match(look, /0 of 24 scores pass/);
    assert.match(look, /High \(1 of 12 pairs ready\)/);
    assert.match(look, /High, noon/);

    const blind = await (await fetch(`${base}/look/test.html?tier=high&person=1`)).text();
    const { pairs } = JSON.parse(blind.match(/id="pairs">(.*?)<\/script>/)[1]);
    assert.equal(pairs.high.length, 1);
    assert.equal(pairs.ultra.length, 0);
    const [{ capture, photo }] = pairs.high;
    assert.doesNotMatch(capture.url + photo.url, /capture|photo|high|docks/);
    assert.equal(await (await fetch(base + capture.url)).text(), 'capture');

    const answer = { shot: 'docks_dawn', tier: 'high', person: 1, answer: 'photo', capture: capture.id, photo: photo.id };
    for (let person = 1; person <= 5; person++) assert.equal((await post({ ...answer, person })).status, 200);
    assert.equal((await post(answer)).status, 409);
    assert.equal((await post({ ...answer, name: 'Someone' })).status, 400);
    assert.equal((await post(answer, { Origin: 'http://example.com' })).status, 403);
    assert.equal((await post(answer, { 'Content-Type': 'text/plain' })).status, 415);
    assert.equal((await post({ ...answer, shot: 'x'.repeat(3000) })).status, 413);
    // A web address that points at this PC under another name must not get through either.
    const named = await new Promise((r) => http.request(`${base}/api/look-score`, { method: 'POST', headers: { Host: 'example.com', 'Content-Type': 'application/json' } }, (res) => { res.resume(); r(res.statusCode); }).end('{}'));
    assert.equal(named, 403);
    assert.match(await (await fetch(`${base}/look/`)).text(), /1 of 24 scores pass/);

    put('Game/Saved/LookCapture/high/docks_dawn.png', 'a newer capture');
    assert.match(await (await fetch(`${base}/look/`)).text(), /Picture changed, test again/);
  } finally {
    server.close();
  }
});
