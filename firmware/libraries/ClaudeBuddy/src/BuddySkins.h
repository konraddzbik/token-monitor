/**
 * Skins for Claude Buddy: scenery + palette + character renderer.
 * All characters are original designs made for this project.
 *
 *   0 Bits   - clay-orange helper robots on a night building site
 *   1 Blobs  - jelly blobs in a pastel candy meadow
 *   2 Spuds  - mustached potato dudes at sunset
 *   3 Boos   - friendly little ghosts under a purple moon
 */
#pragma once
#include <Arduino.h>

namespace buddy {

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline uint16_t blend565(uint16_t a, uint16_t b, int t, int n) {  // t/n of the way a->b
  int r1 = (a >> 11) & 31, g1 = (a >> 5) & 63, b1 = a & 31;
  int r2 = (b >> 11) & 31, g2 = (b >> 5) & 63, b2 = b & 31;
  return (uint16_t)(((r1 + (r2 - r1) * t / n) << 11) | ((g1 + (g2 - g1) * t / n) << 5) | (b1 + (b2 - b1) * t / n));
}

namespace col {
static const uint16_t BG = rgb(10, 10, 14), ORANGE = rgb(217, 119, 87), ORANGE_D = rgb(160, 80, 56),
                      ORANGE_L = rgb(240, 170, 140), VISOR = rgb(30, 26, 36), EYE = rgb(120, 240, 255),
                      TEXT = rgb(240, 236, 228), DIM = rgb(140, 136, 150), GREEN = rgb(80, 220, 120),
                      AMBER = rgb(255, 184, 40), RED = rgb(255, 70, 70), BLUE = rgb(90, 160, 255),
                      BLUE_D = rgb(40, 80, 150), CRATE = rgb(196, 146, 84), CRATE_D = rgb(130, 90, 46),
                      ROCK = rgb(120, 120, 134), GREY = rgb(110, 110, 120), WHITE = rgb(255, 255, 255),
                      BLACK = rgb(0, 0, 0), INK = rgb(28, 22, 30), PINK = rgb(255, 130, 170),
                      SWEAT = rgb(140, 210, 255);
}

enum SkinId : uint8_t { SKIN_BITS, SKIN_BLOBS, SKIN_SPUDS, SKIN_BOOS, SKIN_COUNT };

struct Theme {
  const char* name;
  uint16_t sky1, sky2, ground, ground2, header, panel, panelLine;
};

static const Theme THEMES[SKIN_COUNT] = {
    {"Bits", rgb(16, 18, 40), rgb(52, 30, 62), rgb(70, 48, 36), rgb(96, 66, 46), rgb(10, 10, 14), rgb(22, 22, 30),
     rgb(40, 40, 52)},
    {"Blobs", rgb(140, 205, 255), rgb(255, 196, 222), rgb(110, 196, 120), rgb(80, 160, 96), rgb(56, 34, 84),
     rgb(44, 28, 66), rgb(90, 60, 120)},
    {"Spuds", rgb(255, 160, 70), rgb(120, 44, 96), rgb(66, 44, 30), rgb(92, 62, 40), rgb(36, 18, 28),
     rgb(30, 16, 26), rgb(70, 36, 52)},
    {"Boos", rgb(18, 10, 40), rgb(64, 22, 86), rgb(32, 26, 48), rgb(54, 44, 76), rgb(14, 8, 24), rgb(24, 14, 36),
     rgb(54, 34, 76)},
};

/** Everything a character renderer needs for one frame. */
struct CharCtx {
  int x, gy;     // feet centre on the ground line
  char st;       // 'w' working, 'a' needs you, 'i' idle
  int task;      // 0..2: which working animation
  float ph;      // animation phase
  int dir;       // facing: -1 / 1
  bool walking;
  int idx;       // which session (for per-character colors/hats)
  int top;       // don't draw above this y (header)
  bool small;
};

static inline uint16_t stateColor(char st) { return st == 'w' ? col::GREEN : st == 'a' ? col::AMBER : col::GREY; }

// ---------------------------------------------------------------- helpers
template <class C>
void smile(C& c, int x, int y, int w, uint16_t color) {
  c.drawLine(x - w, y, x - w / 2, y + 2, color);
  c.drawLine(x - w / 2, y + 2, x + w / 2, y + 2, color);
  c.drawLine(x + w / 2, y + 2, x + w, y, color);
}

template <class C>
void googly(C& c, int x, int y, int r, int px, int py, bool closed) {
  if (closed) {
    c.drawLine(x - r, y, x + r, y, col::INK);
    return;
  }
  c.fillCircle(x, y, r, col::WHITE);
  c.drawCircle(x, y, r, col::INK);
  c.fillCircle(x + px, y + py, max(1, r / 2), col::INK);
}

template <class C>
void bubble(C& c, int x, int y, const char* text, uint16_t bg, uint16_t fg, int top) {
  c.setTextFont(1);
  int w = c.textWidth(text) + 8;
  y = max(top + 1, y);
  c.fillRoundRect(x, y, w, 13, 4, bg);
  c.fillTriangle(x + w - 6, y + 12, x + w - 2, y + 12, x + w, y + 17, bg);
  c.setTextColor(fg);
  c.drawString(text, x + 4, y + 3);
}

template <class C>
void sweatDrop(C& c, int x, int y, float ph) {
  float t = fmodf(ph * 0.8f, 1.0f);
  int dy = y + (int)(t * 10);
  c.fillCircle(x, dy, 2, col::SWEAT);
  c.fillTriangle(x - 2, dy, x + 2, dy, x, dy - 4, col::SWEAT);
}

template <class C>
void zzz(C& c, int x, int y, float ph, int top, uint16_t color) {
  c.setTextFont(1);
  c.setTextColor(color);
  for (int k = 0; k < 3; k++) {
    float t = fmodf(ph * 0.5f + k * 0.33f, 1.0f);
    int zy = y - (int)(t * 22);
    if (zy > top) c.drawString(k == 1 ? "Z" : "z", x + (int)(t * 10), zy);
  }
}

template <class C>
void musicNote(C& c, int x, int y, uint16_t color) {
  c.fillCircle(x, y, 2, color);
  c.drawFastVLine(x + 2, y - 7, 7, color);
  c.drawLine(x + 2, y - 7, x + 5, y - 5, color);
}

// ---------------------------------------------------------------- scenery
template <class C>
void drawScenery(C& c, uint8_t skin, int W, int top, int groundY, int footY, uint32_t frame) {
  const Theme& t = THEMES[skin];
  int h = groundY - top;
  for (int y = 0; y < h; y++) c.drawFastHLine(0, top + y, W, blend565(t.sky1, t.sky2, y, h));

  switch (skin) {
    case SKIN_BITS:
      for (int i = 0; i < W / 12; i++) {
        uint32_t hs = i * 2654435761u;
        int sx = hs % W, sy = top + 3 + (hs >> 12) % max(1, h - 30);
        c.drawPixel(sx, sy, ((frame / 8 + i) % 7) == 0 ? col::TEXT : col::DIM);
      }
      break;
    case SKIN_BLOBS: {  // drifting puffy clouds
      for (int i = 0; i < 3; i++) {
        int span = W + 60;
        int cx = (int)((i * span / 3) + frame * (0.15f + 0.07f * i)) % span - 30;
        int cy = top + 10 + i * 9;
        c.fillCircle(cx, cy, 6, col::WHITE);
        c.fillCircle(cx + 8, cy - 3, 8, col::WHITE);
        c.fillCircle(cx + 17, cy, 6, col::WHITE);
        c.fillRect(cx, cy, 17, 6, col::WHITE);
      }
      break;
    }
    case SKIN_SPUDS: {  // big setting sun + flapping birds
      c.fillCircle(W * 7 / 10, groundY, h * 2 / 5, rgb(255, 222, 120));
      for (int i = 0; i < 3; i++) {
        int bx = (int)(frame * 0.6f + i * 70) % (W + 40) - 20, by = top + 12 + i * 7;
        int wing = ((frame / 6 + i) & 1) ? 2 : -1;
        c.drawLine(bx - 4, by - wing, bx, by, col::INK);
        c.drawLine(bx, by, bx + 4, by - wing, col::INK);
      }
      break;
    }
    case SKIN_BOOS: {  // moon + fireflies
      int mx = W - 28, my = top + 16;
      c.fillCircle(mx, my, 10, rgb(250, 240, 200));
      c.fillCircle(mx - 3, my - 2, 2, rgb(220, 210, 170));
      c.fillCircle(mx + 4, my + 3, 1, rgb(220, 210, 170));
      for (int i = 0; i < 7; i++) {
        float a = frame * 0.03f + i * 1.3f;
        int fx = (i * 47 + (int)(sinf(a) * 14)) % W, fy = top + 14 + (i * 23) % max(1, h - 20) + (int)(cosf(a * 1.3f) * 6);
        bool on = ((frame / 10 + i * 3) % 5) != 0;
        if (on) c.fillCircle(fx, fy, 1, rgb(200, 255, 120));
      }
      break;
    }
  }

  c.fillRect(0, groundY, W, footY - groundY, t.ground);
  c.drawFastHLine(0, groundY, W, t.ground2);
  switch (skin) {
    case SKIN_BLOBS:  // little flowers
      for (int x = 7; x < W; x += 23) {
        c.drawPixel(x, groundY + 3, (x / 23) & 1 ? col::PINK : col::AMBER);
        c.drawPixel(x + 11, groundY + 9, col::WHITE);
      }
      break;
    case SKIN_SPUDS:  // furrows
      for (int x = (frame / 3) % 12; x < W; x += 12) c.drawFastHLine(x, groundY + 6, 6, t.ground2);
      break;
    case SKIN_BOOS:  // tiny tombstones at the edges
      c.fillRoundRect(3, groundY - 9, 9, 10, 3, rgb(90, 84, 110));
      c.fillRoundRect(W - 12, groundY - 8, 8, 9, 3, rgb(90, 84, 110));
      break;
    default:
      for (int x = (frame / 2) % 16; x < W; x += 16) c.drawPixel(x, groundY + 4, t.ground2);
  }
}

// ---------------------------------------------------------------- Bits (robots)
template <class C>
void drawBitChar(C& c, const CharCtx& k) {
  using namespace col;
  const int x = k.x, gy = k.gy, dir = k.dir;
  const float ph = k.ph;
  const char st = k.st;
  bool sleeping = st == 'i';
  int bob = 0;
  if (st == 'w' && k.walking) bob = ((int)(ph * 2) & 1);
  if (st == 'a') bob = -(int)(fabsf(sinf(ph * 1.6f)) * (k.small ? 6 : 9));
  if (sleeping) bob = 4;
  int cy = gy - 16 + bob;

  if (sleeping) {
    c.fillRoundRect(x - 9, gy - 3, 7, 3, 1, ORANGE_D);
    c.fillRoundRect(x + 2, gy - 3, 7, 3, 1, ORANGE_D);
  } else {
    int sw = k.walking ? (int)(sinf(ph * 3.0f) * 3) : 0;
    c.fillRect(x - 5 + sw, cy + 8, 3, gy - cy - 8, ORANGE_D);
    c.fillRect(x + 2 - sw, cy + 8, 3, gy - cy - 8, ORANGE_D);
    c.fillRect(x - 6 + sw, gy - 2, 5, 2, VISOR);
    c.fillRect(x + 1 - sw, gy - 2, 5, 2, VISOR);
  }
  int ax = x + (int)(sinf(ph * 1.3f) * 2), ay = cy - 17;
  c.drawLine(x, cy - 10, ax, ay, ORANGE_D);
  uint16_t tip = stateColor(st);
  if (st == 'a' && ((millis() / 200) & 1)) tip = RED;
  c.fillCircle(ax, ay, 2, tip);
  c.fillCircle(x, cy, 11, ORANGE);
  c.drawCircle(x, cy, 11, ORANGE_D);
  c.fillCircle(x - 5, cy - 5, 2, ORANGE_L);
  int vx = x - 7 + dir, vy = cy - 5;
  c.fillRoundRect(vx, vy, 14, 8, 3, VISOR);
  bool blink = (((millis() / 100) + (int)(ph * 10)) % 37) == 0;
  if (sleeping || blink) {
    c.drawFastHLine(vx + 3, vy + 4, 3, EYE);
    c.drawFastHLine(vx + 8, vy + 4, 3, EYE);
  } else {
    c.fillRect(vx + 3 + dir, vy + 2, 2, 4, EYE);
    c.fillRect(vx + 9 + dir, vy + 2, 2, 4, EYE);
  }
  if (st == 'a') c.drawCircle(x + dir, cy + 6, 1, VISOR);
  else c.drawFastHLine(x - 2 + dir, cy + 6, 4, ORANGE_D);

  if (sleeping) {
    zzz(c, x + 10, cy - 14, ph, k.top, DIM);
  } else if (st == 'a') {
    int wy = cy - 6 + (int)(sinf(ph * 6) * 3);
    c.drawLine(x + 10, cy, x + 16, wy - 6, ORANGE_D);
    c.drawLine(x - 10, cy, x - 15, cy + 5, ORANGE_D);
    int bx = x - 22, by = max(k.top + 1, cy - 40);
    c.fillRoundRect(bx, by, 14, 16, 4, AMBER);
    c.fillTriangle(bx + 9, by + 15, bx + 14, by + 15, bx + 15, by + 20, AMBER);
    c.fillRect(bx + 6, by + 3, 2, 7, VISOR);
    c.fillRect(bx + 6, by + 12, 2, 2, VISOR);
  } else if (k.task == 0) {
    c.drawLine(x - 9, cy - 3, x - 7, cy - 15, ORANGE_D);
    c.drawLine(x + 9, cy - 3, x + 7, cy - 15, ORANGE_D);
    int by = cy - 26;
    c.fillRect(x - 9, by, 18, 12, CRATE);
    c.drawRect(x - 9, by, 18, 12, CRATE_D);
    c.drawLine(x - 9, by, x + 8, by + 11, CRATE_D);
    c.drawLine(x + 8, by, x - 9, by + 11, CRATE_D);
  } else if (k.task == 1) {
    int rx = x + dir * 20;
    c.fillEllipse(rx, gy - 5, 8, 6, ROCK);
    c.drawFastHLine(rx - 5, gy - 8, 4, TEXT);
    float swing = (sinf(ph * 5) + 1) / 2;
    float ang = -1.9f + swing * 1.9f;
    int hx = x + dir * 9, hy = cy;
    int ex = hx + dir * (int)(cosf(ang) * 13), ey = hy + (int)(sinf(ang) * 13);
    c.drawLine(hx, hy, ex, ey, CRATE_D);
    c.fillRect(ex - 3, ey - 3, 6, 5, GREY);
    if (swing > 0.92f)
      for (int s = 0; s < 4; s++) c.drawPixel(rx + random(-8, 8), gy - 12 - random(0, 8), (s & 1) ? AMBER : TEXT);
    c.drawLine(x - dir * 9, cy, x - dir * 13, cy + 6, ORANGE_D);
  } else {
    int cx0 = x + dir * 15;
    c.drawLine(x + dir * 8, cy, cx0, cy + 2, ORANGE_D);
    c.drawLine(x + dir * 8, cy + 3, cx0, cy + 2, ORANGE_D);
    int left = dir > 0 ? cx0 : cx0 - 22;
    c.fillRect(left, gy - 16, 22, 10, BLUE);
    c.drawRect(left, gy - 16, 22, 10, BLUE_D);
    c.fillRect(left + 3, gy - 21, 6, 5, CRATE);
    c.fillRect(left + 11, gy - 19, 7, 3, ROCK);
    float wr = ph * 4;
    for (int s = 0; s < 2; s++) {
      int wx = left + 5 + s * 12;
      c.fillCircle(wx, gy - 3, 3, VISOR);
      c.drawPixel(wx + (int)(cosf(wr) * 2), gy - 3 + (int)(sinf(wr) * 2), GREY);
    }
  }
}

// ---------------------------------------------------------------- Blobs (jelly)
template <class C>
void drawBlobChar(C& c, const CharCtx& k) {
  using namespace col;
  static const uint16_t bodies[4] = {rgb(110, 230, 190), rgb(255, 140, 190), rgb(180, 150, 255), rgb(255, 200, 90)};
  uint16_t body = bodies[k.idx & 3];
  uint16_t dark = blend565(body, INK, 2, 5), light = blend565(body, WHITE, 3, 5);
  const float ph = k.ph;
  int x = k.x, gy = k.gy;
  bool blink = (((millis() / 100) + (int)(ph * 10)) % 41) == 0;

  if (k.st == 'i') {  // melted puddle with a snot bubble
    c.fillEllipse(x, gy - 4, 16, 5, body);
    c.fillEllipse(x - 5, gy - 6, 4, 1, light);
    c.drawLine(x - 6, gy - 5, x - 3, gy - 5, INK);
    c.drawLine(x + 3, gy - 5, x + 6, gy - 5, INK);
    int r = 2 + (int)((sinf(ph * 1.2f) + 1) * 2.5f);
    c.drawCircle(x + 10, gy - 7 - r, r, SWEAT);
    c.drawPixel(x + 10 - r / 2, gy - 8 - r, WHITE);
    zzz(c, x + 14, gy - 16, ph, k.top, DIM);
    return;
  }

  int lift = 0, rx = 12, ry = 11, jx = 0;
  if (k.st == 'a') {
    jx = (int)(sinf(ph * 18) * 2);  // nervous wobble
    rx = 12 + (int)(sinf(ph * 9) * 1.5f);
    ry = 11 - (int)(sinf(ph * 9) * 1.5f);
  } else if (k.task == 1) {  // trampoline: big stretchy bounces
    float b = fabsf(sinf(ph * 2.2f));
    lift = 4 + (int)(b * (k.small ? 12 : 18));
    if (b > 0.5f) { rx = 10; ry = 13; }
  } else {
    float b = fabsf(sinf(ph * 3));
    lift = (int)(b * 5);
    if (lift == 0) { rx = 15; ry = 8; }  // squash on landing
  }
  x += jx;

  if (k.st == 'w' && k.task == 1) {  // trampoline under the blob
    c.drawLine(x - 14, gy - 1, x - 11, gy - 6, GREY);
    c.drawLine(x + 14, gy - 1, x + 11, gy - 6, GREY);
    int sag = lift < 6 ? 2 : 0;
    c.drawLine(x - 12, gy - 6, x, gy - 6 + sag, BLUE_D);
    c.drawLine(x, gy - 6 + sag, x + 12, gy - 6, BLUE_D);
  }
  int base = (k.st == 'w' && k.task == 1) ? gy - 6 : gy;
  int cy = base - ry - lift;
  c.fillEllipse(x, cy, rx, ry, body);
  if (lift == 0) c.fillEllipse(x, base - 1, rx + 2, 2, body);  // gooey foot
  c.fillEllipse(x - rx / 2, cy - ry / 2, 3, 2, light);
  c.fillCircle(x + rx / 2 + 1, cy - ry / 3, 1, WHITE);
  int pd = k.dir;
  googly(c, x - 4, cy - 2, 3, pd, 0, blink);
  googly(c, x + 4, cy - 2, 3, pd, 0, blink);
  // little leaf on top, its tip shows the state
  c.drawLine(x, cy - ry, x + 2, cy - ry - 4, dark);
  c.fillEllipse(x + 4, cy - ry - 5, 3, 2, stateColor(k.st));

  if (k.st == 'a') {
    c.fillEllipse(x, cy + 5, 2, 3, INK);  // shocked mouth
    sweatDrop(c, x + rx + 2, cy - ry, ph);
    bubble(c, x - 26, cy - ry - 22, "?!", AMBER, INK, k.top);
    return;
  }
  smile(c, x, cy + 3, 3, INK);
  if (k.task == 0) {  // juggling
    static const uint16_t balls[3] = {rgb(255, 90, 90), rgb(90, 160, 255), rgb(255, 220, 80)};
    for (int j = 0; j < 3; j++) {
      float a = ph * 3 + j * 2.094f;
      int bx = x + (int)(cosf(a) * 11), by = cy - ry - 6 - (int)(fabsf(sinf(a)) * 10);
      if (by > k.top + 2) c.fillCircle(bx, by, 2, balls[j]);
    }
  } else if (k.task == 2) {  // typing on a tiny laptop
    int lx = x + k.dir * 13 - 7;
    c.fillRect(lx, gy - 3, 14, 3, GREY);
    c.fillRect(lx + 1, gy - 12, 12, 9, rgb(40, 44, 60));
    for (int l = 0; l < 3; l++) {
      int w = 2 + (int)((sinf(ph * 4 + l * 2) + 1) * 4);
      c.drawFastHLine(lx + 3, gy - 10 + l * 2, w, l == 1 ? GREEN : SWEAT);
    }
    int tap = ((int)(ph * 8)) & 1;
    c.fillCircle(x + k.dir * 7, gy - 4 - tap, 2, body);
  }
}

// ---------------------------------------------------------------- Spuds (potato dudes)
template <class C>
void spudHat(C& c, int idx, int x, int topY, float ph) {
  using namespace col;
  switch (idx & 3) {
    case 0:  // hard hat
      c.fillEllipse(x, topY + 2, 9, 5, AMBER);
      c.fillRect(x - 11, topY + 3, 22, 2, AMBER);
      c.drawFastHLine(x - 1, topY - 2, 3, WHITE);
      break;
    case 1:  // chef hat
      c.fillRect(x - 6, topY - 3, 12, 6, WHITE);
      c.fillCircle(x - 4, topY - 5, 4, WHITE);
      c.fillCircle(x + 4, topY - 5, 4, WHITE);
      c.fillCircle(x, topY - 7, 4, WHITE);
      break;
    case 2:  // backwards cap
      c.fillEllipse(x, topY + 2, 9, 4, RED);
      c.fillRect(x - 13, topY + 3, 6, 2, RED);
      break;
    default: {  // party hat with bouncing pompom
      c.fillTriangle(x - 6, topY + 3, x + 6, topY + 3, x + 1, topY - 11, BLUE);
      c.drawLine(x - 3, topY - 1, x + 4, topY - 3, PINK);
      c.fillCircle(x + 1, topY - 12 - (int)(fabsf(sinf(ph * 4)) * 2), 2, AMBER);
    }
  }
}

template <class C>
void drawSpudChar(C& c, const CharCtx& k) {
  using namespace col;
  const uint16_t SKIN = rgb(196, 150, 96), SKIN_D = rgb(140, 100, 60), STACHE = rgb(70, 40, 24);
  const float ph = k.ph;
  int x = k.x, gy = k.gy, dir = k.dir;
  bool blink = (((millis() / 100) + (int)(ph * 10)) % 43) == 0;

  if (k.st == 'i') {  // lying down, mustache flutters with each snore
    c.fillEllipse(x, gy - 7, 15, 7, SKIN);
    c.drawEllipse(x, gy - 7, 15, 7, SKIN_D);
    c.drawPixel(x + 6, gy - 4, SKIN_D);
    c.drawPixel(x - 8, gy - 9, SKIN_D);
    c.drawLine(x - 9, gy - 10, x - 6, gy - 10, INK);
    c.drawLine(x - 3, gy - 10, x, gy - 10, INK);
    int fl = (int)((sinf(ph * 2) + 1) * 1.5f);
    c.fillEllipse(x - 7, gy - 6 - fl, 3, 1, STACHE);
    c.fillEllipse(x - 2, gy - 6 - fl, 3, 1, STACHE);
    c.fillRect(x + 12, gy - 4, 6, 2, INK);  // feet sticking out
    zzz(c, x - 12, gy - 16, ph, k.top, DIM);
    return;
  }

  int hop = 0, jx = 0;
  bool armsUp = false;
  if (k.st == 'a') {
    jx = (int)(sinf(ph * 3) * 10);  // running around in a panic
    hop = (int)(fabsf(sinf(ph * 12)) * 3);
    dir = cosf(ph * 3) > 0 ? 1 : -1;
  } else if (k.task == 2) {  // disco
    hop = (int)(fabsf(sinf(ph * 4)) * 4);
  } else if (k.task == 0) {
    armsUp = sinf(ph * 2.5f) > 0;
  }
  x += jx;

  if (k.st == 'w' && k.task == 1) {  // hamster wheel behind
    int wr = k.small ? 17 : 20, wcx = x, wcy = gy - wr;
    c.drawCircle(wcx, wcy, wr, GREY);
    c.drawCircle(wcx, wcy, wr - 1, GREY);
    for (int s = 0; s < 6; s++) {
      float a = -ph * 3 + s * 1.047f;
      c.drawLine(wcx, wcy, wcx + (int)(cosf(a) * wr), wcy + (int)(sinf(a) * wr), rgb(90, 90, 100));
    }
    c.fillRect(wcx - 2, gy - 3, 4, 3, GREY);
  }

  int cy = gy - 19 - hop;
  bool fastLegs = k.st == 'a' || (k.st == 'w' && k.task == 1);
  int ls = (int)(sinf(ph * (fastLegs ? 14 : 3)) * 3);
  if (k.st == 'w' && k.task == 2) ls = (int)(sinf(ph * 4) * 4);
  c.drawLine(x - 4, cy + 11, x - 4 + ls, gy - 2 - hop, INK);
  c.drawLine(x + 4, cy + 11, x + 4 - ls, gy - 2 - hop, INK);
  c.fillRect(x - 6 + ls, gy - 2 - hop, 4, 2, INK);
  c.fillRect(x + 2 - ls, gy - 2 - hop, 4, 2, INK);

  c.fillEllipse(x, cy, 10, 13, SKIN);
  c.drawEllipse(x, cy, 10, 13, SKIN_D);
  c.drawPixel(x - 6, cy + 6, SKIN_D);
  c.drawPixel(x + 5, cy + 8, SKIN_D);
  c.drawPixel(x + 6, cy - 7, SKIN_D);

  bool straining = k.st == 'w' && k.task == 0 && armsUp;
  if (straining) {
    c.fillCircle(x - 6, cy + 1, 2, PINK);
    c.fillCircle(x + 6, cy + 1, 2, PINK);
  }
  int jig = (int)(sinf(ph * 7) * 1.2f);
  googly(c, x - 4, cy - 4, 4, dir + jig, k.st == 'a' ? -1 : 0, blink);
  googly(c, x + 4, cy - 4, 4, dir - jig, k.st == 'a' ? -1 : 0, blink);
  int wig = (int)(sinf(ph * 5) * 1);
  c.fillEllipse(x - 3, cy + 3 + wig, 3, 1, STACHE);
  c.fillEllipse(x + 3, cy + 3 - wig, 3, 1, STACHE);
  if (k.st == 'a') c.fillEllipse(x, cy + 7, 2, 2, INK);
  else c.drawFastHLine(x - 1, cy + 7, 3, INK);
  spudHat(c, k.idx, x, cy - 15, ph);
  c.fillCircle(x + 7, cy - 12, 2, stateColor(k.st));  // status badge on the hat

  if (k.st == 'a') {
    float fl = sinf(ph * 14);
    c.drawLine(x - 9, cy, x - 14, cy - 10 + (int)(fl * 4), INK);
    c.drawLine(x + 9, cy, x + 14, cy - 10 - (int)(fl * 4), INK);
    sweatDrop(c, x - 12, cy - 12, ph);
    sweatDrop(c, x + 12, cy - 10, ph + 0.5f);
    bubble(c, x - 30, cy - 34, "!!", RED, WHITE, k.top);
  } else if (k.task == 0) {  // dumbbell press
    int by = armsUp ? cy - 22 : cy - 8;
    c.drawLine(x - 9, cy, x - 10, by, INK);
    c.drawLine(x + 9, cy, x + 10, by, INK);
    c.drawFastHLine(x - 15, by, 30, GREY);
    c.fillRect(x - 17, by - 3, 4, 7, INK);
    c.fillRect(x + 13, by - 3, 4, 7, INK);
  } else if (k.task == 1) {
    c.drawLine(x - 9, cy + 1, x - 13, cy + 6 + ls, INK);
    c.drawLine(x + 9, cy + 1, x + 13, cy + 6 - ls, INK);
  } else {  // disco: arms alternate + floating notes
    bool left = sinf(ph * 2) > 0;
    c.drawLine(x - 9, cy, x - 14, left ? cy - 12 : cy + 6, INK);
    c.drawLine(x + 9, cy, x + 14, left ? cy + 6 : cy - 12, INK);
    for (int n = 0; n < 2; n++) {
      float t = fmodf(ph * 0.4f + n * 0.5f, 1.0f);
      int ny = cy - 14 - (int)(t * 20);
      if (ny > k.top + 8) musicNote(c, x + 14 + n * 6 + (int)(sinf(t * 6) * 3), ny, n ? PINK : SWEAT);
    }
  }
}

// ---------------------------------------------------------------- Boos (ghosts)
template <class C>
void drawBooChar(C& c, const CharCtx& k) {
  using namespace col;
  const float ph = k.ph;
  const uint16_t bgSky = THEMES[SKIN_BOOS].sky2;
  uint16_t body = rgb(236, 240, 255);
  if (k.st == 'i') body = blend565(body, bgSky, 2, 5);  // half transparent when napping
  uint16_t shade = blend565(body, rgb(150, 140, 200), 1, 2);
  int x = k.x, gy = k.gy;
  int fl = (int)((sinf(ph * 2) + 1) * 3);
  int stretch = 0, jx = 0;
  if (k.st == 'a') {
    stretch = 4 + (int)(fabsf(sinf(ph * 3)) * 3);
    jx = (int)(sinf(ph * 15) * 2);
  }
  x += jx;
  int cy = gy - 22 - fl - stretch;
  int bodyH = 11 + stretch;

  c.fillEllipse(x, gy - 1, 7 - fl / 2, 2, blend565(THEMES[SKIN_BOOS].ground, INK, 1, 2));  // shadow
  c.fillCircle(x, cy, 10, body);
  c.fillRect(x - 10, cy, 21, bodyH, body);
  for (int j = 0; j < 4; j++) {  // wavy tail
    int wy = cy + bodyH + (((int)(ph * 4) + j) & 1);
    c.fillCircle(x - 8 + j * 5 + 1, wy, 3, body);
  }
  c.drawFastVLine(x + 9, cy + 2, bodyH - 2, shade);
  bool blink = (((millis() / 100) + (int)(ph * 10)) % 39) == 0;
  if (k.st == 'i' || blink) {
    c.drawLine(x - 6, cy - 1, x - 2, cy - 1, INK);
    c.drawLine(x + 2, cy - 1, x + 6, cy - 1, INK);
  } else {
    c.fillEllipse(x - 4 + k.dir, cy - 1, 2, 3, INK);
    c.fillEllipse(x + 4 + k.dir, cy - 1, 2, 3, INK);
    c.drawPixel(x - 5 + k.dir, cy - 3, WHITE);
    c.drawPixel(x + 3 + k.dir, cy - 3, WHITE);
  }
  c.fillEllipse(x - 7, cy + 3, 2, 1, PINK);
  c.fillEllipse(x + 7, cy + 3, 2, 1, PINK);
  c.fillCircle(x, cy - 10, 2, stateColor(k.st));  // glowing crown dot

  if (k.st == 'i') {
    c.fillTriangle(x - 8, cy - 6, x + 6, cy - 9, x + 12, cy - 18, BLUE_D);  // nightcap
    c.fillCircle(x + 12, cy - 18, 2, WHITE);
    zzz(c, x + 12, cy - 10, ph, k.top, DIM);
    return;
  }
  if (k.st == 'a') {
    c.fillEllipse(x, cy + 6, 3, 3, INK);
    c.drawLine(x - 10, cy + 4, x - 16, cy - 4 + (int)(sinf(ph * 10) * 3), body);
    c.drawLine(x + 10, cy + 4, x + 16, cy - 4 - (int)(sinf(ph * 10) * 3), body);
    bubble(c, x - 36, cy - 30, "BOO?", AMBER, INK, k.top);
    return;
  }
  smile(c, x, cy + 4, 2, INK);
  if (k.task == 0) {  // lantern
    int lx = x + k.dir * 15, ly = cy + 6 + (int)(sinf(ph * 2.5f) * 2);
    c.drawLine(x + k.dir * 10, cy + 4, lx, ly - 4, body);
    bool flick = ((millis() / 90) % 5) != 0;
    if (flick) c.drawCircle(lx, ly + 3, 8, rgb(110, 80, 40));
    c.fillRect(lx - 3, ly - 2, 7, 9, flick ? rgb(255, 210, 90) : rgb(230, 170, 60));
    c.drawRect(lx - 3, ly - 2, 7, 9, INK);
  } else if (k.task == 1) {  // typing, code floats up
    c.fillRect(x - 10, gy - 6, 20, 4, rgb(80, 80, 100));
    static const char* glyphs[] = {"{", "}", "<", "/>", ";", "=>"};
    c.setTextFont(1);
    for (int n = 0; n < 3; n++) {
      float t = fmodf(ph * 0.35f + n * 0.33f, 1.0f);
      int gyy = cy - 6 - (int)(t * 26);
      if (gyy > k.top + 2) {
        c.setTextColor(blend565(GREEN, bgSky, (int)(t * 10), 10));
        c.drawString(glyphs[(n + (int)(ph * 0.35f)) % 6], x + 12 + n * 4, gyy);
      }
    }
  } else {  // stirring a cauldron
    int kx = x + k.dir * 17;
    c.fillEllipse(kx, gy - 6, 9, 6, INK);
    c.fillEllipse(kx, gy - 11, 9, 2, rgb(120, 230, 110));
    float a = ph * 3;
    c.drawLine(kx + (int)(cosf(a) * 4), gy - 11, kx + (int)(cosf(a) * 7), gy - 21, CRATE);
    for (int n = 0; n < 3; n++) {
      float t = fmodf(ph * 0.5f + n * 0.33f, 1.0f);
      c.drawCircle(kx - 4 + n * 4, gy - 13 - (int)(t * 14), 1 + (int)(t * 2), rgb(150, 255, 140));
    }
  }
}

template <class C>
void drawCharacter(C& c, uint8_t skin, const CharCtx& k) {
  switch (skin) {
    case SKIN_BLOBS: drawBlobChar(c, k); break;
    case SKIN_SPUDS: drawSpudChar(c, k); break;
    case SKIN_BOOS: drawBooChar(c, k); break;
    default: drawBitChar(c, k);
  }
}

}  // namespace buddy
