// Serves the built portal to this PC only: node Tools/DevPortal/server.mjs
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { OUT } from './build.mjs';

export const PORT = 4000;
const TYPES = { '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8', '.js': 'text/javascript; charset=utf-8' };

export async function nakamaRunning() {
  try {
    return (await fetch('http://127.0.0.1:7350/healthcheck', { signal: AbortSignal.timeout(1500) })).ok;
  } catch {
    return false;
  }
}

export function createServer(root = OUT) {
  return http.createServer(async (req, res) => {
    const send = (code, type, body) => res.writeHead(code, { 'Content-Type': type, 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' }).end(body);
    if (req.method !== 'GET' && req.method !== 'HEAD') return send(405, 'text/plain', 'GET only');
    if (req.url === '/api/status') return send(200, 'application/json', JSON.stringify({ portal: 'dabdaba', nakama: await nakamaRunning() }));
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
