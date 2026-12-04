// SPDX-License-Identifier: Apache-2.0
// StormGuard bridge: TCP NDJSON (sg-telemetryd on QNX, or sg-sim/sg-replay on a
// host) <-> WebSocket for the browser dashboard, plus the weather gateway.
//
//   node bridge/server.mjs --runtime 192.168.1.50:7600 --port 8080 [--lat 53.55 --lon -113.49]
//                          [--rwu /dev/ttyACM0 [--rwu-to 192.168.1.50:7601]]
//
// With --rwu, frames from the Roadside Weather Unit's USB serial port are
// forwarded unchanged to sg-controld on the car (bridge/rwu.mjs).
//
// The bridge only relays; it adds no telemetry of its own except a clearly
// typed "gateway" status record.

import { createServer } from 'node:http';
import { createConnection } from 'node:net';
import { readFile, stat } from 'node:fs/promises';
import { extname, join, normalize, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { WebSocketServer } from 'ws';
import { WeatherGateway } from './weather.mjs';
import { RwuForwarder } from './rwu.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const args = Object.fromEntries(
  process.argv.slice(2).reduce((acc, a, i, arr) => (a.startsWith('--') ? [...acc, [a.slice(2), arr[i + 1]]] : acc), []),
);
const RUNTIME = args.runtime || process.env.SG_RUNTIME || '127.0.0.1:7600';
const PORT = Number(args.port || process.env.PORT || 8080);
const LAT = args.lat != null ? Number(args.lat) : null;
const LON = args.lon != null ? Number(args.lon) : null;
const RWU_DEV = args.rwu || process.env.SG_RWU || null;
const RWU_TO = args['rwu-to'] || `${RUNTIME.split(':')[0]}:7601`;
const DIST = join(here, '..', 'dist');
const HISTORY = 3000; // 5 min of 10 Hz telemetry

// Commands the UI may send. Anything else is dropped here, before the runtime.
const ALLOWED = new Set(['set_demand', 'sim_set', 'fault', 'clear_fault', 'estop', 'reset_timing', 'inject_link_drop',
  'arm', 'disarm', 'stop', 'drive_mode', 'manual']);
// The browser that last sent a manual command. If it disconnects, the bridge
// zeroes the request at once instead of waiting for the controller's
// dead-man (300 ms); the controller still disarms after 1.5 s without
// commands, so a dead bridge is covered too.
let driver = null;

const history = [];
let lastProcesses = null; // latest sg-supervisor process table (QNX runtime only)
const events = [];
let runtimeUp = false;
let sock = null;
let rwu = null;

const wss = new WebSocketServer({ noServer: true });
function broadcast(line) {
  for (const c of wss.clients) if (c.readyState === 1) c.send(line);
}
function gatewayLine() {
  return JSON.stringify({ type: 'gateway', runtime: RUNTIME, runtime_connected: runtimeUp, weather: weather.status, forecast: weather.forecast, rwu: rwu ? rwu.status : null });
}

// ---- runtime TCP client with reconnect
function connect() {
  const [host, port] = RUNTIME.split(':');
  let buf = '';
  sock = createConnection({ host, port: Number(port) });
  sock.setNoDelay(true);
  sock.on('connect', () => {
    runtimeUp = true;
    broadcast(gatewayLine());
    const fc = weather.commandLine();
    if (fc) sock.write(fc + '\n');
  });
  sock.on('data', (d) => {
    buf += d.toString('utf8');
    let i;
    while ((i = buf.indexOf('\n')) >= 0) {
      const line = buf.slice(0, i);
      buf = buf.slice(i + 1);
      if (!line) continue;
      if (line.startsWith('{"type":"telemetry"')) {
        history.push(line);
        if (history.length > HISTORY) history.shift();
      } else if (line.startsWith('{"type":"processes"')) {
        lastProcesses = line;
      } else if (line.startsWith('{"type":"event"')) {
        events.push(line);
        if (events.length > 500) events.shift();
      }
      broadcast(line);
    }
  });
  const retry = () => {
    lastProcesses = null;
    if (runtimeUp) {
      runtimeUp = false;
      broadcast(gatewayLine());
    }
    sock = null;
    setTimeout(connect, 1000);
  };
  sock.on('error', () => {});
  sock.on('close', retry);
}

// ---- weather
const weather = new WeatherGateway({ lat: LAT, lon: LON, cachePath: join(here, '.cache', 'forecast.json') });
async function weatherTick() {
  await weather.refresh();
  const fc = weather.commandLine();
  if (fc && sock && runtimeUp) sock.write(fc + '\n');
  broadcast(gatewayLine());
}

// ---- HTTP (static dist) + WS upgrade
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.woff2': 'font/woff2', '.woff': 'font/woff', '.svg': 'image/svg+xml', '.json': 'application/json' };
const server = createServer(async (req, res) => {
  if (req.url === '/api/status') {
    res.writeHead(200, { 'content-type': 'application/json' });
    res.end(gatewayLine());
    return;
  }
  const rel = normalize(decodeURIComponent((req.url || '/').split('?')[0])).replace(/^(\.\.[/\\])+/, '');
  let file = join(DIST, rel === '/' ? 'index.html' : rel);
  try {
    if (!(await stat(file)).isFile()) file = join(DIST, 'index.html');
  } catch {
    file = join(DIST, 'index.html');
  }
  try {
    const body = await readFile(file);
    res.writeHead(200, { 'content-type': TYPES[extname(file)] || 'application/octet-stream' });
    res.end(body);
  } catch {
    res.writeHead(404);
    res.end('dashboard not built: run `npm run build`');
  }
});
server.on('upgrade', (req, socket, head) => {
  if (req.url !== '/ws') return socket.destroy();
  wss.handleUpgrade(req, socket, head, (ws) => wss.emit('connection', ws));
});
wss.on('connection', (ws) => {
  ws.send(gatewayLine());
  ws.send(JSON.stringify({ type: 'history', telemetry: history.slice(-HISTORY).map((l) => JSON.parse(l)), events: events.map((l) => JSON.parse(l)) }));
  if (lastProcesses) ws.send(lastProcesses);
  ws.on('message', (m) => {
    let j;
    try { j = JSON.parse(String(m)); } catch { return; }
    if (!j || !ALLOWED.has(j.cmd)) return;
    // Flatten to the runtime's flat-JSON command format.
    const flat = Object.fromEntries(Object.entries(j).filter(([, v]) => ['string', 'number', 'boolean'].includes(typeof v)));
    if (j.cmd === 'manual') driver = ws;
    if (sock && runtimeUp) sock.write(JSON.stringify(flat) + '\n');
  });
  ws.on('close', () => {
    if (driver !== ws) return;
    driver = null;
    if (sock && runtimeUp) sock.write(JSON.stringify({ cmd: 'manual', throttle: 0, turn: 0 }) + '\n');
  });
});

await weather.loadCache();
connect();
rwu = RWU_DEV ? new RwuForwarder({ device: RWU_DEV, target: RWU_TO }) : null;
if (rwu) {
  rwu.start();
  setInterval(() => broadcast(gatewayLine()), 2000);
}
weatherTick();
setInterval(weatherTick, weather.intervalS * 1000);
setInterval(() => broadcast(gatewayLine()), 5000);
server.listen(PORT, () => console.log(`stormguard bridge: http://localhost:${PORT}  runtime ${RUNTIME}  weather ${LAT != null ? `${LAT},${LON}` : 'disabled'}`));
