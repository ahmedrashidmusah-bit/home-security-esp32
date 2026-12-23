// Try the phone app without an ESP32: node tools/preview.mjs
// Then open http://localhost:8090. The password is practice123.
// Only the house is pretend. The page is the one the ESP32 serves.
import { createServer } from 'node:http';
import { readFileSync } from 'node:fs';

const file = readFileSync(new URL('../security/phone_page.h', import.meta.url), 'utf8');
const page = file.slice(file.indexOf('R"PAGE(') + 7, file.indexOf(')PAGE"'));
const house = { door: 0, window: 0, living: 0, bedroom: 0 };
let state = 'off', since = Date.now(), siren = 0, history = [], id = 0;

const left = total => Math.max(0, Math.ceil(total - (Date.now() - since) / 1000));
const go = next => { state = next; since = Date.now(); siren = next === 'alarm' ? 1 : 0; };
const note = (what, by = '', bad = 0) =>
  history.unshift({ id: ++id, t: Math.floor(Date.now() / 1000), clock: 'real', what, by, bad });
const alarm = why => { go('alarm'); note('ALARM: ' + why, '', 1); };

setInterval(() => {
  if (state === 'leaving' && !left(30)) { go('armed'); note('Armed'); }
  else if (state === 'armed' && house.window) alarm('window opened');
  else if (state === 'armed' && house.door) { go('entry'); note('Door opened, countdown started'); }
  else if (state === 'armed' && house.living) alarm('movement in the living room');
  else if (state === 'armed' && house.bedroom) alarm('movement in the bedroom');
  else if (state === 'entry' && house.window) alarm('window opened');
  else if (state === 'entry' && !left(15)) alarm('door opened, nobody disarmed it');
}, 100);

const controls = `<!doctype html><meta name="viewport" content="width=device-width"><title>Pretend house</title>
<body style="font:18px system-ui;padding:20px"><h1>Pretend house</h1>${Object.keys(house).map(k =>
  `<p><button style="font:inherit;padding:12px" onclick="fetch('/house/${k}',{method:'POST'}).then(r=>r.text()).then(t=>this.textContent=t)">${k}: ${house[k] ? 'on' : 'off'}</button>`).join('')}`;

createServer((req, res) => {
  const send = (code, body, type = 'text/plain') => res.writeHead(code, { 'Content-Type': type }).end(body);
  const path = req.url;
  if (path === '/') return send(200, page, 'text/html; charset=utf-8');
  if (path === '/house') return send(200, controls, 'text/html');
  if (path.startsWith('/house/') && req.method === 'POST') {
    const key = path.slice(7);
    if (!(key in house)) return send(404, 'Not found.');
    house[key] ^= 1;
    return send(200, `${key}: ${house[key] ? 'on' : 'off'}`);
  }
  if (!path.startsWith('/api/')) return send(404, 'Not found.');
  if (req.headers['x-app-password'] !== 'practice123') return send(401, 'Wrong password.');
  if (path === '/api/status') {
    return send(200, JSON.stringify({ state, left: state === 'leaving' ? left(30) : state === 'entry' ? left(15) : 0,
      ...house, motionReady: 1, siren, last: id }), 'application/json');
  }
  if (path === '/api/history') return send(200, JSON.stringify(history.slice(0, 40)), 'application/json');
  if (path === '/api/arm' && req.method === 'POST') {
    if (state === 'off') { if (house.window) note('Not armed: close the window first', 'phone'); else { go('leaving'); note('Arming, please leave', 'phone'); } }
    return send(202, 'Sent.');
  }
  if (path === '/api/disarm' && req.method === 'POST') {
    if (state !== 'off') { note(state === 'alarm' ? 'Alarm switched off' : 'Disarmed', 'phone'); go('off'); }
    return send(202, 'Sent.');
  }
  send(404, 'Not found.');
}).listen(8090, '127.0.0.1', () => console.log('Phone app: http://localhost:8090 (password practice123)\nPretend house: http://localhost:8090/house'));
