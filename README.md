## Smart Matrix Display Project by :
* Monder Abu Zmiro
* mohammad miari
* Moamen Kassem
  
## Details about the project
A smart and interactive 64x64 LED matrix display for the desk. It is controlled from a web page or an app on the phone, and with physical buttons on the device. It can show:
* an animated clock with selectable themes (e.g. a Mario theme), which change with the time of day (morning / night)
* uploaded images and GIFs, and custom text
* reminders that pop up at a set time, a countdown timer and a stopwatch
* a music visualizer that reacts to the music's volume

A real-time clock module keeps the time correct even without WiFi, and a light sensor adjusts the brightness to the room.
 
## Folder description :
* ESP32: source code for the esp side (firmware). `ESP32/controller_protocol.h` holds the messages shared with the WiFi controller.
* Controller: firmware for our WiFi game controller (CS-NETA-WiFi board with an ESP32-C3).
* Documentation: wiring diagram + basic operating instructions
* Unit Tests: tests for individual hardware components (input / output devices). Each test's pass criteria are in a comment at the top of its `.ino`.
* flutter_app : dart code for our Flutter app.
* Parameters (`ESP32/parameters.h`): pins and settings that can be modified IN YOUR CODE, used by the firmware and the unit tests

## ESP32 SDK version used in this project: 
* esp32 by Espressif Systems (Arduino core) - version 3.3.12, board "ESP32 Dev Module"
* esp32_bluepad32 by Ricardo Quesada - version 4.1.0, board "ESP32 Dev Module" - only for the DS4 controller test (PS4 controller over Bluetooth)
* The WiFi controller uses the same esp32 package, board "ESP32C3 Dev Module"

## Arduino/ESP32 libraries used in this project:
* ESP32 HUB75 LED MATRIX PANEL DMA Display (by mrcodetastic) - version 3.1.3
* Adafruit GFX Library - installed automatically with the library above
* Adafruit BusIO - installed automatically with the library above
* U8g2 (by oliver) and Adafruit NeoPixel - only for the WiFi controller firmware (its screen and LEDs)
* RTClib (by Adafruit) - for the DS3231 real-time clock
* ESP Async WebServer (by ESP32Async) - version 3.12.1 - for the web control page
* Async TCP (by ESP32Async) - version 3.6.1 - needed by ESP Async WebServer
* AnimatedGIF (by Larry Bank) - for the GIF feature
* ESP32-A2DP (by Phil Schatzmann) - version 1.8.12 - Bluetooth speaker for the visualizer. Not in the Library Manager: see step 8 below

## Getting started (after cloning the repo)

### 1. Install the tools (once per computer)
1. **Arduino IDE 2** - https://www.arduino.cc/en/software
2. **ESP32 support** - Tools > Board > Boards Manager, search `esp32`, install **esp32 by Espressif Systems**, version **3.3.12**.
   If it isn't listed: File > Preferences > "Additional boards manager URLs", add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`, then search again.
3. **Matrix library** - Sketch > Include Library > Manage Libraries, search `ESP32 HUB75 LED MATRIX PANEL DMA`,
   install **ESP32 HUB75 LED MATRIX PANEL DMA Display** by mrcodetastic, version **3.1.3**.
   When it asks about dependencies, choose **Install all** (this adds Adafruit GFX and Adafruit BusIO).
4. **USB driver (only if needed)** - our ESP32 board talks to the computer through a CP2102 chip.
   If no COM port appears when you plug the board in, install the **CP210x Universal Windows Driver** from Silicon Labs.
5. **Only for the DS4 controller test:** File > Preferences > "Additional boards manager URLs", add
   `https://raw.githubusercontent.com/ricardoquesada/esp32-arduino-lib-builder/master/bluepad32_files/package_esp32_bluepad32_index.json`,
   then in Boards Manager install **esp32_bluepad32**, version **4.1.0**. Pick its board under Tools > Board > **esp32_bluepad32** > ESP32 Dev Module.
6. **Only for the WiFi controller firmware:** in Manage Libraries install **U8g2** (by oliver) and **Adafruit NeoPixel**.
   Board: Tools > Board > esp32 > **ESP32C3 Dev Module**, and Tools > USB CDC On Boot > **Enabled** to see its messages.
7. **For the real-time clock:** in Manage Libraries install **RTClib** (by Adafruit).
8. **For images, GIFs and the visualizer:** in Manage Libraries install **AnimatedGIF** (by Larry Bank).
   Then download https://github.com/pschatzmann/ESP32-A2DP/archive/refs/heads/main.zip (don't unzip it) and add it with
   Sketch > Include Library > Add .ZIP Library. When compiling, its warning "AudioTools library is not included first or installed"
   is expected: our code sends the sound to the amp itself.

### 2. Get the code
```
git clone https://github.com/iotprojectmatrix/Smart-Matrix-Project.git
```

### 3. Run a sketch
1. Every sketch is a folder with a `.ino` file of the same name (Arduino requires this).
   Open the `.ino` with File > Open, for example `Unit Tests/matrix_color_test/matrix_color_test.ino`.
   Open it inside the cloned repo: the sketches read their pins and settings from `ESP32/parameters.h`.
2. Tools > Board > esp32 > **ESP32 Dev Module**.
3. Plug the ESP32 in with a micro-USB **data** cable and pick its port under Tools > Port.
   Not sure which port? Unplug the board: the port that disappears is the ESP32.
4. Click **Upload** (the arrow). If it stays on `Connecting...`, hold the **BOOT** button on the board until the upload starts.
5. Open Tools > Serial Monitor at **115200** baud to see the sketch's messages.

## Hardware
### In use now
* ESP32 DevKit V1 (CP2102 USB chip)
* 64x64 P3 RGB LED matrix, HUB75 input, 1/32 scan
* Our adapter board between them: the panel's 16-pin ribbon cable plugs into its header (red stripe = pin 1 = R1)
* Micro-USB data cable for the ESP32
* Panel power cable: USB on one end, the panel's 4-pin power connector (2 red, 2 black wires) on the other
* 5 V 2.4 A charger with 2 USB ports, one for each cable

### Planned (from our user stories, not connected yet)
* DS3231 real-time clock module - correct time without WiFi
* Light sensor - automatic brightness
* WiFi game controller (CS-NETA-WiFi board: its own ESP32-C3, joystick, 2 buttons, battery) - games, sends its input to the display wirelessly
* Rotary knob (wheel button) - setting the timer
* Speaker + small amplifier - reminder alarms and game sound, and the Bluetooth speaker for the visualizer.
  Assumed: MAX98357A I2S amp, BCLK = GPIO 32, LRC = GPIO 33, DIN = GPIO 2 (in `ESP32/parameters.h`), 4-8 ohm speaker, powered from the same 5 V charger
* SD card - storing images and GIFs

### Power (important)
The ESP32 and the panel each get their own cable:
* **ESP32 cable** (micro-USB into the ESP32) - carries the code from the laptop, and powers the ESP32.
* **Panel power cable** (into the panel's 4-pin connector: 2 red wires = 5 V, 2 black wires = GND) - powers the panel.

| | ESP32 cable | Panel power cable |
|---|---|---|
| Uploading code / Serial Monitor | Laptop | Not connected |
| Running the display | Charger | Charger |

* Never connect the laptop and the charger at the same time.
* Usual order: upload from the laptop → unplug the ESP32 cable from the laptop → plug both cables into the charger → plug the charger into the wall. Press **EN** on the ESP32 if the sketch doesn't start.
* While you upload, the panel may glow red and flicker even though its power cable isn't connected: it picks up a little power through the data wires from the ESP32. That's not a fault. Judge the colours only when it's on the charger.

## Troubleshooting
| Problem | Fix |
|---|---|
| No COM port appears | Install the CP210x driver. Try another USB cable: some only carry power. |
| `Failed to connect to ESP32 ... The serial TX path seems to be down` | Disconnect anything wired to the board (take it off the breadboard), close every Serial Monitor, lower Tools > Upload Speed, and hold BOOT during `Connecting...`. |
| `Could not open COMx, the port doesn't exist` (but the port is there) | A Serial Monitor is still open in another Arduino window. Close it and upload again. |
| Panel shows only red, or flickers | The panel power cable isn't connected, so the panel only gets a little power through the data wires. Plug both cables into the charger. |
| Picture repeated or rows in the wrong place | A row address pin is wrong in the sketch (E must be GPIO 18). Run the matrix unit test (`Unit Tests/matrix_color_test`). |
| Garbage on the panel although the wiring is right | In the sketch's `setup()`, try `cfg.driver = HUB75_I2S_CFG::FM6126A;` |
