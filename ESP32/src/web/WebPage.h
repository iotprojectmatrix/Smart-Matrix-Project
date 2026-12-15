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
<form action="/reminder">
<button name="do" value="dismiss">Dismiss</button>
<button name="do" value="snooze">Snooze 5 min</button>
</form>
%REMINDERS%
<p><small>Tick no day to ring once.</small></p>

<h2>Timer</h2>
<form action="/timer">
<button name="sec" value="10">10 sec (test)</button>
<button name="sec" value="60">1 min</button>
<button name="sec" value="300">5 min</button>
<button name="sec" value="600">10 min</button>
<button name="sec" value="1500">25 min</button>
</form>
<form action="/timer">
<input type="number" name="min" min="1" max="99" placeholder="minutes">
<button>Set</button>
</form>
<form action="/timer">
<button name="do" value="minus">-1 min</button>
<button name="do" value="plus">+1 min</button>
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
