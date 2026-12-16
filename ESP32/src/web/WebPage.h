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
<input type="file" id="pick" accept="image/*"> <span id="state"></span>
<canvas id="canvas" width="64" height="64" hidden></canvas>
<script>
pick.onchange = () => {
  const file = pick.files[0];
  const picture = new Image();
  picture.onload = () => {
    const ctx = canvas.getContext('2d');
    const side = Math.min(picture.width, picture.height);
    ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(picture, (picture.width - side) / 2, (picture.height - side) / 2, side, side, 0, 0, 64, 64);
    const rgba = ctx.getImageData(0, 0, 64, 64).data;
    const pixels = new DataView(new ArrayBuffer(64 * 64 * 2));
    for (let i = 0; i < 64 * 64; i++)
      pixels.setUint16(i * 2, (rgba[i * 4] >> 3) << 11 | (rgba[i * 4 + 1] >> 2) << 5 | rgba[i * 4 + 2] >> 3, true);
    const name = file.name.replace(/\.[^.]*$/, '').replace(/[^A-Za-z0-9_-]/g, '_').slice(0, 24) || 'image';
    state.textContent = 'Uploading...';
    fetch('/image?name=' + name, {method: 'POST', headers: {'Content-Type': 'application/octet-stream'}, body: pixels.buffer})
      .then(r => r.ok ? location.reload() : r.text().then(t => state.textContent = t));
  };
  picture.src = URL.createObjectURL(file);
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
