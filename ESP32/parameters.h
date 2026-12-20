// User defined parameters: settings and pin numbers used by our code.
// Change them here, not inside the sketches.
#pragma once

// ---------------------------------------------------------------- 64x64 LED matrix

#define PANEL_WIDTH   64
#define PANEL_HEIGHT  64
#define PANEL_CHAIN   1       // number of panels chained together
#define BRIGHTNESS    64      // 0-255. About 25%, safe on our 5 V 2.4 A charger
#define PANEL_CLKPHASE false  // our panel reads data on the falling clock edge (true caused stray pixels)

// Panel pins, fixed by our adapter board (signal on the panel's HUB75 input -> ESP32 GPIO)
#define R1_PIN  25
#define G1_PIN  26
#define B1_PIN  27
#define R2_PIN  14
#define G2_PIN  12
#define B2_PIN  13
#define A_PIN   23
#define B_PIN   19
#define C_PIN   5
#define D_PIN   17
#define E_PIN   18   // needed for 64-row (1/32 scan) panels
#define LAT_PIN 4
#define OE_PIN  15
#define CLK_PIN 16

// All panel pins in the order the matrix library expects. Usage:
//   HUB75_I2S_CFG::i2s_pins pins = PANEL_PINS;
//   HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, PANEL_CHAIN, pins);
//   cfg.clkphase = PANEL_CLKPHASE;
#define PANEL_PINS {R1_PIN, G1_PIN, B1_PIN, R2_PIN, G2_PIN, B2_PIN, \
                    A_PIN, B_PIN, C_PIN, D_PIN, E_PIN, LAT_PIN, OE_PIN, CLK_PIN}

// ---------------------------------------------------------------- DS3231 real-time clock (I2C)

#define RTC_SDA_PIN   21
#define RTC_SCL_PIN   22

// Local time zone as a POSIX TZ string (Israel, with summer time). Every clock source uses it.
#define TIME_ZONE "IST-2IDT,M3.4.4/26,M10.5.0"

// ---------------------------------------------------------------- other parts

#define BOOT_BUTTON   0       // the BOOT button on the ESP32 board, usable as a button in sketches

// ---------------------------------------------------------------- Bluetooth speaker (visualizer)
// ASSUMED, not wired or tested yet: a MAX98357A I2S amp (from the course template) with a 4-8 ohm speaker,
// powered from the same 5 V charger. The template's pins (26, 25, 22) are taken by the panel and the RTC,
// so it uses the last 3 free output pins. GPIO 2 is a boot pin: the amp only listens on DIN, so uploads
// should still work. If they fail with the amp connected, move DIN to another pin.
#define AMP_BCLK_PIN  32
#define AMP_LRC_PIN   33      // also called WS or LRCLK
#define AMP_DIN_PIN   2
#define BT_NAME       "Smart Matrix"   // the name phones see when they pair

// GPIOs still free for the planned parts (light sensor, knob...):
//   34, 35, 36, 39             input only, no internal pull-up
// Don't use 0, 1 and 3 for parts: BOOT button and the USB serial port.
