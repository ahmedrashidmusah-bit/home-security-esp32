#pragma once
#include <pgmspace.h>

// The whole phone app. Try it without an ESP32: node tools/preview.mjs
static const char PHONE_PAGE[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#f4f7f8">
<title>Home security</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Cpath fill='%230b6e6e' d='M16 2 4 7v8c0 8 5 13 12 15 7-2 12-7 12-15V7z'/%3E%3C/svg%3E">
<style>
:root{--ink:#14303f;--soft:#526874;--line:#d9e2e5;--main:#0b6e6e;--ok:#0f6b46;--wait:#8a5200;--bad:#b3231b}
*{box-sizing:border-box}
[hidden]{display:none!important}
body{margin:0;background:#f4f7f8;color:var(--ink);font:16px/1.5 system-ui,sans-serif}
main{max-width:460px;margin:auto;padding:20px 16px 40px}
header{display:flex;justify-content:space-between;align-items:center;margin-bottom:16px}
h1{font-size:20px;margin:0}h2{font-size:17px;margin:28px 0 8px}p{margin:0}
.card{background:#fff;border:1px solid var(--line);border-radius:16px;padding:20px}
#now{border-top:6px solid var(--soft)}
#now b{display:block;font-size:32px;line-height:1.2}
#now p{color:var(--soft);margin-top:4px}
#now.armed{border-color:var(--ok)}#now.armed b{color:var(--ok)}
#now.leaving,#now.entry{border-color:var(--wait)}#now.leaving b,#now.entry b{color:var(--wait)}
#now.alarm{background:var(--bad);border-color:var(--bad)}#now.alarm b,#now.alarm p{color:#fff}
.stale{opacity:.45}
button,input[type=password]{font:inherit;width:100%;min-height:52px;border-radius:12px}
button{border:0;background:var(--main);color:#fff;font-weight:700;cursor:pointer;margin-top:12px}
button:active{filter:brightness(.9)}button:disabled{background:#dfe6e8;color:#526874;cursor:default}
button.off{background:var(--ink)}
button.plain{width:auto;min-height:44px;margin:0;background:none;color:var(--main);padding:0 4px}
:focus-visible{outline:3px solid #58b5b5;outline-offset:2px}
input[type=password]{border:1px solid #8a9ca4;padding:0 14px;margin:6px 0 12px;background:#fff;color:inherit}
.tick{display:flex;gap:10px;align-items:center;min-height:44px}.tick input{width:20px;height:20px}
.zones{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.zones div{background:#fff;border:1px solid var(--line);border-radius:12px;padding:12px 14px}
.zones span{display:block;color:var(--soft);font-size:14px}.zones .hot{border-color:var(--wait);background:#fff7e8}
.zones .hot b{color:var(--wait)}
ol{list-style:none;margin:0;padding:0 16px;background:#fff;border:1px solid var(--line);border-radius:12px}
li{padding:12px 0;border-top:1px solid var(--line)}li:first-child{border:0}
li small{display:block;color:var(--soft);font-size:14px}li.bad b{color:var(--bad)}li b{font-weight:600}
.note{background:#fff7e8;color:#6b4000;border-radius:12px;padding:12px 14px;margin-bottom:12px}
.wrong{color:var(--bad);margin-top:12px}
</style>
<main>
<header><h1>Home security</h1><button id="leave" class="plain" hidden>Sign out</button></header>

<form id="login" class="card" hidden>
  <label for="pass">App password</label>
  <input id="pass" type="password" autocomplete="current-password" required>
  <label class="tick"><input id="keep" type="checkbox"> Remember me on this phone</label>
  <button>Open</button>
  <p id="wrong" class="wrong" role="alert"></p>
</form>

<div id="app" hidden>
  <p id="lost" class="note" role="alert" hidden>Can't reach the alarm. Is this phone on the same Wi-Fi? What you see below may be old.</p>
  <section id="now" class="card" aria-live="polite"><b id="title"></b><p id="detail"></p></section>
  <button id="act"></button>
  <h2>Sensors</h2>
  <div class="zones">
    <div id="door"><span>Front door</span><b></b></div>
    <div id="window"><span>Window</span><b></b></div>
    <div id="living"><span>Living room</span><b></b></div>
    <div id="bedroom"><span>Bedroom</span><b></b></div>
  </div>
  <h2>History</h2>
  <ol id="history"></ol>
</div>
</main>
<script>
const $ = id => document.getElementById(id);
const KEY = 'alarm-password';
let password = localStorage.getItem(KEY) || sessionStorage.getItem(KEY) || '';
let status = null, shown = -1, sure = 0, timer = 0, sending = false;

const TEXT = {
  off: ['Off', () => 'The alarm is off.'],
  leaving: ['Leave now', s => `Armed in ${s.left} s`],
  armed: ['Armed', () => 'Your home is protected.'],
  entry: ['Door opened', s => `Alarm in ${s.left} s`],
  alarm: ['ALARM', s => s.siren ? 'The siren is on.' : 'The siren is resting. The alarm is still on.']
};

async function call(path, method = 'GET') {
  const stop = new AbortController();
  const late = setTimeout(() => stop.abort(), 5000);
  try {
    const answer = await fetch('/api/' + path, {
      method, signal: stop.signal, cache: 'no-store',
      headers: { 'X-App-Password': password, 'X-Phone-Time': String(Math.floor(Date.now() / 1000)) }
    });
    if (answer.status === 401 || answer.status === 429) {
      const e = new Error(await answer.text());
      e.signIn = true;
      throw e;
    }
    if (!answer.ok) throw new Error('Error ' + answer.status);
    return method === 'GET' ? await answer.json() : null;
  } finally { clearTimeout(late); }
}

function signOut(message = '') {
  clearTimeout(timer);
  localStorage.removeItem(KEY);
  sessionStorage.removeItem(KEY);
  password = '';
  status = null;
  shown = -1;
  $('history').replaceChildren();
  $('app').hidden = $('leave').hidden = true;
  $('login').hidden = false;
  $('wrong').textContent = message;
  $('pass').value = '';
}

function put(el, text) { if (el.textContent !== text) el.textContent = text; }

function zone(id, hot, yes, no) {
  $(id).className = hot ? 'hot' : '';
  put($(id).querySelector('b'), hot ? yes : no);
}

function draw() {
  const s = status, [title, detail] = TEXT[s.state];
  $('now').className = 'card ' + s.state;
  put($('title'), title);
  put($('detail'), detail(s));
  zone('door', s.door, 'Open', 'Closed');
  zone('window', s.window, 'Open', 'Closed');
  const calm = s.motionReady ? 'Clear' : 'Warming up';
  zone('living', s.living, 'Movement', calm);
  zone('bedroom', s.bedroom, 'Movement', calm);
  const act = $('act'), blocked = s.state === 'off' && s.window;
  act.className = s.state === 'off' ? '' : 'off';
  act.disabled = !!blocked || sending;
  put(act, sending ? 'Sending…' : blocked ? 'Close the window to arm'
    : s.state === 'off' ? 'Arm' : s.state === 'leaving' ? 'Cancel'
    : s.state === 'alarm' ? 'Switch alarm off'
    : s.state === 'armed' && Date.now() < sure ? 'Tap again to disarm' : 'Disarm');
}

function when(e) {
  if (e.clock === 'lost') return 'Before a restart, time unknown';
  if (e.clock === 'start') return 'Time not set yet';
  const d = new Date(e.t * 1000), time = d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
  return d.toDateString() === new Date().toDateString() ? 'Today, ' + time
    : d.toLocaleDateString([], { day: 'numeric', month: 'short' }) + ', ' + time;
}

async function loadHistory(last) {
  const list = await call('history');
  shown = last;
  $('history').replaceChildren(...(list.length ? list.map(e => {
    const li = document.createElement('li'), b = document.createElement('b'), small = document.createElement('small');
    if (e.bad) li.className = 'bad';
    b.textContent = e.what;
    small.textContent = when(e) + (e.by ? ', by ' + e.by : '');
    li.append(b, small);
    return li;
  }) : [Object.assign(document.createElement('li'), { textContent: 'Nothing has happened yet.' })]));
}

async function refresh() {
  clearTimeout(timer);
  const mine = password;
  try {
    const fresh = await call('status');
    if (mine !== password) return;
    status = fresh;
    $('login').hidden = true;
    $('app').hidden = $('leave').hidden = false;
    $('lost').hidden = true;
    $('app').querySelectorAll('.card,.zones').forEach(x => x.classList.remove('stale'));
    draw();
    if (fresh.last !== shown) await loadHistory(fresh.last);
  } catch (e) {
    if (mine !== password) return;
    if (e.signIn) return signOut(e.message);
    if (!status) {
      $('login').hidden = false;
      $('wrong').textContent = "Can't reach the alarm. Check the Wi-Fi and try again.";
      return;
    }
    $('lost').hidden = false;
    $('act').disabled = true;
    $('app').querySelectorAll('.card,.zones').forEach(x => x.classList.add('stale'));
  }
  clearTimeout(timer);
  if (!document.hidden) timer = setTimeout(refresh, 1000);
}

$('login').onsubmit = e => {
  e.preventDefault();
  password = $('pass').value;
  if (!/^[\x21-\x7e]+$/.test(password)) { $('wrong').textContent = 'Wrong password.'; return; }
  ($('keep').checked ? localStorage : sessionStorage).setItem(KEY, password);
  $('wrong').textContent = '';
  refresh();
};

$('act').onclick = async () => {
  if (status.state === 'armed' && Date.now() >= sure) {   // guards against a stray tap
    sure = Date.now() + 3000;
    setTimeout(() => status && draw(), 3050);
    return draw();
  }
  sure = 0;
  sending = true;
  draw();
  try {
    await call(status.state === 'off' ? 'arm' : 'disarm', 'POST');
    await new Promise(done => setTimeout(done, 150));
  } catch (e) {
    if (e.signIn) { sending = false; return signOut(e.message); }
  }
  sending = false;
  refresh();
};

$('leave').onclick = () => signOut();
document.onvisibilitychange = () => { if (!document.hidden && password) refresh(); };
if (password) refresh(); else $('login').hidden = false;
</script>
</html>)PAGE";
