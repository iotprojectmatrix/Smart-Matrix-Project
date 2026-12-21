// "99" by rxi: a platform game, collect 99 coins. Played with the WiFi controller: the joystick walks
// (down looks down), the yellow key jumps, the red key pauses.
// While it runs it takes about 55 KB of memory, in pieces of 8 KB at most. When another feature
// starts (also TIME UP or a reminder) the game is saved to the flash and its memory given back;
// coming back continues it, even after a restart. A new firmware upload starts a new game
// (the save is a copy of the game's memory, and a new upload moves things around in it).
#pragma once
#include "../../Feature.h"

class GameFeature : public Feature {
public:
  const char *name() override { return "game"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override;
  void newGame();   // forgets the save; a running game starts over
  // A reminder dot went away: nothing to do, the game draws the whole panel every frame.
  // (The default, end() and begin(), would save and load the game each time.)
  void redraw(MatrixPanel_I2S_DMA *) override { waiting = false; }

private:
  bool save();
  bool load();
  void showWaiting();
  void updateController();
  void showCoinLeds(int blink);   // 1 all on, 0 all off, -1 the coin count
  void updateBlink();

  MatrixPanel_I2S_DMA *panel = nullptr;
  uint16_t *frame = nullptr;   // the picture, 64x64 RGB565 (8 KB)
  bool running = false;
  bool waiting = false;        // no controller: the game waits for it
  uint32_t lastFrame = 0;
  uint32_t blinkStart = 0;     // when the last coin blink started (0 = no blink)
  int blinkShown = -1;         // the blink step the LEDs show now
  int coins = -1;
  int deaths = 0;
};
