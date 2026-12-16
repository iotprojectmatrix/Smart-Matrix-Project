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
<input type="file" id="pick" accept="image/*"%IMAGEFULL%>
<div id="editor" hidden>
<p><small>Drag the square to choose what the panel shows.</small></p>
<canvas id="view" style="touch-action:none;max-width:100vw;cursor:move"></canvas><br>
Size <input type="range" id="zoom" min="10" max="100" value="100">
<canvas id="preview" width="64" height="64" style="width:128px;image-rendering:pixelated;vertical-align:middle"></canvas><br>
<button id="send">Upload</button> <span id="state"></span>
</div>
<script>
const VIEW = 320;
let photo, side, x, y, drag;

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
  const small = preview.getContext('2d');
  small.imageSmoothingQuality = 'high';
  small.fillStyle = 'black';
  small.fillRect(0, 0, 64, 64);
  small.drawImage(photo, x, y, side, side, 0, 0, 64, 64);
}

pick.onchange = () => {
  photo = new Image();
  photo.onload = () => {
    const k = Math.min(1, VIEW / Math.max(photo.width, photo.height));
    view.width = Math.round(photo.width * k);
    view.height = Math.round(photo.height * k);
    side = 0;
    zoom.value = 100;
    state.textContent = '';
    editor.hidden = false;
    place();
  };
  photo.src = URL.createObjectURL(pick.files[0]);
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

send.onclick = () => {
  const rgba = preview.getContext('2d').getImageData(0, 0, 64, 64).data;
  const pixels = new DataView(new ArrayBuffer(64 * 64 * 2));
  for (let i = 0; i < 64 * 64; i++)
    pixels.setUint16(i * 2, (rgba[i * 4] >> 3) << 11 | (rgba[i * 4 + 1] >> 2) << 5 | rgba[i * 4 + 2] >> 3, true);
  const name = pick.files[0].name.replace(/\.[^.]*$/, '').replace(/[^A-Za-z0-9_-]/g, '_').slice(0, 24) || 'image';
  state.textContent = 'Uploading...';
  fetch('/image?name=' + name, {method: 'POST', headers: {'Content-Type': 'application/octet-stream'}, body: pixels.buffer})
    .then(r => r.ok ? location.reload() : r.text().then(t => state.textContent = t))
    .catch(() => state.textContent = 'Upload failed, check that the display is on');
};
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
%REMINDERS%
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
</body>
</html>
)html";
