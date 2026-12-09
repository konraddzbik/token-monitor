/**
 * Claude Buddy - desk display for Claude Code sessions.
 * Target: Seeed XIAO ESP32-S3 Plus + XIAO 1.47" IPS touch display
 *         (JD9853A 172x320, AXS5106L touch). Library: Seeed_GFX2.
 *
 * Receives a line protocol from host/bridge.py over USB serial (see bridge.py)
 * and renders:
 *   - header: Claude service status + clock
 *   - scene:  one little helper-bot ("Bit") per session. Working bits carry
 *             crates, hammer rocks or push carts; a bit whose session needs you
 *             jumps with a "!" bubble; idle bits nap.
 *   - footer: session counts + latest message ticker.
 * Tap the screen: session list. USR1 (D19): brightness. USR2 (D15): screen on/off.
 */
#include <Seeed_GFX.h>
#include "board/boards/XIAO_LCD_Board.h"
#include "driver/tft/Driver_JD9853A.h"
#include "panel/Panel_TFT.h"
#include "touch/Touch_AXS5106L.h"

#define FW_VERSION "1.0"

static constexpr int8_t LCD_RST_PIN = 13;
static constexpr int8_t LCD_BL_PIN = 12;
static constexpr int BTN_A = D19;
static constexpr int BTN_B = D15;

Seeed_GFX display;
Seeed_Sprite fb;
Touch_AXS5106L touch(-1, D7, Wire, 172, 320);
bool touchOk = false;

static int W = 320, H = 172;
static constexpr int HDR_H = 22;
static constexpr int GROUND_Y = 104;
static constexpr int FOOT_Y = 118;

// ---------- palette ----------
static uint16_t C(uint8_t r, uint8_t g, uint8_t b) { return display.color565(r, g, b); }
uint16_t COL_BG, COL_SKY1, COL_SKY2, COL_GROUND, COL_GROUND2, COL_ORANGE, COL_ORANGE_D, COL_ORANGE_L,
    COL_VISOR, COL_EYE, COL_TEXT, COL_DIM, COL_GREEN, COL_AMBER, COL_RED, COL_BLUE, COL_CRATE, COL_CRATE_D,
    COL_ROCK, COL_PANEL, COL_GREY;

void initPalette() {
  COL_BG = C(10, 10, 14);
  COL_SKY1 = C(16, 18, 40);
  COL_SKY2 = C(52, 30, 62);
  COL_GROUND = C(70, 48, 36);
  COL_GROUND2 = C(96, 66, 46);
  COL_ORANGE = C(217, 119, 87);   // warm clay orange
  COL_ORANGE_D = C(160, 80, 56);
  COL_ORANGE_L = C(240, 170, 140);
  COL_VISOR = C(30, 26, 36);
  COL_EYE = C(120, 240, 255);
  COL_TEXT = C(240, 236, 228);
  COL_DIM = C(140, 136, 150);
  COL_GREEN = C(80, 220, 120);
  COL_AMBER = C(255, 184, 40);
  COL_RED = C(255, 70, 70);
  COL_BLUE = C(90, 160, 255);
  COL_CRATE = C(196, 146, 84);
  COL_CRATE_D = C(130, 90, 46);
  COL_ROCK = C(120, 120, 134);
  COL_PANEL = C(22, 22, 30);
  COL_GREY = C(110, 110, 120);
}

// ---------- state from host ----------
struct Sess {
  char st;          // 'w' working, 'a' needs attention, 'i' idle
  char proj[20];
  char det[50];
};
Sess sess[6], staging[6];
int nSess = 0, nStaging = 0;
int cWork = 0, cWait = 0, cIdle = 0;
char clockStr[6] = "--:--";
char apiInd[14] = "unknown";
char apiDesc[64] = "waiting for bridge";
uint32_t lastRx = 0;
bool everRx = false;

struct Msg {
  char lvl;
  char text[96];
  uint32_t at;
};
Msg msg = {'i', "", 0};
uint32_t flashUntil = 0, confettiUntil = 0;

// ---------- bots ----------
struct Bot {
  float x, home, range;
  int dir;
  int task;       // 0 carry, 1 hammer, 2 cart
  char st;
  float phase;
};
Bot bots[6];
int nBots = 0;
char botSig[6 * 24] = "";

struct Particle {
  float x, y, vx, vy;
  uint16_t c;
  bool on;
};
Particle parts[40];

// ---------- ui state ----------
enum View { VIEW_SCENE, VIEW_LIST };
View view = VIEW_SCENE;
uint32_t viewSince = 0;
uint8_t brightLevels[] = {255, 190, 120, 50};
int brightIdx = 0;
bool screenOn = true;
uint32_t frameNo = 0;

void setBacklight(uint8_t v) { ledcWrite(LCD_BL_PIN, v); }

// ---------- protocol ----------
static void copyField(char* dst, size_t n, const char* src, const char** next) {
  size_t i = 0;
  while (*src && *src != '|') {
    if (i + 1 < n) dst[i++] = *src;
    src++;
  }
  dst[i] = 0;
  if (next) *next = (*src == '|') ? src + 1 : src;
}

void rebuildBotsIfNeeded() {
  char sig[sizeof(botSig)] = "";
  for (int i = 0; i < nSess; i++) {
    char part[24];
    snprintf(part, sizeof part, "%c%.18s;", sess[i].st, sess[i].proj);
    strlcat(sig, part, sizeof sig);
  }
  if (strcmp(sig, botSig) == 0) return;
  strlcpy(botSig, sig, sizeof botSig);
  int n = nSess > 0 ? nSess : 1;
  float slot = (float)W / n;
  for (int i = 0; i < n; i++) {
    Bot& b = bots[i];
    float home = slot * i + slot / 2;
    bool fresh = (i >= nBots);
    b.home = home;
    b.range = max(0.0f, slot / 2 - 18);
    b.st = nSess > 0 ? sess[i].st : 'i';
    b.task = i % 3;
    if (fresh || fabsf(b.x - home) > b.range + 1) b.x = home;
    if (fresh) {
      b.dir = (i & 1) ? -1 : 1;
      b.phase = i * 1.7f;
    }
  }
  nBots = n;
}

void handleLine(char* line) {
  if (!line[0]) return;
  lastRx = millis();
  everRx = true;
  char t = line[0];
  const char* p = line[1] == ' ' ? line + 2 : line + 1;
  switch (t) {
    case 'T':
      strlcpy(clockStr, p, sizeof clockStr);
      break;
    case 'C':
      sscanf(p, "%d %d %d", &cWork, &cWait, &cIdle);
      break;
    case 'R':
      nStaging = 0;
      break;
    case 'S':
      if (nStaging < 6) {
        Sess& s = staging[nStaging++];
        s.st = p[0];
        const char* q = p[1] == '|' ? p + 2 : p + 1;
        copyField(s.proj, sizeof s.proj, q, &q);
        copyField(s.det, sizeof s.det, q, nullptr);
      }
      break;
    case 'E':
      memcpy(sess, staging, sizeof(Sess) * nStaging);
      nSess = nStaging;
      rebuildBotsIfNeeded();
      break;
    case 'A': {
      const char* q;
      copyField(apiInd, sizeof apiInd, p, &q);
      copyField(apiDesc, sizeof apiDesc, q, nullptr);
      break;
    }
    case 'M': {
      msg.lvl = p[0];
      const char* q = p[1] == '|' ? p + 2 : p + 1;
      copyField(msg.text, sizeof msg.text, q, nullptr);
      msg.at = millis();
      if (msg.lvl == 'd') {
        confettiUntil = millis() + 2500;
        for (int i = 0; i < 40; i++) {
          parts[i] = {(float)random(20, W - 20), (float)(HDR_H + random(0, 20)), (random(-100, 100)) / 60.0f,
                      (random(-120, -20)) / 60.0f,
                      (uint16_t)(i % 4 == 0 ? COL_ORANGE : i % 4 == 1 ? COL_GREEN : i % 4 == 2 ? COL_BLUE : COL_AMBER),
                      true};
        }
      }
      if (msg.lvl == 'a' || msg.lvl == 's') {
        flashUntil = millis() + 4000;
        if (!screenOn) {  // important: wake the screen
          screenOn = true;
          setBacklight(brightLevels[brightIdx]);
        }
      }
      break;
    }
    case 'P':  // ping from host, nothing to do
      break;
  }
}

void pollSerial() {
  static char buf[192];
  static size_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      buf[len] = 0;
      if (len) handleLine(buf);
      len = 0;
    } else if (len + 1 < sizeof buf) {
      buf[len++] = c;
    }
  }
}

// ---------- drawing helpers ----------
void drawSparkle(int cx, int cy, int r, float rot, uint16_t col) {
  for (int i = 0; i < 8; i++) {
    float a = rot + i * PI / 4;
    float len = (i & 1) ? r * 0.62f : r;
    int x1 = cx + cosf(a) * len, y1 = cy + sinf(a) * len;
    fb.drawLine(cx, cy, x1, y1, col);
    fb.drawLine(cx + 1, cy, x1 + 1, y1, col);
  }
  fb.fillCircle(cx, cy, 2, col);
}

uint16_t stateColor(char st) { return st == 'w' ? COL_GREEN : st == 'a' ? COL_AMBER : COL_GREY; }

const char* apiLabel(uint16_t* col) {
  if (!strcmp(apiInd, "none")) { *col = COL_GREEN; return "API OK"; }
  if (!strcmp(apiInd, "minor")) { *col = COL_AMBER; return "DEGRADED"; }
  if (!strcmp(apiInd, "major")) { *col = COL_RED; return "OUTAGE"; }
  if (!strcmp(apiInd, "critical")) { *col = COL_RED; return "MAJOR OUT"; }
  if (!strcmp(apiInd, "maintenance")) { *col = COL_BLUE; return "MAINT"; }
  *col = COL_GREY;
  return "STATUS ?";
}

void drawHeader(bool online) {
  bool flash = millis() < flashUntil && ((millis() / 250) & 1);
  fb.fillRect(0, 0, W, HDR_H, flash ? COL_AMBER : COL_BG);
  int working = online ? cWork : 0;
  drawSparkle(11, 11, 7, working ? frameNo * 0.08f : 0, COL_ORANGE);
  fb.setTextFont(2);
  fb.setTextColor(flash ? COL_BG : COL_TEXT);
  fb.drawString("Claude Buddy", 23, 3);
  uint16_t col;
  const char* lbl = apiLabel(&col);
  fb.setTextFont(1);
  int tw = fb.textWidth(lbl) + 14;
  int px = W - 42 - tw;
  fb.fillRoundRect(px, 4, tw, 14, 7, flash ? COL_BG : COL_PANEL);
  fb.fillCircle(px + 7, 11, 3, col);
  fb.setTextColor(col);
  fb.drawString(lbl, px + 12, 7);
  fb.setTextFont(2);
  fb.setTextColor(flash ? COL_BG : (online ? COL_TEXT : COL_DIM));
  fb.drawRightString(online ? clockStr : "--:--", W - 4, 3, 2);
}

void drawSky() {
  fb.fillRectVGradient(0, HDR_H, W, GROUND_Y - HDR_H, COL_SKY1, COL_SKY2);
  // deterministic twinkling stars
  for (int i = 0; i < 26; i++) {
    uint32_t h = i * 2654435761u;
    int sx = h % W, sy = HDR_H + 3 + (h >> 12) % (GROUND_Y - HDR_H - 30);
    bool tw = ((frameNo / 8 + i) % 7) == 0;
    fb.drawPixel(sx, sy, tw ? COL_TEXT : COL_DIM);
  }
  fb.fillRect(0, GROUND_Y, W, FOOT_Y - GROUND_Y, COL_GROUND);
  fb.drawFastHLine(0, GROUND_Y, W, COL_GROUND2);
  for (int x = (frameNo / 2) % 16; x < W; x += 16) fb.drawPixel(x, GROUND_Y + 4, COL_GROUND2);
}

// One little helper-bot. (x, gy) = feet centre on the ground line.
void drawBit(int x, int gy, char st, int task, float ph, int dir, bool walking) {
  bool sleeping = (st == 'i');
  int bob = 0;
  if (st == 'w' && walking) bob = ((int)(ph * 2) & 1);
  if (st == 'a') bob = -(int)(fabsf(sinf(ph * 1.6f)) * 9);  // jumping
  if (sleeping) bob = 4;                                      // sitting
  int cy = gy - 16 + bob;

  // legs
  if (sleeping) {
    fb.fillRoundRect(x - 9, gy - 3, 7, 3, 1, COL_ORANGE_D);
    fb.fillRoundRect(x + 2, gy - 3, 7, 3, 1, COL_ORANGE_D);
  } else {
    int s = walking ? (int)(sinf(ph * 3.0f) * 3) : 0;
    fb.fillRect(x - 5 + s, cy + 8, 3, gy - cy - 8, COL_ORANGE_D);
    fb.fillRect(x + 2 - s, cy + 8, 3, gy - cy - 8, COL_ORANGE_D);
    fb.fillRect(x - 6 + s, gy - 2, 5, 2, COL_VISOR);
    fb.fillRect(x + 1 - s, gy - 2, 5, 2, COL_VISOR);
  }

  // antenna
  float sway = sinf(ph * 1.3f) * 2;
  int ax = x + (int)sway, ay = cy - 17;
  fb.drawLine(x, cy - 10, ax, ay, COL_ORANGE_D);
  uint16_t tip = stateColor(st);
  if (st == 'a' && ((millis() / 200) & 1)) tip = COL_RED;
  fb.fillCircle(ax, ay, 2, tip);

  // body
  fb.fillCircle(x, cy, 11, COL_ORANGE);
  fb.fillCircle(x - 3, cy - 4, 4, COL_ORANGE_L);
  fb.fillCircle(x, cy, 11, COL_ORANGE);  // keep highlight subtle: redraw rim
  fb.drawCircle(x, cy, 11, COL_ORANGE_D);
  fb.fillCircle(x - 5, cy - 5, 2, COL_ORANGE_L);

  // visor + eyes
  int vx = x - 7 + dir, vy = cy - 5;
  fb.fillRoundRect(vx, vy, 14, 8, 3, COL_VISOR);
  bool blink = (((millis() / 100) + (int)(ph * 10)) % 37) == 0;
  if (sleeping || blink) {
    fb.drawFastHLine(vx + 3, vy + 4, 3, COL_EYE);
    fb.drawFastHLine(vx + 8, vy + 4, 3, COL_EYE);
  } else {
    fb.fillRect(vx + 3 + dir, vy + 2, 2, 4, COL_EYE);
    fb.fillRect(vx + 9 + dir, vy + 2, 2, 4, COL_EYE);
  }
  // mouth
  if (st == 'a') fb.drawCircle(x + dir, cy + 6, 1, COL_VISOR);
  else fb.drawFastHLine(x - 2 + dir, cy + 6, 4, COL_ORANGE_D);

  // arms + props
  if (sleeping) {
    // floating z's
    for (int k = 0; k < 3; k++) {
      float t = fmodf(ph * 0.5f + k * 0.33f, 1.0f);
      fb.setTextFont(1);
      fb.setTextColor(COL_DIM);
      fb.drawString("z", x + 10 + (int)(t * 10), cy - 14 - (int)(t * 22));
    }
  } else if (st == 'a') {
    // waving arm + "!" bubble
    int wy = cy - 6 + (int)(sinf(ph * 6) * 3);
    fb.drawLine(x + 10, cy, x + 16, wy - 6, COL_ORANGE_D);
    fb.drawLine(x - 10, cy, x - 15, cy + 5, COL_ORANGE_D);
    int bx = x - 22, by = cy - 40;
    fb.fillRoundRect(bx, by, 14, 16, 4, COL_AMBER);
    fb.fillTriangle(bx + 9, by + 15, bx + 14, by + 15, bx + 15, by + 20, COL_AMBER);
    fb.fillRect(bx + 6, by + 3, 2, 7, COL_VISOR);
    fb.fillRect(bx + 6, by + 12, 2, 2, COL_VISOR);
  } else if (task == 0) {
    // carry a crate overhead
    fb.drawLine(x - 9, cy - 3, x - 7, cy - 15, COL_ORANGE_D);
    fb.drawLine(x + 9, cy - 3, x + 7, cy - 15, COL_ORANGE_D);
    int by = cy - 26;
    fb.fillRect(x - 9, by, 18, 12, COL_CRATE);
    fb.drawRect(x - 9, by, 18, 12, COL_CRATE_D);
    fb.drawLine(x - 9, by, x + 8, by + 11, COL_CRATE_D);
    fb.drawLine(x + 8, by, x - 9, by + 11, COL_CRATE_D);
  } else if (task == 1) {
    // hammering a rock in front
    int rx = x + dir * 20;
    fb.fillEllipse(rx, gy - 5, 8, 6, COL_ROCK);
    fb.drawFastHLine(rx - 5, gy - 8, 4, COL_TEXT);
    float sw = (sinf(ph * 5) + 1) / 2;  // 0..1
    float ang = -1.9f + sw * 1.9f;      // up -> down
    int hx = x + dir * 9, hy = cy;
    int ex = hx + dir * (int)(cosf(ang) * 13), ey = hy + (int)(sinf(ang) * 13);
    fb.drawLine(hx, hy, ex, ey, COL_CRATE_D);
    fb.fillRect(ex - 3, ey - 3, 6, 5, COL_GREY);
    if (sw > 0.92f) {  // sparks on impact
      for (int k = 0; k < 4; k++)
        fb.drawPixel(rx + random(-8, 8), gy - 12 - random(0, 8), k & 1 ? COL_AMBER : COL_TEXT);
    }
    fb.drawLine(x - dir * 9, cy, x - dir * 13, cy + 6, COL_ORANGE_D);
  } else {
    // pushing a cart
    int cx0 = x + dir * 15;
    fb.drawLine(x + dir * 8, cy, cx0, cy + 2, COL_ORANGE_D);
    fb.drawLine(x + dir * 8, cy + 3, cx0, cy + 2, COL_ORANGE_D);
    int left = dir > 0 ? cx0 : cx0 - 22;
    fb.fillRect(left, gy - 16, 22, 10, COL_BLUE);
    fb.drawRect(left, gy - 16, 22, 10, C(40, 80, 150));
    fb.fillRect(left + 3, gy - 21, 6, 5, COL_CRATE);
    fb.fillRect(left + 11, gy - 19, 7, 3, COL_ROCK);
    float wr = ph * 4;
    for (int k = 0; k < 2; k++) {
      int wx = left + 5 + k * 12;
      fb.fillCircle(wx, gy - 3, 3, COL_VISOR);
      fb.drawPixel(wx + (int)(cosf(wr) * 2), gy - 3 + (int)(sinf(wr) * 2), COL_GREY);
    }
  }
}

void updateAndDrawBots(bool online) {
  if (!online || nSess == 0) {
    // lone bit napping by its little lamp
    float ph = frameNo * 0.05f;
    drawBit(W / 2, GROUND_Y, 'i', 0, ph, 1, false);
    return;
  }
  for (int i = 0; i < nBots; i++) {
    Bot& b = bots[i];
    bool walking = false;
    float speed = 0.06f;
    if (b.st == 'w' && b.task != 1 && b.range > 2) {
      walking = true;
      b.x += b.dir * (b.task == 2 ? 0.6f : 0.9f);
      if (b.x > b.home + b.range) { b.x = b.home + b.range; b.dir = -1; }
      if (b.x < b.home - b.range) { b.x = b.home - b.range; b.dir = 1; }
      speed = 0.12f;
    } else if (b.st == 'w') {
      speed = 0.10f;
    }
    b.phase += speed;
    drawBit((int)b.x, GROUND_Y, b.st, b.task, b.phase, b.dir, walking);
    // project label
    fb.setTextFont(1);
    fb.setTextColor(stateColor(b.st));
    char lbl[20];
    strlcpy(lbl, sess[i].proj, sizeof lbl);
    int maxw = W / nBots - 4;
    while (strlen(lbl) > 1 && fb.textWidth(lbl) > maxw) lbl[strlen(lbl) - 1] = 0;
    fb.drawCentreString(lbl, (int)b.home, GROUND_Y + 4, 1);
  }
}

void drawConfetti() {
  if (millis() > confettiUntil) return;
  for (auto& p : parts) {
    if (!p.on) continue;
    p.x += p.vx;
    p.y += p.vy;
    p.vy += 0.08f;
    if (p.y > GROUND_Y) { p.on = false; continue; }
    fb.fillRect((int)p.x, (int)p.y, 3, 2, p.c);
  }
}

void drawFooter(bool online) {
  fb.fillRect(0, FOOT_Y, W, H - FOOT_Y, COL_PANEL);
  fb.drawFastHLine(0, FOOT_Y, W, C(40, 40, 52));
  fb.setTextFont(2);
  int x = 8, y = FOOT_Y + 5;
  if (!online) {
    fb.setTextColor(COL_DIM);
    fb.drawString(everRx ? "PC bridge disconnected" : "Waiting for PC bridge...", x, y);
    fb.setTextFont(1);
    fb.drawString("run host/install.sh on your Mac", x, y + 24);
    return;
  }
  struct { int n; uint16_t c; const char* l; } parts3[] = {
      {cWork, COL_GREEN, "working"}, {cWait, COL_AMBER, "need you"}, {cIdle, COL_GREY, "idle"}};
  for (auto& s : parts3) {
    fb.fillCircle(x + 4, y + 8, 4, s.c);
    char b[24];
    snprintf(b, sizeof b, "%d %s", s.n, s.l);
    fb.setTextColor(s.n ? COL_TEXT : COL_DIM);
    fb.drawString(b, x + 12, y);
    x += 16 + fb.textWidth(b) + 12;
  }

  // message line: fresh message highlighted for 15s, then the service status
  const char* text;
  uint16_t col;
  bool fresh = msg.at && millis() - msg.at < 15000;
  char line[128];
  if (fresh || (msg.at && millis() - msg.at < 120000 && msg.lvl == 'a')) {
    const char* tag = msg.lvl == 'd' ? "DONE " : msg.lvl == 'a' ? "NEEDS YOU " : msg.lvl == 's' ? "STATUS " : "";
    snprintf(line, sizeof line, "%s%s", tag, msg.text);
    text = line;
    col = msg.lvl == 'd' ? COL_GREEN : msg.lvl == 'a' ? COL_AMBER : msg.lvl == 's' ? COL_RED : COL_BLUE;
    if (!fresh) col = COL_DIM;
  } else {
    snprintf(line, sizeof line, "Claude status: %s", apiDesc);
    text = line;
    col = COL_DIM;
  }
  int ty = FOOT_Y + 28;
  int tw = fb.textWidth(text);
  fb.setTextColor(col);
  if (tw <= W - 16) {
    fb.drawString(text, 8, ty);
  } else {  // marquee
    int span = tw + 40;
    int off = (frameNo * 2) % span;
    fb.drawString(text, 8 - off, ty);
    fb.drawString(text, 8 - off + span, ty);
  }
}

void drawList(bool online) {
  fb.fillRect(0, HDR_H, W, H - HDR_H, COL_PANEL);
  if (!online || nSess == 0) {
    fb.setTextFont(2);
    fb.setTextColor(COL_DIM);
    fb.drawCentreString(online ? "No Claude sessions" : "PC bridge offline", W / 2, 80, 2);
    return;
  }
  int rowH = (H - HDR_H) / max(nSess, 3);
  if (rowH > 36) rowH = 36;
  for (int i = 0; i < nSess; i++) {
    int y = HDR_H + 2 + i * rowH;
    uint16_t c = stateColor(sess[i].st);
    fb.fillRoundRect(4, y + 2, 4, rowH - 6, 2, c);
    fb.setTextFont(2);
    fb.setTextColor(COL_TEXT);
    fb.drawString(sess[i].proj, 14, y);
    const char* st = sess[i].st == 'w' ? "working" : sess[i].st == 'a' ? "NEEDS YOU" : "idle";
    fb.setTextColor(c);
    fb.drawRightString(st, W - 6, y, 2);
    if (rowH >= 26) {
      fb.setTextFont(1);
      fb.setTextColor(COL_DIM);
      char d[52];
      strlcpy(d, sess[i].det, sizeof d);
      while (strlen(d) > 1 && fb.textWidth(d) > W - 20) d[strlen(d) - 1] = 0;
      fb.drawString(d, 14, y + 17);
    }
  }
}

void render() {
  bool online = everRx && millis() - lastRx < 6000;
  if (view == VIEW_SCENE) {
    drawSky();
    updateAndDrawBots(online);
    drawConfetti();
    drawFooter(online);
  } else {
    drawList(online);
  }
  drawHeader(online);
  fb.pushSprite(0, 0);
}

// ---------- input ----------
void pollInput() {
  static bool aPrev = true, bPrev = true;
  static uint32_t lastTouch = 0;
  bool a = digitalRead(BTN_A), b = digitalRead(BTN_B);
  if (!a && aPrev) {
    brightIdx = (brightIdx + 1) % sizeof(brightLevels);
    screenOn = true;
    setBacklight(brightLevels[brightIdx]);
  }
  if (!b && bPrev) {
    screenOn = !screenOn;
    setBacklight(screenOn ? brightLevels[brightIdx] : 0);
  }
  aPrev = a;
  bPrev = b;

  if (touchOk) {
    int32_t x, y;
    if (display.getTouch(&x, &y)) {
      if (millis() - lastTouch > 400) {
        if (!screenOn) {
          screenOn = true;
          setBacklight(brightLevels[brightIdx]);
        } else {
          view = view == VIEW_SCENE ? VIEW_LIST : VIEW_SCENE;
          viewSince = millis();
        }
      }
      lastTouch = millis();
    }
  }
  if (view == VIEW_LIST && millis() - viewSince > 15000) view = VIEW_SCENE;
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);
  if (!display.begin<Board_XIAO_1inch47_Touch_Display<LCD_RST_PIN, LCD_BL_PIN>,
                     Config_Seeed_1inch47_Touch_JD9853A>()) {
    Serial.println(display.lastResult().message);
  }
  touchOk = display.attachTouch(touch, display.panel().driver().bus());
  display.setRotation(1);
  W = display.width();
  H = display.height();
  ledcAttach(LCD_BL_PIN, 5000, 8);
  setBacklight(brightLevels[brightIdx]);
  initPalette();
  if (!fb.createSprite(display, W, H)) Serial.println("sprite alloc failed");
  randomSeed(esp_random());
  Serial.printf("HELLO buddy %s %dx%d touch=%d\n", FW_VERSION, W, H, touchOk);
}

void loop() {
  static uint32_t lastFrame = 0, lastPing = 0;
  pollSerial();
  pollInput();
  if (millis() - lastFrame >= 33) {
    lastFrame = millis();
    frameNo++;
    if (screenOn) render();
  }
  if (millis() - lastPing > 5000) {
    lastPing = millis();
    Serial.println("PING");
  }
}
