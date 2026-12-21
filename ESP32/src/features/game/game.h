// "99" by rxi, ported to a 64x64 HUB75 panel on an ESP32.
// This part has no Arduino code, so it also builds on a PC for testing.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SCREEN_W 64
#define SCREEN_H 64

// Buttons the game understands (same names as the original's main.lua).
// Set each one to true while its button is held down.
struct GameInput {
  bool left, right, up, down, jump, pause, mute;
};

bool game_init(uint32_t randomSeed);               // false = not enough memory
void game_free();                                  // gives the game's memory back

// Saving: the whole game goes through these, piece by piece. They return false if it failed.
typedef bool (*GameWrite)(const void *data, size_t size, void *ctx);
typedef bool (*GameRead)(void *data, size_t size, void *ctx);
bool game_save(GameWrite write, void *ctx);   // to continue the game later
bool game_load(GameRead read, void *ctx);     // after game_init(); false = no save of this game, start a new one
size_t game_save_size();                      // how many bytes game_save() writes
void game_update(float dt, const GameInput &in);   // dt in seconds
void game_draw(uint16_t *fb);                      // fills 64*64 RGB565 pixels
int  game_entity_count();                          // for the Serial diagnostics
int  game_coins();
int  game_deaths();
