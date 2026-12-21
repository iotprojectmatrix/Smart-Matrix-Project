// "99" by rxi (LOWREZJAM 2016), ported from its Lua source to C++ for a
// 64x64 HUB75 panel on an ESP32. Comments name the original Lua file each
// part comes from.
//
// Runs as the firmware's game feature (GameFeature.cpp), played with the WiFi controller.
// STEP 2: the whole game without sound:
//   controls, jumping, coins, checkpoints (with "Checkpoint!" text), water and
//   spike deaths with respawn, ghosts, rabbits and moving squares, the HUD,
//   pause, and the "YOU WIN!" screen after 99 coins.
// Not yet: sound and music.

#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>

#include "assets.h"
#include "map_data.h"
#include "font_data.h"

// ---------------------------------------------------------------- helpers

static inline int   imin(int a, int b) { return a < b ? a : b; }
static inline int   imax(int a, int b) { return a > b ? a : b; }
static inline float lumeSign(float x) { return x < 0 ? -1.0f : 1.0f; }       // lume.sign
static inline float lumeRound(float x) {                                       // lume.round
  return x >= 0 ? floorf(x + 0.5f) : ceilf(x - 0.5f);
}

static uint32_t rngState = 0x12345678u;
static float frand() {                     // 0 <= x < 1
  rngState ^= rngState << 13;
  rngState ^= rngState >> 17;
  rngState ^= rngState << 5;
  return (rngState >> 8) * (1.0f / 16777216.0f);
}
static float lumeRandom(float a, float b) { return a + frand() * (b - a); }  // lume.random

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

#define COLOR_WHITE  0xFFFF
#define COLOR_STROKE rgb(0x22, 0x20, 0x34)      // "#222034", the outline round text

// ---------------------------------------------------------------- framebuffer

static uint16_t *fb = nullptr;

static inline uint16_t blend565(uint16_t dst, uint16_t src, int a) {   // a = 0..255
  int dr = dst >> 11, dg = (dst >> 5) & 63, db = dst & 31;
  int sr = src >> 11, sg = (src >> 5) & 63, sb = src & 31;
  dr += ((sr - dr) * a) / 255;
  dg += ((sg - dg) * a) / 255;
  db += ((sb - db) * a) / 255;
  return (uint16_t)((dr << 11) | (dg << 5) | db);
}

// Copies an fw x fh rectangle starting at (sx0, sy0) of a picture that is
// imgW pixels wide. Mirrors it when flip is set.
static void blitRaw(const uint16_t *px, int imgW, int sx0, int sy0, int fw, int fh,
                    int dx, int dy, bool flip, float alpha) {
  if (alpha <= 0.0f) return;
  int a = (int)(alpha * 255.0f + 0.5f);
  if (a <= 1) return;
  int y0 = imax(0, -dy), y1 = imin(fh, SCREEN_H - dy);
  int x0 = imax(0, -dx), x1 = imin(fw, SCREEN_W - dx);
  for (int y = y0; y < y1; y++) {
    const uint16_t *row = px + (sy0 + y) * imgW + sx0;
    uint16_t *out = fb + (dy + y) * SCREEN_W + dx;
    for (int x = x0; x < x1; x++) {
      uint16_t c = row[flip ? (fw - 1 - x) : x];
      if (c == TRANSPARENT) continue;
      out[x] = (a >= 254) ? c : blend565(out[x], c, a);
    }
  }
}

// One frame of a sprite sheet. frame is 1-based, row by row like
// rxi/entity.lua's loadImage.
static void blit(const Img *img, int fw, int fh, int frame, int dx, int dy, bool flip, float alpha) {
  int cols = img->w / fw;
  int f = frame - 1;
  blitRaw(img->px, img->w, (f % cols) * fw, (f / cols) * fh, fw, fh, dx, dy, flip, alpha);
}

static void fillScreen(uint16_t c, float alpha) {
  int a = (int)(alpha * 255.0f + 0.5f);
  if (a <= 1) return;
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) fb[i] = (a >= 254) ? c : blend565(fb[i], c, a);
}

// ---------------------------------------------------------------- text (rxi/entity.lua setText)

#define TEXT_MAX_W 64
#define TEXT_MAX_H 12
struct TextImg {
  int w, h;
  uint16_t px[TEXT_MAX_W * TEXT_MAX_H];
};

// Renders text the way juno's ttf_render does, then adds the 1-pixel outline
// that Entity:setText draws when `stroke` is set.
static void renderText(TextImg &t, const Font &font, const char *s) {
  int w = 0;
  for (const char *p = s; *p; p++) if (*p >= 32 && *p < 127) w += font.glyphs[*p - 32].adv;
  int h = font.height;
  t.w = imin(w + 2, TEXT_MAX_W);
  t.h = imin(h + 2, TEXT_MAX_H);
  for (int i = 0; i < TEXT_MAX_W * TEXT_MAX_H; i++) t.px[i] = TRANSPARENT;
  static bool mask[TEXT_MAX_H][TEXT_MAX_W];
  memset(mask, 0, sizeof(mask));
  int xoff = 0;
  for (const char *p = s; *p; p++) {
    if (*p < 32 || *p >= 127) continue;
    const Glyph &g = font.glyphs[*p - 32];
    int gx = imax(xoff + g.x0, 0), gy = imax((int)g.y, 0);
    for (int y = 0; y < g.h; y++)
      for (int x = 0; x < g.w; x++)
        if (g.rows[y] & (0x80 >> x)) {
          int mx = gx + x, my = gy + y;
          if (mx < t.w - 2 && my < t.h - 2) mask[my][mx] = true;
        }
    xoff += g.adv;
  }
  for (int y = 0; y < t.h - 2; y++)          // outline first...
    for (int x = 0; x < t.w - 2; x++)
      if (mask[y][x])
        for (int oy = -1; oy <= 1; oy++)
          for (int ox = -1; ox <= 1; ox++)
            if (ox || oy) t.px[(1 + y + oy) * TEXT_MAX_W + (1 + x + ox)] = COLOR_STROKE;
  for (int y = 0; y < t.h - 2; y++)          // ...then the white letters on top
    for (int x = 0; x < t.w - 2; x++)
      if (mask[y][x]) t.px[(1 + y) * TEXT_MAX_W + (1 + x)] = COLOR_WHITE;
}

static void drawText(const TextImg &t, int x, int y, float alpha) {
  blitRaw(t.px, TEXT_MAX_W, 0, 0, t.w, t.h, x, y, false, alpha);
}

// ---------------------------------------------------------------- tweens (lib/flux.lua)

enum Ease : uint8_t { EASE_LINEAR, EASE_QUADOUT };
enum TweenGroup : uint8_t { TG_GLOBAL, TG_ENTITY };   // flux.tweens / each entity's own group
enum TweenDone : uint8_t { DONE_NONE, DONE_KILL_OVERLAY, DONE_FADEOUT_RESPAWN, DONE_FADEOUT_END };

struct Tween {
  bool active, inited;
  TweenGroup group;
  float *target;          // nullptr once a newer tween takes over this value
  float to, start, diff;
  float rate, progress, delay;
  Ease ease;
  TweenDone done;
  int arg;
  uint32_t born;
};

#define MAX_TWEENS 64
static Tween tweens[MAX_TWEENS];
static uint32_t tweenPass = 0;

static int tweenTo(TweenGroup g, float *target, float time, float to,
                   Ease ease = EASE_QUADOUT, float delay = 0) {
  for (int i = 0; i < MAX_TWEENS; i++) {
    if (tweens[i].active) continue;
    Tween &t = tweens[i];
    t.active = true;
    t.inited = false;
    t.group = g;
    t.target = target;
    t.to = to;
    t.rate = time > 0 ? 1.0f / time : 0;
    t.progress = time > 0 ? 0 : 1;
    t.delay = delay;
    t.ease = ease;
    t.done = DONE_NONE;
    t.arg = 0;
    t.born = tweenPass;   // a tween made during an update runs from the next one
    return i;
  }
  return -1;
}

static void onTweenDone(TweenDone d, int arg);

static void tweensUpdate(TweenGroup g, float dt) {
  uint32_t pass = ++tweenPass;
  for (int i = MAX_TWEENS - 1; i >= 0; i--) {
    Tween &t = tweens[i];
    if (!t.active || t.group != g || t.born == pass) continue;
    if (t.delay > 0) { t.delay -= dt; continue; }
    if (!t.inited) {
      // flux.clear: an older tween on the same value stops changing it
      for (int j = 0; j < MAX_TWEENS; j++)
        if (j != i && tweens[j].active && tweens[j].inited && tweens[j].group == g &&
            tweens[j].target == t.target)
          tweens[j].target = nullptr;
      if (t.target) { t.start = *t.target; t.diff = t.to - t.start; }
      t.inited = true;
    }
    t.progress += t.rate * dt;
    float p = t.progress;
    float x;
    if (p >= 1) x = 1;
    else if (t.ease == EASE_LINEAR) x = p;
    else { float q = 1 - p; x = 1 - q * q; }           // quadout, flux's default
    if (t.target) *t.target = t.start + x * t.diff;
    if (p >= 1) {
      t.active = false;
      onTweenDone(t.done, t.arg);
    }
  }
}

// Stops the tween in slot idx, but only if that slot still animates `target`
// (a finished tween's slot can be reused by a different tween).
static void tweenStop(int &idx, float *target) {
  if (idx >= 0 && tweens[idx].active && tweens[idx].target == target) tweens[idx].active = false;
  idx = -1;
}

// Forget tweens that point into memory that is about to be reused.
static void tweensForget(const void *begin, const void *end) {
  for (int i = 0; i < MAX_TWEENS; i++)
    if (tweens[i].active && (const void *)tweens[i].target >= begin &&
        (const void *)tweens[i].target < end)
      tweens[i].active = false;
}

// ---------------------------------------------------------------- entities (rxi/entity.lua)

enum Kind : uint8_t {
  K_PLAYER, K_COIN, K_CHECKPOINT, K_BUTTERFLY, K_GHOST, K_RABBIT, K_SQUARE,
  K_MAP, K_FX, K_TEXT, K_TILE
};

enum Side : uint8_t { SIDE_L = 1, SIDE_R = 2, SIDE_T = 4, SIDE_B = 8, SIDE_ALL = 15 };

struct Anim {
  uint8_t frames[16];
  uint8_t count;
  float period;
  bool loop;
};

static Anim makeAnim(std::initializer_list<int> frames, float fps, bool loop = true) {
  Anim a;
  memset(&a, 0, sizeof(a));
  for (int f : frames) if (a.count < 16) a.frames[a.count++] = (uint8_t)f;
  a.period = fps != 0 ? 1.0f / fabsf(fps) : 1;
  a.loop = loop;
  return a;
}

struct Entity {
  Kind kind;
  bool dead;
  float x, y, w, h;
  float lastX, lastY;
  float vx, vy, ax, ay, dragX, dragY, maxVX, maxVY;
  float offX, offY;
  int8_t origX;                   // centre used when mirroring (centerOrigin)
  const Img *img;
  uint8_t fw, fh;
  uint16_t frame;
  const Anim *anim;
  float animTimer, animPeriod;    // animPeriod > 0 overrides the anim's speed
  uint8_t animFrame;
  bool flip, autoFlip, solid, immovable, moves;
  uint8_t collidable;             // 0 = no, otherwise a mask of sides
  uint8_t touching;               // mask of sides touched this frame
  float flickerTimer;
  int8_t health;
  // player
  bool grounded, wasGrounded;
  // butterflies and mobs
  bool homeSet, active, attacking;
  float homeX, homeY, oscRate, oscMod;
  // moving squares (Entity:followPath)
  int16_t pathDef;                // index into obj_defs, -1 = no path
  int16_t pathIdx;                // 1-based like the Lua code
  float pathTimer, pathSpeed;
  // fx and text
  float life;
  const TextImg *text;
  int16_t self;                   // its index, for ENT()
};

static float right(const Entity &e)   { return e.x + e.w; }
static float bottom(const Entity &e)  { return e.y + e.h; }
static float middleX(const Entity &e) { return e.x + e.w / 2; }
static float middleY(const Entity &e) { return e.y + e.h / 2; }

static bool overlaps(const Entity &a, const Entity &r) {
  return r.x + r.w > a.x && r.x < a.x + a.w && r.y + r.h > a.y && r.y < a.y + a.h;
}

static float distance(const Entity &a, const Entity &b) {
  float dx = middleX(b) - middleX(a), dy = middleY(b) - middleY(a);
  return sqrtf(dx * dx + dy * dy);
}

static void entityInit(Entity &e, Kind k) {
  memset(&e, 0, sizeof(e));
  e.kind = k;
  e.maxVX = e.maxVY = 1e30f;
  e.frame = 1;
  e.animFrame = 1;
  e.moves = true;
  e.solid = true;
  e.collidable = SIDE_ALL;
  e.pathDef = -1;
}

static void loadImage(Entity &e, const Img *img, int fw = 0, int fh = 0) {
  e.img = img;
  e.fw = (uint8_t)(fw ? fw : img->w);
  e.fh = (uint8_t)(fh ? fh : img->h);
  if (e.w == 0) e.w = e.fw;
  if (e.h == 0) e.h = e.fh;
  e.origX = (int8_t)lumeRound(e.fw / 2.0f);
}

static void warp(Entity &e, float x, float y) {
  e.x = x; e.y = y;
  e.lastX = x; e.lastY = y;
}

static void at(Entity &e, const Entity &r) {   // Rect:at - centre e on r
  e.x = r.x + (r.w - e.w) / 2;
  e.y = r.y + (r.h - e.h) / 2;
}

static void centerOffset(Entity &e) {
  e.offX = floorf((e.w - e.fw) / 2);
  e.offY = floorf((e.h - e.fh) / 2);
}

static void play(Entity &e, const Anim *a, bool reset = false) {
  const Anim *last = e.anim;
  e.anim = a;
  if (a && (reset || a != last)) {
    e.animTimer = e.animPeriod > 0 ? e.animPeriod : a->period;
    e.animFrame = 1;
    e.frame = a->frames[0];
  }
}

static void updateMovement(Entity &e, float dt) {
  if (dt == 0) return;
  e.lastX = e.x; e.lastY = e.y;
  e.vx += e.ax * dt;
  e.vy += e.ay * dt;
  if (fabsf(e.vx) > e.maxVX) e.vx = e.maxVX * lumeSign(e.vx);
  if (fabsf(e.vy) > e.maxVY) e.vy = e.maxVY * lumeSign(e.vy);
  e.x += e.vx * dt;
  e.y += e.vy * dt;
  if (e.ax == 0 && e.dragX > 0) {
    float s = lumeSign(e.vx);
    e.vx -= e.dragX * dt * s;
    if ((e.vx < 0) != (s < 0)) e.vx = 0;
  }
  if (e.ay == 0 && e.dragY > 0) {
    float s = lumeSign(e.vy);
    e.vy -= e.dragY * dt * s;
    if ((e.vy < 0) != (s < 0)) e.vy = 0;
  }
}

// Returns true when a non-looping animation has just finished.
static bool updateAnimation(Entity &e, float dt) {
  const Anim *a = e.anim;
  if (!a) return false;
  e.animTimer -= dt;
  if (e.animTimer <= 0) {
    e.animFrame++;
    if (e.animFrame > a->count) {
      if (a->loop) e.animFrame = 1;
      else { e.anim = nullptr; return true; }
    }
    e.animTimer += e.animPeriod > 0 ? e.animPeriod : a->period;
    e.frame = a->frames[e.animFrame - 1];
  }
  return false;
}

// ---- moving squares: Entity:followPath / updatePathFollow
static float pathNumber(const Entity &e, int k) {   // k is a 1-based index into the flat x,y list
  const ObjDef &o = obj_defs[e.pathDef];
  int n = o.npoints;
  int pt = (k - 1) / 2, c = (k - 1) % 2;
  if (pt >= n) pt = 2 * n - 1 - pt;                 // pingpong: the points again, reversed
  return o.points[pt * 2 + c] + (c == 0 ? o.x : o.y);
}
static int pathNumbers(const Entity &e) {
  const ObjDef &o = obj_defs[e.pathDef];
  return o.npoints * 2 * (o.pingpong ? 2 : 1);
}

static void updatePathFollow(Entity &e, float dt) {
  if (e.pathTimer <= 0) {
    e.pathIdx += 2;
    if (e.pathIdx >= pathNumbers(e) - 2) e.pathIdx = 1;   // squares always loop
    float ax = pathNumber(e, e.pathIdx), ay = pathNumber(e, e.pathIdx + 1);
    float bx = pathNumber(e, e.pathIdx + 2), by = pathNumber(e, e.pathIdx + 3);
    float d = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
    float t = d / e.pathSpeed;
    tweenTo(TG_ENTITY, &e.x, t, bx, EASE_LINEAR);
    tweenTo(TG_ENTITY, &e.y, t, by, EASE_LINEAR);
    e.pathTimer = t;
  } else {
    e.pathTimer -= dt;
  }
}

// Entity:update. Returns true when a non-looping animation just finished.
static bool entityUpdate(Entity &e, float dt) {
  if (e.moves) updateMovement(e, dt);
  if (e.pathDef >= 0) updatePathFollow(e, dt);
  if (e.autoFlip && e.ax != 0) e.flip = (e.ax < 0);
  bool ended = e.anim ? updateAnimation(e, dt) : false;
  if (dt != 0) e.touching = 0;
  e.flickerTimer -= dt;
  return ended;
}

// Entity:separate - pushes two overlapping entities apart.
static void separate(Entity &s, Entity &e) {
  if (&s == &e) return;
  if (!overlaps(s, e)) return;
  bool sepX = false;
  bool lastOverlapY = s.lastY < e.lastY + e.h && s.lastY + s.h > e.lastY;
  bool lastOverlapX = s.lastX < e.lastX + e.w && s.lastX + s.w > e.lastX;
  if (lastOverlapY) {
    if (lastOverlapX) {
      float distX = middleX(s) < middleX(e) ? e.x - s.x : right(s) - right(e);
      float distY = middleY(s) < middleY(e) ? e.y - s.y : bottom(s) - bottom(e);
      sepX = distX > distY;
    } else {
      sepX = true;
    }
  }
  uint8_t ss = s.collidable, es = e.collidable;
  if (sepX) {
    if (s.lastX < e.lastX) { if (!(ss & SIDE_R) || !(es & SIDE_L)) return; }
    else                   { if (!(ss & SIDE_L) || !(es & SIDE_R)) return; }
  } else {
    if (s.lastY < e.lastY) { if (!(ss & SIDE_B) || !(es & SIDE_T)) return; }
    else                   { if (!(ss & SIDE_T) || !(es & SIDE_B)) return; }
  }
  if (s.immovable || e.immovable) {
    if (s.immovable && e.immovable) return;
    if (s.immovable) { separate(e, s); return; }
    if (sepX) {
      bool z = s.lastX < e.lastX;
      if (z) { s.x = e.x - s.w; s.touching |= SIDE_R; e.touching |= SIDE_L; }
      else   { s.x = right(e);  s.touching |= SIDE_L; e.touching |= SIDE_R; }
      if (z == (s.vx > 0)) s.vx = -s.vx * 0.0f;   // bounce is 0 for everything in this game
    } else {
      bool z = s.lastY < e.lastY;
      if (z) { s.y = e.y - s.h;  s.touching |= SIDE_B; e.touching |= SIDE_T; }
      else   { s.y = bottom(e);  s.touching |= SIDE_T; e.touching |= SIDE_B; }
      if (z == (s.vy > 0)) s.vy = -s.vy * 0.0f;
    }
    return;
  }
  // Both movable
  if (sepX) {
    bool z = s.lastX < e.lastX;
    float mid = middleX(s) < middleX(e) ? (right(s) + e.x) / 2 : (s.x + right(e)) / 2;
    if (z) { s.x = mid - s.w; e.x = mid;       s.touching |= SIDE_R; e.touching |= SIDE_L; }
    else   { s.x = mid;       e.x = mid - e.w; s.touching |= SIDE_L; e.touching |= SIDE_R; }
    if (z == (s.vx > 0)) s.vx = -s.vx * 0.0f;
    if (z == (e.vx < 0)) e.vx = -e.vx * 0.0f;
  } else {
    bool z = s.lastY < e.lastY;
    float mid = middleY(s) < middleY(e) ? (bottom(s) + e.y) / 2 : (s.y + bottom(e)) / 2;
    if (z) { s.y = mid - s.h; e.y = mid;       s.touching |= SIDE_B; e.touching |= SIDE_T; }
    else   { s.y = mid;       e.y = mid - e.h; e.touching |= SIDE_B; s.touching |= SIDE_T; }
    if (z == (s.vy > 0)) s.vy = -s.vy * 0.0f;
    if (z == (e.vy < 0)) e.vy = -e.vy * 0.0f;
  }
}

// ---------------------------------------------------------------- world

// The entity arrays are reserved once at start-up (see game_init) instead of
// being fixed-size globals: the Bluetooth board package leaves less room for
// globals, and these are the biggest thing the game keeps in memory.
#define MAX_ENTITIES 250
// The entities live in several smaller pieces of memory instead of one block of about 39 KB, so the game
// can start even when free memory is broken up (WiFi, the web server and GIFs share it)
#define POOL_CHUNK 50
#define POOL_CHUNKS ((MAX_ENTITIES + POOL_CHUNK - 1) / POOL_CHUNK)
static Entity *poolChunks[POOL_CHUNKS] = {};
static inline Entity &ENT(int i) { return poolChunks[i / POOL_CHUNK][i % POOL_CHUNK]; }
static bool *inUse = nullptr;
static uint16_t *order = nullptr;        // draw/update order, like the Lua world group
static int *collidables = nullptr;
static TextImg *texts = nullptr;         // [0] Checkpoint!  [1] PAUSED  [2] YOU WIN!  [3] Deaths: N
static int orderCount = 0;
static int playerIdx = -1;

// Adds a new entity at the end of the world (drawn last). Returns -1 if full.
static int spawn(Kind k) {
  for (int i = 0; i < MAX_ENTITIES; i++) {
    if (inUse[i]) continue;
    inUse[i] = true;
    entityInit(ENT(i), k);
    ENT(i).self = (int16_t)i;
    order[orderCount++] = (uint16_t)i;
    return i;
  }
  return -1;
}

// ---------------------------------------------------------------- game state

enum Mode : uint8_t { MODE_PLAY, MODE_END };
static Mode mode = MODE_PLAY;
static bool pendingEnd = false;          // Game.switchState(EndState()) waits for the next update
static bool paused = false, muted = false;
static float camX = 0, camY = 0;          // Game.camera position
static float elapsed = 0;
static float flashTimer = 0;              // Game.flash
static float respawnDelay = -1;           // state timer: fade out 1 s after dying
static int coins = 0, deaths = 0;         // Save.coins, Save.deaths
static int currentCheckpoint = -1;        // Checkpoint.current
static float helpAlpha = 1;               // help.png fades out after 5 s
static float pausedAlpha = 0;

// State:fadeIn / State:fadeOut overlays
struct Overlay { bool active; float alpha; };
#define MAX_OVERLAYS 4
static Overlay overlays[MAX_OVERLAYS];

static GameInput held, prevHeld;
static bool pressedJump, pressedPause, pressedMute;

static Anim animPlayerIdle, animPlayerWalk, animPlayerAirUp, animPlayerAirDown;
static Anim animCoin, animCheckpointActive, animCheckpointUnactive;
static Anim animWater, animHudCoin, animHeart, animButterfly;
static Anim animGhost, animRabbitIdle, animRabbitWalk, animRabbitAttack, animSquare;
static Anim animDust, animCollect, animCheckpointFx;

static int addOverlay(float alpha) {
  for (int i = 0; i < MAX_OVERLAYS; i++)
    if (!overlays[i].active) { overlays[i].active = true; overlays[i].alpha = alpha; return i; }
  return -1;
}

static void fadeIn(float n) {             // state.lua State:fadeIn
  int o = addOverlay(1);
  if (o < 0) return;
  int t = tweenTo(TG_GLOBAL, &overlays[o].alpha, n, 0, EASE_LINEAR);
  if (t >= 0) { tweens[t].done = DONE_KILL_OVERLAY; tweens[t].arg = o; }
}

static void fadeOut(float n, TweenDone then) {   // state.lua State:fadeOut
  int o = addOverlay(0);
  if (o < 0) return;
  int t = tweenTo(TG_GLOBAL, &overlays[o].alpha, n, 1, EASE_LINEAR);
  if (t >= 0) { tweens[t].done = then; tweens[t].arg = o; }
}

// ------------------------------------------------- tiles (rxi/tilemap.lua + playstate.lua)

// Tile 257 (water) animates between frames 257 and 258. The animation counts
// 1, 2, so the frame drawn is 256 + that.
static Entity waterTile;
static inline int tileFrame(int idx) { return idx == 257 ? 256 + waterTile.frame : idx; }
static inline bool tileSolid(int idx) { return !(idx >= 129 && idx <= 256); }
static inline bool tileDeadly(int idx) { return idx >= 257 && idx <= 384; }

static void playerKill(Entity &p);

static void killEntity(Entity &e) {
  if (e.kind == K_PLAYER) playerKill(e);
  else e.dead = true;
}

// What an entity does when it overlaps a tile: e:onOverlap(tile), then tile:onOverlap(e)
static void overlapTile(Entity &e, int idx, int tx, int ty) {
  Entity t;
  entityInit(t, K_TILE);
  t.x = t.lastX = (float)(tx * TILE_SIZE);
  t.y = t.lastY = (float)(ty * TILE_SIZE);
  t.w = t.h = TILE_SIZE;
  t.immovable = true;
  t.moves = false;
  t.solid = tileSolid(idx);

  switch (e.kind) {
    case K_PLAYER:
    case K_GHOST:
    case K_RABBIT:
    case K_SQUARE:
      if (e.solid && t.solid) separate(e, t);     // Entity:onOverlap
      break;
    case K_CHECKPOINT:                             // checkpoint.lua: rests on solid tiles
      if (t.solid) separate(e, t);
      break;
    default:
      break;
  }
  // water and spikes: push back solid things, then kill anything touching
  if (tileDeadly(idx)) {
    if (t.solid && e.solid) separate(e, t);
    killEntity(e);
  }
}

// Tilemap:onOverlap(e)
static void mapOverlap(Entity &e) {
  int sx = (int)floorf(e.x / TILE_SIZE);
  int sy = (int)floorf(e.y / TILE_SIZE);
  int ex = (int)floorf(right(e) / TILE_SIZE);
  int ey = (int)floorf(bottom(e) / TILE_SIZE);
  sx = imax(sx, 0); sy = imax(sy, 0);
  ex = imin(ex, MAP_W - 1); ey = imin(ey, MAP_H - 1);
  bool revx = e.vx < 0, revy = e.vy < 0;
  int ys = revy ? ey : sy, ye = revy ? sy : ey, ystep = revy ? -1 : 1;
  int xs = revx ? ex : sx, xe = revx ? sx : ex, xstep = revx ? -1 : 1;
  for (int y = ys; revy ? y >= ye : y <= ye; y += ystep) {
    for (int x = xs; revx ? x >= xe : x <= xe; x += xstep) {
      int idx = map_tiles[x + y * MAP_W];
      if (idx) overlapTile(e, idx, x, y);
    }
  }
}

// ---------------------------------------------------------------- effects and text

// entity.lua Entity:emitFx - a one-shot animation centred on src. Returns its index or -1.
static int emitFx(const Entity &src, const Img *img, int fw, const Anim *anim, float t) {
  int i = spawn(K_FX);
  if (i < 0) return -1;
  Entity &e = ENT(i);
  loadImage(e, img, fw);
  e.collidable = 0;
  play(e, anim);
  e.life = t;
  at(e, src);
  return i;
}

// entity.lua Entity:emitText - text that rises above src, flickers and goes.
static void emitText(const Entity &src, const TextImg *txt) {
  int i = spawn(K_TEXT);
  if (i < 0) return;
  Entity &e = ENT(i);
  e.text = txt;
  e.w = txt->w;
  e.h = txt->h;
  e.collidable = 0;
  at(e, src);
  e.y = src.y - e.h;
  e.life = 0;
  tweenTo(TG_ENTITY, &e.y, 0.4f, e.y - 3);
}

// ---------------------------------------------------------------- player (player.lua)

static void playerJump(Entity &p) {
  p.vy = -100;
  int i = emitFx(p, &img_dust1, 15, &animDust, 0.35f);
  if (i >= 0) ENT(i).y = bottom(p) - ENT(i).h;
}

static void playerLand(Entity &p) {
  int i = emitFx(p, &img_dust2, 15, &animDust, 0.35f);
  if (i >= 0) ENT(i).y = bottom(p) - ENT(i).h;
}

static void playerKill(Entity &p) {
  if (p.dead) return;
  p.dead = true;
  p.health = 0;
  flashTimer = 0.1f;                       // Game.flash()
  respawnDelay = 1;                        // then fade out and respawn
  deaths++;
}

static void playerHurt(Entity &p) {
  if (p.flickerTimer <= 0) {
    p.health -= 1;
    if (p.health <= 0) playerKill(p);
    p.flickerTimer = 1;
  }
}

static void playerUpdate(Entity &p, float dt) {
  p.wasGrounded = p.grounded;
  p.grounded = (p.touching & SIDE_B) != 0;
  const float a = 800;
  if (held.left) p.ax = -a;
  else if (held.right) p.ax = a;
  else p.ax = 0;
  if (pressedJump && p.grounded) playerJump(p);
  if (p.vy == 0) play(p, p.vx == 0 ? &animPlayerIdle : &animPlayerWalk);
  else if (p.vy < 0) play(p, &animPlayerAirUp);
  else play(p, &animPlayerAirDown);
  entityUpdate(p, dt);
  if (p.grounded && !p.wasGrounded) playerLand(p);
}

// ---------------------------------------------------------------- coins and checkpoints

static void coinCollect(Entity &c) {     // coin.lua
  if (c.dead) return;
  emitFx(c, &img_collect, 8, &animCollect, 0.3f);
  c.dead = true;
  coins++;
  if (coins == 99) {
    paused = true;
    fadeOut(0.2f, DONE_FADEOUT_END);
  }
}

static void checkpointActivate(int idx) {   // checkpoint.lua
  if (currentCheckpoint == idx) return;
  if (currentCheckpoint >= 0) play(ENT(currentCheckpoint), &animCheckpointUnactive);
  currentCheckpoint = idx;
  Entity &c = ENT(idx);
  play(c, &animCheckpointActive);
  emitFx(c, &img_checkpointfx, 13, &animCheckpointFx, 0.4f);
  emitText(c, &texts[0]);
}

// ---------------------------------------------------------------- enemies (mob/*.lua)

static void mobInit(Entity &e) {            // Mob:new
  e.autoFlip = true;
  e.active = false;
  e.maxVX = e.maxVY = 80;
  e.dragX = e.dragY = 200;
}

static void mobPlace(Entity &e, float x, float y) {   // Mob:place
  e.x = x - e.w / 2;
  e.y = y - e.h / 2;
  e.homeX = e.x;
  e.homeY = e.y;
}

static void mobReset(Entity &e) {
  if (e.kind == K_SQUARE) return;            // square.lua: reset does nothing
  e.active = false;                          // Mob:reset
  e.vx = e.vy = 0;
  warp(e, e.homeX, e.homeY);
  if (e.kind == K_GHOST) {
    float s = lumeRandom(20, 22);
    e.maxVX = e.maxVY = s;
    e.ax = e.ay = 0;
  } else if (e.kind == K_RABBIT) {
    e.maxVX = lumeRandom(33, 44);
    e.ax = 0;
  }
}

static void moveTowardsPlayerX(Entity &e, float accel) {
  const Entity &p = ENT(playerIdx);
  if (p.dead) accel = 0;
  e.ax = accel * lumeSign(middleX(p) - middleX(e));
}

static void moveTowardsPlayerY(Entity &e, float accel) {
  const Entity &p = ENT(playerIdx);
  if (p.dead) accel = 0;
  e.ay = accel * lumeSign(middleY(p) - middleY(e));
}

static void mobUpdate(Entity &e, float dt) {
  const Entity &p = ENT(playerIdx);
  // too far from the player, and the player is not near its home? go back home
  if (e.active && distance(e, p) > 64) {
    float dx = e.homeX - middleX(p), dy = e.homeY - middleY(p);
    if (sqrtf(dx * dx + dy * dy) > 64) mobReset(e);
  }
  // on screen? wake up
  if (!e.active && e.x + e.w > camX && e.x < camX + SCREEN_W &&
      e.y + e.h > camY && e.y < camY + SCREEN_H)
    e.active = true;
  bool ended = entityUpdate(e, dt);
  switch (e.kind) {
    case K_GHOST:
      if (e.active) { moveTowardsPlayerX(e, 160); moveTowardsPlayerY(e, 160); }
      break;
    case K_RABBIT:
      if (ended) e.attacking = false;        // end of the attack animation
      if (!e.attacking) play(e, e.vx != 0 ? &animRabbitWalk : &animRabbitIdle);
      if (e.active && !e.attacking) moveTowardsPlayerX(e, 100);
      break;
    case K_SQUARE:                           // turnToFacePlayer
      e.autoFlip = false;
      e.flip = middleX(p) < middleX(e);
      break;
    default:
      break;
  }
}

static void mobTouchPlayer(Entity &m, Entity &p) {   // Mob:onOverlap(player)
  if (p.flickerTimer <= 0) {                        // knockback
    float a = atan2f(middleY(p) - middleY(m), middleX(p) - middleX(m));
    p.vx = cosf(a) * 300;
    p.vy = sinf(a) * 100;
  }
  playerHurt(p);
  if (m.solid && p.solid) separate(m, p);
  if (m.kind == K_RABBIT) {                         // rabbit.lua
    play(m, &animRabbitAttack);
    m.attacking = true;
    m.ax = 0;
  }
}

// ---------------------------------------------------------------- objects (playstate.lua)

static void loadObjects() {
  for (int i = 0; i < OBJ_COUNT; i++) {
    const ObjDef &o = obj_defs[i];
    switch (o.type) {
      case OBJ_PLAYER: {
        Entity &p = ENT(playerIdx);
        p.x = o.x - p.w / 2;
        p.y = o.y - p.h / 2;
        break;
      }
      case OBJ_COIN: {
        int k = spawn(K_COIN);
        if (k < 0) break;
        Entity &e = ENT(k);
        loadImage(e, &img_coin, 8);
        play(e, &animCoin);
        e.solid = false;
        e.x = o.x; e.y = o.y;
        break;
      }
      case OBJ_CHECKPOINT: {
        int k = spawn(K_CHECKPOINT);
        if (k < 0) break;
        Entity &e = ENT(k);
        loadImage(e, &img_checkpoint, 14);
        play(e, &animCheckpointUnactive);
        e.ay = 300;
        e.solid = false;
        e.x = o.x - e.w / 2;
        e.y = o.y - e.h / 2;
        break;
      }
      case OBJ_BUTTERFLY: {
        int k = spawn(K_BUTTERFLY);
        if (k < 0) break;
        Entity &e = ENT(k);
        loadImage(e, &img_butterfly, 8);
        e.animPeriod = 1.0f / lumeRandom(10, 12);
        play(e, &animButterfly);
        e.maxVX = e.maxVY = 40;
        e.dragX = e.dragY = 100;
        e.solid = false;
        e.oscRate = lumeRandom(1, 2);
        e.oscMod = lumeRandom(0.6f, 1.1f);
        warp(e, o.x - e.w / 2, o.y - e.h / 2);
        break;
      }
      case OBJ_GHOST: {
        int k = spawn(K_GHOST);
        if (k < 0) break;
        Entity &e = ENT(k);
        mobInit(e);
        loadImage(e, &img_ghost, 9);
        play(e, &animGhost);
        e.solid = false;
        mobReset(e);
        mobPlace(e, o.x, o.y);
        break;
      }
      case OBJ_RABBIT: {
        int k = spawn(K_RABBIT);
        if (k < 0) break;
        Entity &e = ENT(k);
        mobInit(e);
        loadImage(e, &img_rabbit, 18);
        e.ay = 140;
        e.w = 8;
        centerOffset(e);
        e.h = e.h - 5;
        e.offY = -5;
        mobReset(e);
        mobPlace(e, o.x, o.y);
        break;
      }
      default:
        break;   // squares are added after the map, below
    }
  }
}

static void spawnSquares() {   // playstate.lua: squares are added on top of the map
  for (int i = 0; i < OBJ_COUNT; i++) {
    const ObjDef &o = obj_defs[i];
    if (o.type != OBJ_SQUARE || o.npoints == 0) continue;
    int k = spawn(K_SQUARE);
    if (k < 0) return;
    Entity &e = ENT(k);
    mobInit(e);
    loadImage(e, &img_square, 10);
    play(e, &animSquare);
    e.w = 8;
    centerOffset(e);
    e.pathDef = (int16_t)i;
    e.pathIdx = -1;
    e.pathTimer = 0;
    e.pathSpeed = o.speed;
    warp(e, pathNumber(e, 1), pathNumber(e, 2));
    if (o.npoints == 1) e.pathDef = -1;
  }
}

// ---------------------------------------------------------------- camera (camera.lua)

struct CameraState {
  float x, y, w, h;
  float xoffset, yoffset;
  int lastFlip;          // -1 = not set yet
  bool wasLookingDown;
  int ytween;
} cam;

static void cameraUpdate() {
  Entity &e = ENT(playerIdx);
  if (cam.lastFlip != (int)e.flip) {
    cam.lastFlip = (int)e.flip;
    tweenTo(TG_GLOBAL, &cam.xoffset, 0.8f, (e.flip ? -1 : 1) * 15.0f);
  }
  cam.x = floorf(middleX(e)) - cam.w / 2 + cam.xoffset;
  const float yoff = 36;
  if (e.grounded && !e.wasGrounded) cam.ytween = tweenTo(TG_GLOBAL, &cam.y, 0.4f, e.y - yoff);
  if (cam.y < e.y - yoff) {
    tweenStop(cam.ytween, &cam.y);
    cam.y = e.y - yoff;
  }
  e.wasGrounded = e.grounded;
  if (held.down != cam.wasLookingDown) tweenTo(TG_GLOBAL, &cam.yoffset, 0.5f, held.down ? 24.0f : 0.0f);
  // set the real camera, clamped to the map
  camX = floorf(cam.x);
  camY = floorf(cam.y + cam.yoffset);
  const float mapW = MAP_W * TILE_SIZE, mapH = MAP_H * TILE_SIZE;
  if (camX < 0) camX = 0;
  if (camX + SCREEN_W > mapW) camX = mapW - SCREEN_W;
  if (camY < 0) camY = 0;
  if (camY + SCREEN_H > mapH) camY = mapH - SCREEN_H;
  cam.wasLookingDown = held.down;
}

static void cameraWarpToPlayer() {         // Camera:warpTo
  Entity &p = ENT(playerIdx);
  cam.x = p.x + (p.w - cam.w) / 2;
  cam.y = p.y + (p.h - cam.h) / 2;
  cameraUpdate();
}

// ---------------------------------------------------------------- HUD (hud.lua)

static Entity hudCoin, hudHeart;
static float heartTimer = 0;

// ---------------------------------------------------------------- respawn and state changes

static void respawnPlayer() {             // playstate.lua PlayState:respawnPlayer
  for (int i = 0; i < orderCount; i++) {
    Entity &e = ENT(order[i]);
    if (e.kind == K_GHOST || e.kind == K_RABBIT || e.kind == K_SQUARE) mobReset(e);
  }
  Entity &p = ENT(playerIdx);
  p.dead = false;
  p.health = 3;
  p.vx = p.vy = 0;
  warp(p, 40, 40);
  bool inWorld = false;
  for (int i = 0; i < orderCount; i++) if (order[i] == playerIdx) inWorld = true;
  if (!inWorld && orderCount < MAX_ENTITIES) {   // world:add(player, 1) - back at the front
    memmove(order + 1, order, sizeof(uint16_t) * orderCount);
    order[0] = (uint16_t)playerIdx;
    orderCount++;
  }
  if (currentCheckpoint >= 0) {
    const Entity &c = ENT(currentCheckpoint);
    at(p, c);
    p.y = bottom(c) - p.h;
  }
  cameraWarpToPlayer();
}

static void startEndState() {             // endstate.lua EndState:create
  mode = MODE_END;
  paused = false;
  camX = camY = 0;
  for (int i = 0; i < MAX_TWEENS; i++)     // the play state's entities are gone
    if (tweens[i].group == TG_ENTITY) tweens[i].active = false;
  char line[24];
  snprintf(line, sizeof(line), "Deaths: %d", deaths);
  renderText(texts[2], font_big, "YOU WIN!");
  renderText(texts[3], font_big, line);
  fadeIn(0.5f);
}

static void onTweenDone(TweenDone d, int arg) {
  switch (d) {
    case DONE_KILL_OVERLAY:
      overlays[arg].active = false;
      break;
    case DONE_FADEOUT_RESPAWN:
      overlays[arg].active = false;
      respawnPlayer();
      fadeIn(0.5f);
      break;
    case DONE_FADEOUT_END:
      overlays[arg].active = false;
      pendingEnd = true;
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------- init

void game_free() {
  for (Entity *&chunk : poolChunks) { free(chunk); chunk = nullptr; }
  free(inUse); inUse = nullptr;
  free(order); order = nullptr;
  free(collidables); collidables = nullptr;
  free(texts); texts = nullptr;
}

bool game_init(uint32_t seed) {
  if (!poolChunks[0]) {
    bool ok = true;
    for (Entity *&chunk : poolChunks) ok = ok && (chunk = (Entity *)malloc(sizeof(Entity) * POOL_CHUNK)) != nullptr;
    inUse = (bool *)malloc(sizeof(bool) * MAX_ENTITIES);
    order = (uint16_t *)malloc(sizeof(uint16_t) * MAX_ENTITIES);
    collidables = (int *)malloc(sizeof(int) * MAX_ENTITIES);
    texts = (TextImg *)malloc(sizeof(TextImg) * 4);
    if (!ok || !inUse || !order || !collidables || !texts) {
      game_free();
      return false;
    }
  }
  rngState = seed ? seed : 0x12345678u;
  memset(tweens, 0, sizeof(tweens));
  memset(inUse, 0, sizeof(bool) * MAX_ENTITIES);
  memset(overlays, 0, sizeof(overlays));
  memset(&held, 0, sizeof(held));
  memset(&prevHeld, 0, sizeof(prevHeld));
  orderCount = 0;
  mode = MODE_PLAY;
  pendingEnd = paused = muted = false;
  elapsed = 0;
  flashTimer = 0;
  respawnDelay = -1;
  coins = deaths = 0;
  currentCheckpoint = -1;
  pausedAlpha = 0;

  animPlayerIdle    = makeAnim({1, 2, 3, 4}, 6);
  animPlayerWalk    = makeAnim({5, 6, 7, 8}, 10);
  animPlayerAirUp   = makeAnim({9}, 10);
  animPlayerAirDown = makeAnim({10}, 10);
  animCoin          = makeAnim({1, 2, 3, 2}, 8);
  animCheckpointActive   = makeAnim({1, 2, 3, 4}, 8);
  animCheckpointUnactive = makeAnim({5, 6}, 2);
  animWater         = makeAnim({1, 2}, 2);       // drawn as tiles 257 and 258
  animHudCoin       = makeAnim({1, 2, 3, 2}, 8);
  animHeart         = makeAnim({1, 2, 3, 4, 5, 6, 1}, 18, false);
  animButterfly     = makeAnim({1, 2, 3, 4, 5}, 11);   // speed set per butterfly
  animGhost         = makeAnim({1, 2}, 3);
  animRabbitIdle    = makeAnim({1, 2, 3, 4}, 8);
  animRabbitWalk    = makeAnim({5, 6, 7, 8}, 10);
  animRabbitAttack  = makeAnim({9, 10, 11, 12, 13, 14}, 18, false);
  animSquare        = makeAnim({1, 2, 1, 2, 1, 2, 3, 4, 3, 4, 3, 4}, 12);
  animDust          = makeAnim({1, 2, 3, 4, 5, 6, 7, 8}, 8 / 0.35f, false);
  animCollect       = makeAnim({1, 2, 3, 4, 5}, 5 / 0.3f, false);
  animCheckpointFx  = makeAnim({1, 2, 3, 4, 5, 6, 7, 8, 9}, 9 / 0.4f, false);

  renderText(texts[0], font_small, "Checkpoint!");
  renderText(texts[1], font_small, "PAUSED");

  // Player first: the Lua world draws it before the map
  playerIdx = spawn(K_PLAYER);
  Entity &p = ENT(playerIdx);
  loadImage(p, &img_player, 13);
  p.autoFlip = true;
  p.w -= 3;
  p.h -= 3;
  centerOffset(p);
  p.offY = -3;
  warp(p, 20, 200);
  p.maxVX = 70;
  p.ay = 250;
  p.dragX = 500;
  p.health = 3;

  loadObjects();

  int m = spawn(K_MAP);                 // the map draws on top of everything above
  if (m >= 0) {
    ENT(m).solid = false;
    ENT(m).x = 0; ENT(m).y = 0;
    ENT(m).w = MAP_W * TILE_SIZE; ENT(m).h = MAP_H * TILE_SIZE;
  }
  spawnSquares();

  entityInit(waterTile, K_TILE);
  play(waterTile, &animWater);

  // camera: follow, clamp, warpTo(player)
  memset(&cam, 0, sizeof(cam));
  cam.w = SCREEN_W; cam.h = SCREEN_H;
  cam.lastFlip = -1;
  cam.ytween = -1;
  cameraWarpToPlayer();

  // HUD
  entityInit(hudCoin, K_FX);
  loadImage(hudCoin, &img_hudcoin, 7);
  play(hudCoin, &animHudCoin);
  entityInit(hudHeart, K_FX);
  loadImage(hudHeart, &img_hudheart, 7);
  heartTimer = 0;

  // help image fades after 5 s; black fade-in over 0.5 s
  helpAlpha = 1;
  tweenTo(TG_ENTITY, &helpAlpha, 0.5f, 0.0f, EASE_QUADOUT, 5.0f);
  fadeIn(0.5f);
  return true;
}

// ---------------------------------------------------------------- update

static void onOverlapPair(Entity &a, Entity &b) {   // a:onOverlap(b)
  if (a.kind == K_MAP) { mapOverlap(b); return; }
  if (b.kind == K_MAP) return;               // e:onOverlap(map) does nothing
  switch (a.kind) {
    case K_COIN:
      if (b.kind == K_PLAYER) coinCollect(a);
      break;
    case K_CHECKPOINT:
      if (b.kind == K_PLAYER) checkpointActivate(a.self);
      break;
    case K_GHOST:
    case K_RABBIT:
    case K_SQUARE:
      if (b.kind == K_PLAYER) mobTouchPlayer(a, b);
      else if (a.solid && b.solid) separate(a, b);
      break;
    default:
      if (a.solid && b.solid) separate(a, b);   // Entity:onOverlap
      break;
  }
}

static void worldCollide() {   // rxi/group.lua Group:collide
  int n = 0;
  for (int i = 0; i < orderCount; i++) {
    Entity &e = ENT(order[i]);
    if (e.collidable) collidables[n++] = order[i];
  }
  for (int i = 1; i < n; i++) {               // sort by x (insertion sort, mostly sorted)
    int v = collidables[i];
    float vx = ENT(v).x;
    int j = i - 1;
    while (j >= 0 && ENT(collidables[j]).x > vx) { collidables[j + 1] = collidables[j]; j--; }
    collidables[j + 1] = v;
  }
  for (int i = 0; i < n; i++) {
    Entity &a = ENT(collidables[i]);
    for (int j = i + 1; j < n; j++) {
      Entity &b = ENT(collidables[j]);
      if (a.x + a.w < b.x) break;
      if (a.y < b.y + b.h && a.y + a.h > b.y) {
        onOverlapPair(a, b);
        onOverlapPair(b, a);
      }
    }
  }
}

static void worldUpdate(float dt) {
  for (int i = 0; i < orderCount; i++) {
    Entity &e = ENT(order[i]);
    switch (e.kind) {
      case K_PLAYER:
        playerUpdate(e, dt);
        break;
      case K_BUTTERFLY:
        entityUpdate(e, dt);
        if (!e.homeSet) { e.homeX = e.x; e.homeY = e.y; e.homeSet = true; }
        e.x = e.homeX + cosf(elapsed * e.oscRate) * 8;
        e.y = e.homeY + sinf(elapsed * e.oscRate * e.oscMod) * 8;
        break;
      case K_GHOST:
      case K_RABBIT:
      case K_SQUARE:
        mobUpdate(e, dt);
        break;
      case K_MAP:
        updateAnimation(waterTile, dt);
        break;
      case K_FX:
        entityUpdate(e, dt);
        e.life -= dt;
        if (e.life <= 0) e.dead = true;
        break;
      case K_TEXT: {
        entityUpdate(e, dt);
        float before = e.life;                // rise 0.4 s, wait 0.2 s, flicker 0.2 s, gone
        e.life += dt;
        if (before < 0.6f && e.life >= 0.6f) e.flickerTimer = 10;
        if (e.life >= 0.8f) e.dead = true;
        break;
      }
      default:
        entityUpdate(e, dt);
        break;
    }
  }
  // purge dead members, keeping the order of the rest
  int w = 0;
  for (int i = 0; i < orderCount; i++) {
    int idx = order[i];
    Entity &e = ENT(idx);
    if (!e.dead) { order[w++] = (uint16_t)idx; continue; }
    if (idx == playerIdx) continue;          // the player leaves the world but keeps its slot
    if (idx == currentCheckpoint) currentCheckpoint = -1;
    tweensForget(&e, &e + 1);
    inUse[idx] = false;
  }
  orderCount = w;
  worldCollide();
}

static void playUpdate(float dt) {
  if (!paused) {
    if (respawnDelay > 0) {                  // the state's timer
      respawnDelay -= dt;
      if (respawnDelay <= 0) fadeOut(0.5f, DONE_FADEOUT_RESPAWN);
    }
    tweensUpdate(TG_ENTITY, dt);
    worldUpdate(dt);
    cameraUpdate();
    updateAnimation(hudCoin, dt);
    heartTimer += dt;
    if (heartTimer >= 3) { heartTimer -= 3; play(hudHeart, &animHeart, true); }
    updateAnimation(hudHeart, dt);
  }
  // hotkeys work even while paused
  if (pressedMute) muted = !muted;           // nothing to mute until sound is added
  if (pressedPause) {
    paused = !paused;
    pausedAlpha = paused ? 1.0f : 0.0f;
  }
}

void game_update(float dt, const GameInput &in) {
  prevHeld = held;
  held = in;
  pressedJump  = (held.jump || held.up) && !(prevHeld.jump || prevHeld.up);
  pressedPause = held.pause && !prevHeld.pause;
  pressedMute  = held.mute && !prevHeld.mute;

  tweensUpdate(TG_GLOBAL, dt);           // main.lua: flux.update(dt) uses the raw dt
  if (pendingEnd) { pendingEnd = false; startEndState(); }
  if (dt > 1.0f / 30) dt = 1.0f / 30;    // rxi/game.lua: Game.minfps = 30
  elapsed += dt;
  if (flashTimer > 0) flashTimer -= dt;

  if (mode == MODE_PLAY) playUpdate(dt);
  else camX += 75 * dt;                  // endstate.lua: the hills scroll by
}

// ---------------------------------------------------------------- draw

static int screenX(const Entity &e) { return (int)floorf(e.x - lumeRound(camX)); }
static int screenY(const Entity &e) { return (int)floorf(e.y - lumeRound(camY)); }

static void drawEntity(const Entity &e) {
  if (e.flickerTimer > 0 && fmodf(e.flickerTimer, 0.06f) < 0.03f) return;
  if (e.kind == K_TEXT) { drawText(*e.text, screenX(e), screenY(e), 1); return; }
  if (!e.img) return;
  int x = screenX(e) + (int)e.offX;
  if (e.flip) x += 2 * e.origX - e.fw;   // juno mirrors round the sprite's origin
  blit(e.img, e.fw, e.fh, e.frame, x, screenY(e) + (int)e.offY, e.flip, 1);
}

static void drawMap() {   // Tilemap:draw - only tiles under the camera
  int sx = imax((int)floorf(camX / TILE_SIZE), 0);
  int sy = imax((int)floorf(camY / TILE_SIZE), 0);
  int ex = imin((int)floorf((camX + SCREEN_W) / TILE_SIZE), MAP_W - 1);
  int ey = imin((int)floorf((camY + SCREEN_H) / TILE_SIZE), MAP_H - 1);
  for (int ty = sy; ty <= ey; ty++) {
    for (int tx = sx; tx <= ex; tx++) {
      int idx = map_tiles[tx + ty * MAP_W];
      if (!idx) continue;
      blit(&img_tiles, TILE_SIZE, TILE_SIZE, tileFrame(idx),
           tx * TILE_SIZE - (int)camX, ty * TILE_SIZE - (int)camY, false, 1);
    }
  }
}

static void drawBackdrop(const Img *img, float sfx) {   // rxi/backdrop.lua
  int x = (int)floorf(0 - lumeRound(camX * sfx));
  int w = img->w;
  x = ((x % w) + w) % w - w;
  for (int i = x; i <= SCREEN_W; i += w) blit(img, img->w, img->h, 1, i, 0, false, 1);
}

static void drawBackground() {   // background.lua, on Game.bgcolor #639bff
  uint16_t bg = rgb(0x63, 0x9b, 0xff);
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) fb[i] = bg;
  drawBackdrop(&img_backdrop1, 0.0f);   // sky
  drawBackdrop(&img_backdrop2, 0.3f);   // hills
  drawBackdrop(&img_backdrop3, 0.5f);
  drawBackdrop(&img_backdrop4, 0.7f);
  drawBackdrop(&img_backdrop5, 0.5f);   // clouds
}

void game_draw(uint16_t *target) {
  fb = target;
  drawBackground();

  if (mode == MODE_PLAY) {
    for (int i = 0; i < orderCount; i++) {   // the world, in order (the map is one member)
      const Entity &e = ENT(order[i]);
      if (e.kind == K_MAP) drawMap();
      else drawEntity(e);
    }
    // hud.lua
    blit(&img_hudcoin, 7, 7, hudCoin.frame, 1, 1, false, 1);
    int shown = coins > 99 ? 99 : coins;
    blit(&img_numbers, 5, 7, shown / 10 + 1, 9, 1, false, 1);
    blit(&img_numbers, 5, 7, shown % 10 + 1, 13, 1, false, 1);
    const Entity &p = ENT(playerIdx);
    for (int i = 1; i <= p.health; i++)
      blit(&img_hudheart, 7, 7, hudHeart.frame, SCREEN_W - (7 + 1) * i, 1, false, 1);
    // PAUSED, then the help buttons
    const TextImg &pt = texts[1];
    drawText(pt, (int)floorf(SCREEN_W / 2.0f - pt.w / 2.0f), (int)floorf(SCREEN_H / 2.0f - pt.h / 2.0f),
             pausedAlpha);
    blit(&img_help, 64, 64, 1, 0, 0, false, helpAlpha);
  } else {
    for (int i = 0; i < 2; i++) {           // "YOU WIN!" and "Deaths: N"
      const TextImg &t = texts[2 + i];
      drawText(t, (int)floorf(SCREEN_W / 2.0f - t.w / 2.0f), (i + 1) * 8 + 6, 1);
    }
  }

  for (int i = 0; i < MAX_OVERLAYS; i++)
    if (overlays[i].active) fillScreen(0, overlays[i].alpha);
  if (flashTimer > 0) fillScreen(COLOR_WHITE, 1);
}

// ---------------------------------------------------------------- save and load
// The whole game state, written out so the game can continue later, even after a restart. A save only
// fits the firmware that wrote it: the caller makes sure of that (the ESP32 checks the firmware's ID).

struct SaveHeader {
  uint32_t magic, version;
  uint32_t entitySize, maxEntities, chunks, maxTweens, textSize;
  uintptr_t fingerprint[3];          // where some fixed things are: they move if the firmware changes
  uintptr_t chunkBase[POOL_CHUNKS];  // where the memory was when saved, to move pointers into it
  uintptr_t textsBase;
};
static const uint32_t SAVE_MAGIC = 0x39395347;   // "GS99"

// Every variable that the game changes while it runs (the anims are rebuilt the same by game_init)
#define GAME_STATE(X) X(rngState) X(tweens) X(tweenPass) X(orderCount) X(playerIdx) X(mode) X(pendingEnd) \
  X(paused) X(muted) X(camX) X(camY) X(elapsed) X(flashTimer) X(respawnDelay) X(coins) X(deaths) \
  X(currentCheckpoint) X(helpAlpha) X(pausedAlpha) X(overlays) X(held) X(prevHeld) X(pressedJump) \
  X(pressedPause) X(pressedMute) X(waterTile) X(hudCoin) X(hudHeart) X(heartTimer) X(cam)

static void makeHeader(SaveHeader &h) {
  memset(&h, 0, sizeof(h));
  h.magic = SAVE_MAGIC;
  h.version = 1;
  h.entitySize = sizeof(Entity);
  h.maxEntities = MAX_ENTITIES;
  h.chunks = POOL_CHUNKS;
  h.maxTweens = MAX_TWEENS;
  h.textSize = sizeof(TextImg);
  h.fingerprint[0] = (uintptr_t)&img_player;
  h.fingerprint[1] = (uintptr_t)&animPlayerIdle;
  h.fingerprint[2] = (uintptr_t)&cam;
  for (int c = 0; c < POOL_CHUNKS; c++) h.chunkBase[c] = (uintptr_t)poolChunks[c];
  h.textsBase = (uintptr_t)texts;
}

bool game_save(GameWrite write, void *ctx) {
  if (!poolChunks[0]) return false;
  SaveHeader h;
  makeHeader(h);
  bool ok = write(&h, sizeof(h), ctx);
  for (Entity *chunk : poolChunks) ok = ok && write(chunk, sizeof(Entity) * POOL_CHUNK, ctx);
  ok = ok && write(inUse, sizeof(bool) * MAX_ENTITIES, ctx) && write(order, sizeof(uint16_t) * MAX_ENTITIES, ctx) &&
       write(texts, sizeof(TextImg) * 4, ctx);
#define SAVE_ONE(v) ok = ok && write(&v, sizeof(v), ctx);
  GAME_STATE(SAVE_ONE)
#undef SAVE_ONE
  return ok;
}

static bool countBytes(const void *, size_t size, void *ctx) {
  *(size_t *)ctx += size;
  return true;
}

size_t game_save_size() {
  size_t bytes = 0;
  return game_save(countBytes, &bytes) ? bytes : 0;
}

// A pointer from the saved game into memory that now lives somewhere else
template <typename T> static void moveSaved(T *&p, const SaveHeader &h) {
  uintptr_t v = (uintptr_t)p;
  for (int c = 0; c < POOL_CHUNKS; c++)
    if (v >= h.chunkBase[c] && v < h.chunkBase[c] + sizeof(Entity) * POOL_CHUNK) {
      p = (T *)((char *)poolChunks[c] + (v - h.chunkBase[c]));
      return;
    }
  if (v >= h.textsBase && v < h.textsBase + sizeof(TextImg) * 4) p = (T *)((char *)texts + (v - h.textsBase));
}

bool game_load(GameRead read, void *ctx) {
  if (!poolChunks[0]) return false;
  SaveHeader h, now;
  makeHeader(now);
  if (!read(&h, sizeof(h), ctx)) return false;
  if (h.magic != now.magic || h.version != now.version || h.entitySize != now.entitySize ||
      h.maxEntities != now.maxEntities || h.chunks != now.chunks || h.maxTweens != now.maxTweens ||
      h.textSize != now.textSize || memcmp(h.fingerprint, now.fingerprint, sizeof(h.fingerprint)) != 0)
    return false;
  bool ok = true;
  for (Entity *chunk : poolChunks) ok = ok && read(chunk, sizeof(Entity) * POOL_CHUNK, ctx);
  ok = ok && read(inUse, sizeof(bool) * MAX_ENTITIES, ctx) && read(order, sizeof(uint16_t) * MAX_ENTITIES, ctx) &&
       read(texts, sizeof(TextImg) * 4, ctx);
#define LOAD_ONE(v) ok = ok && read(&v, sizeof(v), ctx);
  GAME_STATE(LOAD_ONE)
#undef LOAD_ONE
  if (!ok) return false;   // half loaded: the caller starts a new game

  for (Tween &t : tweens) moveSaved(t.target, h);
  for (int i = 0; i < MAX_ENTITIES; i++) moveSaved(ENT(i).text, h);
  for (Entity *e : {&waterTile, &hudCoin, &hudHeart}) moveSaved(e->text, h);
  return true;
}

int game_entity_count() { return orderCount; }
int game_coins() { return coins; }
int game_deaths() { return deaths; }

#ifdef GAME_PC_TEST
// Hooks used only by the PC test program, never on the ESP32.
void game_test_teleport(float x, float y) {
  Entity &p = ENT(playerIdx);
  warp(p, x, y);
  p.vx = p.vy = 0;
  cameraWarpToPlayer();
}
void game_test_set_coins(int n) { coins = n; }
void game_test_player(float *x, float *y, int *health, bool *dead) {
  const Entity &p = ENT(playerIdx);
  *x = p.x; *y = p.y; *health = p.health; *dead = p.dead;
}
int game_test_mode() { return (int)mode; }
#endif
