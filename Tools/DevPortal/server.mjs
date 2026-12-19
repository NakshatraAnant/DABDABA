// Serves the built portal to this PC only: node Tools/DevPortal/server.mjs
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { OUT, ROOT, buildLook } from './build.mjs';
import { answerError, paths, readScores, validateScores, writeScores } from '../DataBuild/photo_match.mjs';

export const PORT = 4000;
const TYPES = { '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.png': 'image/png', '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.webp': 'image/webp' };
const LOCAL = /^(localhost|127\.0\.0\.1)(:\d+)?$/;

export async function nakamaRunning() {
  try {
    return (await fetch('http://127.0.0.1:7350/healthcheck', { signal: AbortSignal.timeout(1500) })).ok;
  } catch {
    return false;
  }
}

/** Saves one answer of the blind test. Returns [status, text]. */
async function saveScore(req, project) {
  // Another website open in this browser must not be able to write here.
  const host = req.headers.host ?? '';
  if (!LOCAL.test(host) || (req.headers.origin && req.headers.origin !== `http://${host}`)) return [403, 'Only from this PC'];
  if (!/^application\/json\b/.test(req.headers['content-type'] ?? '')) return [415, 'JSON only'];
  let text = '';
  for await (const chunk of req) if ((text += chunk).length > 2000) return [413, 'Too long'];
  let answer;
  try {
    answer = { ...JSON.parse(text), date: new Date().toISOString().slice(0, 10) };
  } catch {
    return [400, 'Not JSON'];
  }
  const shots = JSON.parse(fs.readFileSync(path.join(ROOT, 'data/tables/look.json'), 'utf8')).bookmarks;
  const error = answerError(answer, shots);
  if (error) return [400, error];
  const file = paths(project).scores;
  const answers = [...readScores(file), answer];
  if (validateScores(answers, shots).length) return [409, 'This person already answered for these pictures'];
  writeScores(file, answers);
  return [200, 'Saved'];
}

/** root: the built pages. project: where the pictures and scores are. */
export function createServer(root = OUT, project = ROOT) {
  return http.createServer(async (req, res) => {
    const send = (code, type, body) => res.writeHead(code, { 'Content-Type': type, 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' }).end(body);
    if (req.method === 'POST' && req.url === '/api/look-score') {
      const [code, text] = await saveScore(req, project).catch((error) => [500, error.message]);
      return send(code, 'text/plain; charset=utf-8', text);
    }
    if (req.method !== 'GET' && req.method !== 'HEAD') return send(405, 'text/plain', 'GET only');
    if (req.url === '/api/status') return send(200, 'application/json', JSON.stringify({ portal: 'dabdaba', nakama: await nakamaRunning() }));
    if (/^\/look\/(test\.html)?(\?|$)/.test(req.url)) buildLook(root, project);
    let file;
    try {
      file = path.join(root, decodeURIComponent(new URL(req.url, 'http://localhost').pathname));
    } catch {
      return send(400, 'text/plain', 'Bad address');
    }
    if (path.resolve(file) !== path.resolve(root) && !file.startsWith(root + path.sep)) return send(404, 'text/plain', 'Not found');
    if (fs.existsSync(file) && fs.statSync(file).isDirectory()) file = path.join(file, 'index.html');
    if (!fs.existsSync(file)) return send(404, 'text/html; charset=utf-8', '<p>Page not found. <a href="/">Home</a></p>');
    return send(200, TYPES[path.extname(file)] ?? 'application/octet-stream', fs.readFileSync(file));
  });
}

/** Starts the portal, or reports that a portal is already running on the port. */
export function listen() {
  return new Promise((resolve, reject) => {
    const server = createServer();
    server.once('error', async (error) => {
      if (error.code !== 'EADDRINUSE') return reject(error);
      const other = await fetch(`http://127.0.0.1:${PORT}/api/status`, { signal: AbortSignal.timeout(3000) }).then((r) => r.json()).catch(() => null);
      if (other?.portal === 'dabdaba') resolve('already running');
      else reject(new Error(`Port ${PORT} is used by another program. Close it and run this again.`));
    });
    server.listen(PORT, '127.0.0.1', () => resolve('started'));
  });
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  console.log(`Portal ${await listen()}: http://localhost:${PORT}`);
}
