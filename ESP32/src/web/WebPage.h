// Don't use % in this page except for the %NAME% markers: the server fills those in.
#pragma once
#include <Arduino.h>

const char WEB_PAGE[] PROGMEM = R"html(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width">
<title>Smart Matrix</title>
</head>
<body>
<h1>Smart Matrix</h1>

<h2>Modes</h2>
<form action="/feature">
%MODES%
</form>

<h2>Clock theme</h2>
<form action="/theme">
%THEMES%
</form>
<form action="/clock">
<button name="do" value="night-on">Night preview on</button>
<button name="do" value="night-off">Night preview off</button>
<button name="do" value="jump">Mario jump</button>
<button name="do" value="comet">Send comet</button>
</form>

<h2>Time zone</h2>
<form action="/timezone">
%ZONES%
</form>

<h2>Image</h2>
<form action="/image">
%IMAGES%
</form>
<form action="/slideshow">
<label><input type="checkbox" name="on" value="1"%SLIDEON%> Slideshow</label>
every <input type="number" name="sec" min="1" max="600" value="%SLIDESEC%" style="width:4em"> s<br>
%SLIDEPICKS%<button>Save</button>
</form>
<input type="file" id="pick" accept="image/*"%IMAGEFULL%>

<h2>GIF</h2>
<form action="/gif">
%GIFS%
</form>
<form action="/gifslideshow">
<label><input type="checkbox" name="on" value="1"%GSLIDEON%> Slideshow</label>
every <input type="number" name="sec" min="1" max="600" value="%GSLIDESEC%" style="width:4em"> s
<small>(a GIF finishes before the next one starts)</small><br>
%GSLIDEPICKS%<button>Save</button>
</form>
<input type="file" id="gpick" accept="image/gif"%GIFFULL%>
<div id="editor" hidden>
<p><small>Drag the square to choose what the panel shows.</small></p>
<canvas id="view" style="touch-action:none;max-width:100vw;cursor:move"></canvas><br>
Size <input type="range" id="zoom" min="10" max="100" value="100">
<canvas id="preview" width="64" height="64" style="width:128px;image-rendering:pixelated;vertical-align:middle"></canvas><br>
<button id="send">Upload</button> <span id="state"></span>
</div>
<script>
const VIEW = 320, GIF_BYTES = 300 * 1024, PIECE = 16384;
const photo = document.createElement('canvas'), small = preview.getContext('2d', {willReadFrequently: true});
let frames, source, path, timer, side, x, y, drag;

function crop() {
  small.imageSmoothingQuality = 'high';
  small.fillStyle = 'black';
  small.fillRect(0, 0, 64, 64);
  small.drawImage(photo, x, y, side, side, 0, 0, 64, 64);
  return small.getImageData(0, 0, 64, 64).data;
}

function place() {
  const full = Math.min(photo.width, photo.height);
  const middle = side ? [x + side / 2, y + side / 2] : [photo.width / 2, photo.height / 2];
  side = full * zoom.value / 100;
  x = Math.max(0, Math.min(photo.width - side, middle[0] - side / 2));
  y = Math.max(0, Math.min(photo.height - side, middle[1] - side / 2));
  const k = view.width / photo.width, ctx = view.getContext('2d');
  ctx.fillStyle = 'black';
  ctx.fillRect(0, 0, view.width, view.height);
  ctx.drawImage(photo, 0, 0, view.width, view.height);
  ctx.fillStyle = 'rgba(0,0,0,0.6)';
  ctx.fillRect(0, 0, view.width, y * k);
  ctx.fillRect(0, (y + side) * k, view.width, view.height);
  ctx.fillRect(0, y * k, x * k, side * k);
  ctx.fillRect((x + side) * k, y * k, view.width, side * k);
  ctx.strokeStyle = 'rgba(255,255,255,0.5)';
  ctx.beginPath();
  for (let i = 1; i < 8; i++) {
    ctx.moveTo((x + side * i / 8) * k, y * k);
    ctx.lineTo((x + side * i / 8) * k, (y + side) * k);
    ctx.moveTo(x * k, (y + side * i / 8) * k);
    ctx.lineTo((x + side) * k, (y + side * i / 8) * k);
  }
  ctx.stroke();
  ctx.strokeStyle = 'white';
  ctx.strokeRect(x * k, y * k, side * k, side * k);
  crop();
}

function draw(i) {
  const ctx = photo.getContext('2d'), img = frames[i].img;
  if (img instanceof ImageData) return ctx.putImageData(img, 0, 0);
  ctx.clearRect(0, 0, photo.width, photo.height);
  ctx.drawImage(img, 0, 0);
}

function play(i) {
  draw(i);
  place();
  if (frames.length > 1) timer = setTimeout(play, frames[i].delay * 10, i + 1 < frames.length ? i + 1 : 0);
}

function start(list, w, h, input, url) {
  clearTimeout(timer);
  frames = list;
  source = input;
  path = url;
  photo.width = w;
  photo.height = h;
  const k = Math.min(1, VIEW / Math.max(w, h));
  view.width = Math.round(w * k);
  view.height = Math.round(h * k);
  side = 0;
  zoom.value = 100;
  state.textContent = '';
  input.after(editor);
  editor.hidden = false;
  play(0);
}

pick.onchange = () => {
  const img = new Image();
  img.onload = () => start([{img}], img.width, img.height, pick, '/image');
  img.src = URL.createObjectURL(pick.files[0]);
};

zoom.oninput = place;
view.onpointerdown = e => {
  drag = {px: e.clientX, py: e.clientY, x, y};
  view.setPointerCapture(e.pointerId);
};
view.onpointermove = e => {
  if (!drag) return;
  const k = view.clientWidth / photo.width;
  x = drag.x + (e.clientX - drag.px) / k;
  y = drag.y + (e.clientY - drag.py) / k;
  place();
};
view.onpointerup = view.onpointercancel = () => drag = null;

gpick.onchange = () => gpick.files[0].arrayBuffer().then(b => {
  const gif = readGif(new Uint8Array(b));
  start(gif.frames, gif.w, gif.h, gpick, '/gif');
}).catch(() => alert('Not a GIF this page can read'));

function unlzw(d, min, n) {
  const out = new Uint8Array(n), prefix = new Uint16Array(4096), suffix = new Uint8Array(4096);
  const first = new Uint8Array(4096), stack = new Uint8Array(4097), clear = 1 << min;
  for (let i = 0; i < clear; i++) suffix[i] = first[i] = i;
  let size = min + 1, next = clear + 2, old = -1, o = 0, acc = 0, bits = 0, q = 0;
  while (o < n) {
    while (bits < size && q < d.length) {
      acc |= d[q++] << bits;
      bits += 8;
    }
    if (bits < size) break;
    const code = acc & (1 << size) - 1;
    acc >>>= size;
    bits -= size;
    if (code == clear) {
      size = min + 1;
      next = clear + 2;
      old = -1;
      continue;
    }
    if (code == clear + 1) break;
    if (old < 0) {
      out[o++] = suffix[code];
      old = code;
      continue;
    }
    let c = code, s = 0;
    if (code >= next) {
      stack[s++] = first[old];
      c = old;
    }
    while (c >= clear) {
      stack[s++] = suffix[c];
      c = prefix[c];
    }
    stack[s++] = c;
    if (next < 4096) {
      prefix[next] = old;
      suffix[next] = c;
      first[next] = first[old];
      if (++next == 1 << size && size < 12) size++;
    }
    while (s && o < n) out[o++] = stack[--s];
    old = code;
  }
  return out;
}

function readGif(b) {
  const u16 = p => b[p] | b[p + 1] << 8, table = f => 3 << (f & 7) + 1;
  if (b[0] != 71 || b[1] != 73 || b[2] != 70) throw 0;
  const w = u16(6), h = u16(8), frames = [];
  let p = 13, gct, pixels = new Uint8ClampedArray(w * h * 4), delay = 0, trans = -1, disposal = 0;
  if (b[10] & 128) gct = b.subarray(p, p += table(b[10]));
  while (p < b.length && frames.length < 500) {
    const block = b[p++];
    if (block == 0x21) {
      if (b[p] == 0xF9) {
        disposal = b[p + 2] >> 2 & 7;
        delay = u16(p + 3);
        trans = b[p + 2] & 1 ? b[p + 5] : -1;
      }
      for (p++; b[p]; p += b[p] + 1);
      p++;
    } else if (block == 0x2C) {
      const fx = u16(p), fy = u16(p + 2), fw = u16(p + 4), fh = u16(p + 6), f = b[p + 8];
      p += 9;
      const ct = f & 128 ? b.subarray(p, p += table(f)) : gct, min = b[p++];
      let n = 0;
      for (let q = p; b[q]; q += b[q] + 1) n += b[q];
      const data = new Uint8Array(n);
      for (n = 0; b[p]; p += b[p] + 1) {
        data.set(b.subarray(p + 1, p + 1 + b[p]), n);
        n += b[p];
      }
      p++;
      const index = unlzw(data, min, fw * fh), rows = [], saved = disposal == 3 && pixels.slice();
      for (const [r0, step] of f & 64 ? [[0, 8], [4, 8], [2, 4], [1, 2]] : [[0, 1]])
        for (let r = r0; r < fh; r += step) rows.push(r);
      for (let r = 0; r < fh; r++) {
        const y = fy + rows[r];
        for (let c = 0; c < fw && y < h; c++) {
          const v = index[r * fw + c], o = (y * w + fx + c) * 4;
          if (v == trans || fx + c >= w || !ct || v * 3 >= ct.length) continue;
          pixels.set(ct.subarray(v * 3, v * 3 + 3), o);
          pixels[o + 3] = 255;
        }
      }
      frames.push({img: new ImageData(pixels.slice(), w, h), delay: delay < 2 ? 10 : delay});
      if (disposal == 2)
        for (let y = fy; y < Math.min(h, fy + fh); y++) pixels.fill(0, (y * w + fx) * 4, (y * w + Math.min(w, fx + fw)) * 4);
      if (saved) pixels = saved;
      delay = 0;
      trans = -1;
      disposal = 0;
    } else break;
  }
  if (!frames.length) throw 0;
  return {w, h, frames};
}

function lzw(px, out) {
  const dict = new Map();
  let acc = 0, bits = 0, size = 9, next = 258, cur = px[0];
  const put = code => {
    acc |= code << bits;
    for (bits += size; bits >= 8; bits -= 8) {
      out.push(acc & 255);
      acc >>>= 8;
    }
  };
  put(256);
  for (let i = 1; i < px.length; i++) {
    const key = cur << 8 | px[i], code = dict.get(key);
    if (code !== undefined) {
      cur = code;
      continue;
    }
    put(cur);
    if (next == 4096) {
      put(256);
      dict.clear();
      size = 9;
      next = 258;
    } else {
      if (next == 1 << size) size++;
      dict.set(key, next++);
    }
    cur = px[i];
  }
  put(cur);
  put(257);
  if (bits) out.push(acc);
}

function palette(keys) {
  const count = new Uint32Array(65536), channel = [k => k >> 8 & 248, k => k >> 3 & 252, k => k << 3 & 248];
  for (const frame of keys) for (const k of frame) count[k]++;
  const box = list => {
    let best = 0, axis = 0, total = 0;
    for (const k of list) total += count[k];
    for (let a = 0; a < 3; a++) {
      let lo = 255, hi = 0;
      for (const k of list) {
        const v = channel[a](k);
        if (v < lo) lo = v;
        if (v > hi) hi = v;
      }
      if (hi - lo > best) [best, axis] = [hi - lo, a];
    }
    return {list, axis, total, score: best * total};
  };
  const boxes = [box(count.reduce((list, n, k) => (n && list.push(k), list), []))];
  while (boxes.length < 255) {
    const b = boxes.reduce((m, b) => b.score > m.score ? b : m);
    if (!b.score) break;
    b.list.sort((m, n) => channel[b.axis](m) - channel[b.axis](n));
    let i = 0;
    for (let sum = 0; i < b.list.length - 2 && (sum += count[b.list[i]]) * 2 < b.total; i++);
    boxes.splice(boxes.indexOf(b), 1, box(b.list.slice(0, i + 1)), box(b.list.slice(i + 1)));
  }
  return boxes.map(b => channel.map(c => Math.round(b.list.reduce((s, k) => s + c(k) * count[k], 0) / b.total)));
}

function writeGif(list) {
  const keys = list.map(f => {
    const k = new Uint16Array(4096);
    for (let i = 0; i < 4096; i++) k[i] = (f.px[i * 4] & 248) << 8 | (f.px[i * 4 + 1] & 252) << 3 | f.px[i * 4 + 2] >> 3;
    return k;
  });
  const colors = palette(keys), nearest = new Int16Array(65536).fill(-1);
  const find = k => {
    if (nearest[k] < 0) {
      const r = k >> 8 & 248, g = k >> 3 & 252, b = k << 3 & 248;
      let best = 1e9;
      colors.forEach((c, i) => {
        const d = 2 * (c[0] - r) ** 2 + 4 * (c[1] - g) ** 2 + 3 * (c[2] - b) ** 2;
        if (d < best) [best, nearest[k]] = [d, i];
      });
    }
    return nearest[k];
  };
  const out = [71, 73, 70, 56, 57, 97, 64, 0, 64, 0, 0xF7, 0, 0];
  for (let i = 0; i < 256; i++) out.push(...(colors[i] || [0, 0, 0]));
  out.push(0x21, 0xFF, 11, ...[...'NETSCAPE2.0'].map(c => c.charCodeAt(0)), 3, 1, 0, 0, 0);
  const shots = [];
  let shown;
  for (let f = 0; f < list.length; f++) {
    const px = keys[f].map(find);
    let x0 = 64, y0 = 64, x1 = -1, y1 = -1;
    for (let i = 0; i < 4096; i++)
      if (!shown || px[i] != shown[i]) {
        x0 = Math.min(x0, i & 63);
        x1 = Math.max(x1, i & 63);
        y0 = Math.min(y0, i >> 6);
        y1 = Math.max(y1, i >> 6);
      }
    if (x1 < 0) {
      shots[shots.length - 1].delay += list[f].delay;
      continue;
    }
    const part = [];
    for (let y = y0; y <= y1; y++)
      for (let x = x0; x <= x1; x++) part.push(shown && px[y * 64 + x] == shown[y * 64 + x] ? 255 : px[y * 64 + x]);
    shots.push({x0, y0, w: x1 - x0 + 1, h: y1 - y0 + 1, part, delay: list[f].delay});
    shown = px;
  }
  for (const s of shots) {
    const delay = Math.min(s.delay, 65535), data = [];
    out.push(0x21, 0xF9, 4, 5, delay & 255, delay >> 8, 255, 0, 0x2C, s.x0, 0, s.y0, 0, s.w, 0, s.h, 0, 0, 8);
    lzw(s.part, data);
    for (let i = 0; i < data.length; i += 255) {
      const n = Math.min(255, data.length - i);
      out.push(n);
      for (let j = i; j < i + n; j++) out.push(data[j]);
    }
    out.push(0);
  }
  out.push(0x3B);
  return new Uint8Array(out);
}

const wait = ms => new Promise(done => setTimeout(done, ms));

// The board's health (see BoardStatus.cpp), or null if it doesn't answer
async function boardStatus() {
  try {
    const r = await fetch('/status', {cache: 'no-store', signal: AbortSignal.timeout ? AbortSignal.timeout(4000) : undefined});
    return r.ok ? await r.json() : null;
  } catch (e) {
    return null;
  }
}

// The connection broke during an upload: did the board restart, or can't it be reached?
async function lost(started) {
  state.textContent = 'Connection lost, checking the board...';
  for (let i = 0; i < 15; i++) {   // a restart takes a few seconds
    await wait(1000);
    const s = await boardStatus();
    if (!s) continue;
    if (s.uptime * 1000 < Date.now() - started)
      return 'Upload failed: the board restarted, after ' + s.started + '.' +
             (s.before ? ' Before the restart: ' + s.before + '.' : '');
    return 'Upload failed: the connection dropped, but the board kept running. Memory: ' + s.free +
           ' KB free, biggest block ' + s.block + ' KB. Try again.';
  }
  return "Upload failed: can't reach the board. Check that it's on and on the same WiFi as this device.";
}

async function upload(body) {
  const started = Date.now(), pieces = Math.ceil(body.length / PIECE);
  const name = source.files[0].name.replace(/\.[^.]*$/, '').replace(/[^A-Za-z0-9_-]/g, '_').slice(0, 24) || path.slice(1);
  for (let at = 0; at < body.length;) {
    state.textContent = 'Uploading... piece ' + (Math.floor(at / PIECE) + 1) + ' of ' + pieces;
    const piece = body.subarray(at, at + PIECE), more = at + piece.length < body.length;
    let r;
    try {
      r = await fetch(path + '?name=' + name + '&at=' + at + (more ? '&more=1' : ''),
                      {method: 'POST', headers: {'Content-Type': 'application/octet-stream'}, body: piece});
    } catch (e) {
      return state.textContent = await lost(started);
    }
    if (r.status == 503) await wait(30);
    else if (!r.ok) return state.textContent = await r.text();
    else at += piece.length;
  }
  state.textContent = 'Saving...';
  for (let i = 0; i < 100; i++) {   // until the board has written the last piece
    const s = await boardStatus();
    if (!s) return state.textContent = await lost(started);
    if (s.problem) return state.textContent = s.problem;
    if (!s.saving) break;
    await wait(100);
  }
  editor.hidden = true;
  pick.value = gpick.value = '';
  refresh(await (await fetch('/')).text());
}

send.onclick = () => {
  clearTimeout(timer);
  state.textContent = 'Uploading...';
  let body;
  if (path == '/image') {
    const rgba = crop(), pixels = new DataView(new ArrayBuffer(64 * 64 * 2));
    for (let i = 0; i < 64 * 64; i++)
      pixels.setUint16(i * 2, (rgba[i * 4] >> 3) << 11 | (rgba[i * 4 + 1] >> 2) << 5 | rgba[i * 4 + 2] >> 3, true);
    body = new Uint8Array(pixels.buffer);
  } else {
    let list = frames.map((f, i) => (draw(i), {px: crop(), delay: f.delay}));
    for (body = writeGif(list); body.length > GIF_BYTES; body = writeGif(list)) {
      const step = list.length / Math.max(1, Math.floor(list.length * GIF_BYTES / body.length * 0.95));
      list = Array.from({length: Math.round(list.length / step)}, (_, j) => ({
        px: list[Math.round(j * step)].px,
        delay: list.slice(Math.round(j * step), Math.round((j + 1) * step)).reduce((sum, f) => sum + f.delay, 0)
      }));
    }
  }
  upload(body).catch(e => state.textContent = 'Upload failed: ' + e.message);
};

// A form someone has typed or clicked in, and not sent yet: refreshing leaves it alone
document.addEventListener('input', e => { if (e.target.form) e.target.form.dataset.typed = '1'; });

// Buttons send their form in the background and then refresh the forms, so the page doesn't
// reload and jump back to the top
document.addEventListener('submit', async e => {
  const form = e.target;
  e.preventDefault();
  const data = new FormData(form);
  if (e.submitter && e.submitter.name) data.append(e.submitter.name, e.submitter.value);
  delete form.dataset.typed;   // sent, so it can show the board's copy
  try {
    const r = await fetch(form.action + '?' + new URLSearchParams(data));
    refresh(await r.text());
  } catch (err) {
    board.textContent = "Can't reach the board. Check that it's on and on the same WiFi as this device.";
  }
});

// Puts the forms of a fresh copy of the page in place of the old ones, except the ones being typed in.
// auto: the board changed by itself (a reminder rang, the slideshow moved on...), not after a button here.
function refresh(html, auto) {
  const fresh = new DOMParser().parseFromString(html, 'text/html');
  const keep = f => f.dataset.typed || f.contains(document.activeElement) && document.activeElement.matches('textarea, input[type=text], input:not([type])');
  // The reminders come as whole parts: how many forms they have changes
  for (const id of ['alerts', 'reminders']) {
    const now = document.getElementById(id), next = fresh.getElementById(id);
    if (now && next && ![...now.querySelectorAll('form')].some(keep)) now.replaceWith(next);
  }
  // The other forms are the same ones in the same order
  const others = d => [...d.querySelectorAll('form')].filter(f => !f.closest('#alerts, #reminders'));
  const now = others(document), next = others(fresh);
  if (now.length != next.length) return auto || location.reload();
  now.forEach((f, i) => { if (!keep(f)) f.replaceWith(next[i]); });
  for (const id of ['pick', 'gpick']) document.getElementById(id).disabled = fresh.getElementById(id).disabled;
  if (!auto) {
    lastPage = null;   // the page is fresh: the next status doesn't need another refresh
    showBoard();
  }
}
</script>

<h2>Text</h2>
<form action="/text">
<textarea name="t" rows="3" cols="30" maxlength="200" placeholder="Type a message">%TEXT%</textarea><br>
%TEXTCOLORS%<br>
Scroll speed: %TEXTSPEEDS%<br>
<label><input type="checkbox" name="scroll" value="1"%TEXTSCROLL%> Scroll even if it fits</label><br>
<button>Show text</button>
</form>
<p><small>Short text is shown big and still, long text scrolls. Enter starts a new line.
Accents and &hearts; &#9786; &#9834; &deg; &rarr; work too.</small></p>

<h2>Reminders</h2>
<div id="alerts">%ALERTS%</div>
<div id="reminders">%REMINDERS%</div>
<p><small>Tick no day to ring once.</small></p>

<h2>Timer</h2>
<form action="/timer">
<button name="sec" value="10">10 sec (test)</button>
<button name="sec" value="60">1 min</button>
<button name="sec" value="300">5 min</button>
<button name="sec" value="600">10 min</button>
<button name="sec" value="1500">25 min</button>
<button name="sec" value="3600">1 hour</button>
</form>
<form action="/timer">
<input type="number" name="h" min="0" max="9" placeholder="hours" style="width:5em">
<input type="number" name="min" min="0" max="599" placeholder="minutes" style="width:6em">
<input type="number" name="s" min="0" max="59" placeholder="seconds" style="width:6em">
<button>Set</button>
</form>
<form action="/timer">
<button name="do" value="toggle">Start / pause</button>
<button name="do" value="reset">Reset</button>
</form>

<h2>Stopwatch</h2>
<form action="/stopwatch">
<button name="do" value="toggle">Start / pause</button>
<button name="do" value="reset">Reset</button>
</form>

<h2>Game 99</h2>
<form action="/game">
<button name="do" value="new">New game</button>
</form>
<p><small>The game is saved when you leave it and continues where you left off.
Play with the WiFi controller: joystick to walk, yellow key to jump, red key to pause.</small></p>

<h2>Board</h2>
<p id="board"><small>Checking...</small></p>
<script>
function duration(s) {
  const h = Math.floor(s / 3600), m = Math.floor(s / 60) - 60 * h;
  return h ? h + ' h ' + m + ' min' : m ? m + ' min' : s + ' s';
}

let boardTimer;
let lastBoard = null;   // kept while the board can't be reached, so a crash report stays on the page
let lastPage = null;    // the board's fingerprint of what the page shows
// Every 2 seconds: the board's health, and whether something on the page changed on the board by itself
async function showBoard() {
  clearTimeout(boardTimer);
  const s = await boardStatus();
  if (s) {
    if (lastPage !== null && s.page !== lastPage) refreshPage();
    lastPage = s.page;
    lastBoard = s;
  }
  const b = lastBoard;
  board.innerHTML = !b ? "<small>Can't reach the board.</small>" : '<small>' +
    (s ? '' : "<b>Can't reach the board now.</b> What it said last:<br>") +
    (b.crash ? '<b>Last crash' + (b.crashAt ? ' (' + b.crashAt + ')' : '') + ':</b> ' + b.crash +
               ' <button type="button" onclick="clearCrash()">Clear</button><br>' : '') +
    'Running for ' + duration(b.uptime) + ', started after ' + b.started + '.' +
    (b.before ? ' Before that start: ' + b.before + '.' : '') +
    '<br>Memory: ' + b.free + ' KB free, biggest block ' + b.block + ' KB, lowest since start ' + b.lowest + ' KB.' +
    (b.failed ? '<br>Since the start, ' + b.failed + '.' : '') +
    '<br>Storage: ' + b.used + ' of ' + b.total + ' KB used.' +
    (b.problem ? '<br>Last problem: ' + b.problem : '') + '</small>';
  boardTimer = setTimeout(showBoard, s && document.hidden ? 15000 : 2000);
}
async function refreshPage() {
  try { refresh(await (await fetch('/', {cache: 'no-store'})).text(), true); } catch (e) {}
}
document.addEventListener('visibilitychange', () => { if (!document.hidden) showBoard(); });
async function clearCrash() {
  try { await fetch('/status?clear=crash'); } catch (e) {}
  showBoard();
}
showBoard();
</script>
</body>
</html>
)html";
