/**
 * ClaudeBuddy - device-independent core of the Claude Buddy display.
 *
 *  - BuddyState: parses the host line protocol (see host/bridge.py) and keeps
 *    session / status / message state.
 *  - BuddyUI<Canvas>: renders the scene (helper-bots "Bits"), header, footer and
 *    session list into any TFT_eSPI-style canvas (Seeed_Sprite, M5Canvas, ...).
 *    Layout adapts to the canvas size (tested 320x172 and 240x135).
 *
 * A device sketch only does: hardware init, feed serial bytes to state.feed(),
 * map its buttons/touch to ui.toggleView(), call ui.render(canvas) and push
 * the canvas, and react to state.takeEvents() (wake screen, beep, LED...).
 */
#pragma once
#include <Arduino.h>

namespace buddy {

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

namespace col {
static const uint16_t BG = rgb(10, 10, 14), SKY1 = rgb(16, 18, 40), SKY2 = rgb(52, 30, 62),
                      GROUND = rgb(70, 48, 36), GROUND2 = rgb(96, 66, 46), ORANGE = rgb(217, 119, 87),
                      ORANGE_D = rgb(160, 80, 56), ORANGE_L = rgb(240, 170, 140), VISOR = rgb(30, 26, 36),
                      EYE = rgb(120, 240, 255), TEXT = rgb(240, 236, 228), DIM = rgb(140, 136, 150),
                      GREEN = rgb(80, 220, 120), AMBER = rgb(255, 184, 40), RED = rgb(255, 70, 70),
                      BLUE = rgb(90, 160, 255), BLUE_D = rgb(40, 80, 150), CRATE = rgb(196, 146, 84),
                      CRATE_D = rgb(130, 90, 46), ROCK = rgb(120, 120, 134), PANEL = rgb(22, 22, 30),
                      PANEL_LINE = rgb(40, 40, 52), GREY = rgb(110, 110, 120);
}

enum Event : uint8_t { EV_DONE = 1, EV_ATTENTION = 2, EV_STATUS = 4, EV_INFO = 8, EV_SESSIONS = 16 };

struct Sess {
  char st;  // 'w' working, 'a' needs attention, 'i' idle
  char proj[20];
  char det[50];
};

struct Msg {
  char lvl;  // 'd' done, 'a' attention, 's' status, 'i' info
  char text[96];
  uint32_t at;
};

class BuddyState {
 public:
  static const int MAX_SESS = 6;
  Sess sess[MAX_SESS];
  int nSess = 0;
  int cWork = 0, cWait = 0, cIdle = 0;
  char clockStr[6] = "--:--";
  char apiInd[14] = "unknown";
  char apiDesc[64] = "waiting for bridge";
  Msg msg = {'i', "", 0};
  uint32_t lastRx = 0;
  bool everRx = false;
  uint32_t sessionsVersion = 0;

  bool online() const { return everRx && millis() - lastRx < 6000; }

  /** Feed raw bytes from the serial port. */
  void feed(Stream& s) {
    while (s.available()) {
      char c = s.read();
      if (c == '\n' || c == '\r') {
        _buf[_len] = 0;
        if (_len) handleLine(_buf);
        _len = 0;
      } else if (_len + 1 < sizeof _buf) {
        _buf[_len++] = c;
      }
    }
  }

  /** Bitmask of Event raised since the last call. */
  uint8_t takeEvents() {
    uint8_t e = _events;
    _events = 0;
    return e;
  }

  void handleLine(const char* line) {
    if (!line[0]) return;
    lastRx = millis();
    everRx = true;
    char t = line[0];
    const char* p = line[1] == ' ' ? line + 2 : line + 1;
    switch (t) {
      case 'T': strlcpy(clockStr, p, sizeof clockStr); break;
      case 'C': sscanf(p, "%d %d %d", &cWork, &cWait, &cIdle); break;
      case 'R': _nStaging = 0; break;
      case 'S':
        if (_nStaging < MAX_SESS) {
          Sess& s = _staging[_nStaging++];
          s.st = p[0];
          const char* q = p[0] && p[1] == '|' ? p + 2 : p + 1;
          copyField(s.proj, sizeof s.proj, q, &q);
          copyField(s.det, sizeof s.det, q, nullptr);
        }
        break;
      case 'E':
        if (_nStaging != nSess || memcmp(sess, _staging, sizeof(Sess) * _nStaging) != 0) {
          memcpy(sess, _staging, sizeof(Sess) * _nStaging);
          nSess = _nStaging;
          sessionsVersion++;
          _events |= EV_SESSIONS;
        }
        break;
      case 'A': {
        const char* q;
        copyField(apiInd, sizeof apiInd, p, &q);
        copyField(apiDesc, sizeof apiDesc, q, nullptr);
        break;
      }
      case 'M': {
        msg.lvl = p[0];
        const char* q = p[0] && p[1] == '|' ? p + 2 : p + 1;
        copyField(msg.text, sizeof msg.text, q, nullptr);
        msg.at = millis();
        _events |= msg.lvl == 'd' ? EV_DONE : msg.lvl == 'a' ? EV_ATTENTION : msg.lvl == 's' ? EV_STATUS : EV_INFO;
        break;
      }
    }
  }

 private:
  static void copyField(char* dst, size_t n, const char* src, const char** next) {
    size_t i = 0;
    while (*src && *src != '|') {
      if (i + 1 < n) dst[i++] = *src;
      src++;
    }
    dst[i] = 0;
    if (next) *next = (*src == '|') ? src + 1 : src;
  }
  Sess _staging[MAX_SESS];
  int _nStaging = 0;
  char _buf[192];
  size_t _len = 0;
  uint8_t _events = 0;
};

template <class Canvas>
class BuddyUI {
 public:
  enum View { VIEW_SCENE, VIEW_LIST };

  explicit BuddyUI(BuddyState& st) : s(st) {}

  void begin(int w, int h, const char* hint = nullptr) {
    W = w;
    H = h;
    small = H < 160;
    hdrH = small ? 18 : 22;
    footH = small ? 40 : 54;
    footY = H - footH;
    groundY = footY - 14;
    hdrFont = 2;
    _hint = hint;
  }

  void toggleView() {
    view = view == VIEW_SCENE ? VIEW_LIST : VIEW_SCENE;
    viewSince = millis();
  }

  /** Call once per frame (~30 fps); also processes events for animations. */
  void render(Canvas& c) {
    frameNo++;
    uint8_t ev = s.takeEvents();
    _pendingEvents |= ev;
    if (ev & EV_DONE) startConfetti();
    if (ev & (EV_ATTENTION | EV_STATUS)) flashUntil = millis() + 4000;
    if (ev & EV_SESSIONS) rebuildBots();
    if (view == VIEW_LIST && millis() - viewSince > 15000) view = VIEW_SCENE;

    bool online = s.online();
    if (view == VIEW_SCENE) {
      drawSky(c);
      drawBots(c, online);
      drawConfetti(c);
      drawFooter(c, online);
    } else {
      drawList(c, online);
    }
    drawHeader(c, online);
  }

  /** Events seen by render() since the last call (for sound / LED / wake). */
  uint8_t takeEvents() {
    uint8_t e = _pendingEvents;
    _pendingEvents = 0;
    return e;
  }

  View view = VIEW_SCENE;

 private:
  struct Bot {
    float x, home, range;
    int dir, task;
    char st;
    float phase;
  };
  struct Particle {
    float x, y, vx, vy;
    uint16_t c;
    bool on;
  };

  BuddyState& s;
  int W = 320, H = 172, hdrH = 22, footH = 54, footY = 118, groundY = 104, hdrFont = 2;
  bool small = false;
  const char* _hint = nullptr;
  uint32_t frameNo = 0, viewSince = 0, flashUntil = 0, confettiUntil = 0;
  uint8_t _pendingEvents = 0;
  Bot bots[BuddyState::MAX_SESS];
  int nBots = 0;
  Particle parts[40];

  // ---------- model ----------
  void rebuildBots() {
    int n = s.nSess > 0 ? s.nSess : 1;
    float slot = (float)W / n;
    for (int i = 0; i < n; i++) {
      Bot& b = bots[i];
      bool fresh = i >= nBots;
      b.home = slot * i + slot / 2;
      b.range = max(0.0f, slot / 2 - 18);
      b.st = s.nSess > 0 ? s.sess[i].st : 'i';
      b.task = i % 3;
      if (fresh || fabsf(b.x - b.home) > b.range + 1) b.x = b.home;
      if (fresh) {
        b.dir = (i & 1) ? -1 : 1;
        b.phase = i * 1.7f;
      }
    }
    nBots = n;
  }

  void startConfetti() {
    confettiUntil = millis() + 2500;
    static const uint16_t cs[4] = {col::ORANGE, col::GREEN, col::BLUE, col::AMBER};
    for (int i = 0; i < 40; i++)
      parts[i] = {(float)random(20, W - 20), (float)(hdrH + random(0, 20)), random(-100, 100) / 60.0f,
                  random(-120, -20) / 60.0f, cs[i % 4], true};
  }

  static uint16_t stateColor(char st) { return st == 'w' ? col::GREEN : st == 'a' ? col::AMBER : col::GREY; }

  static uint16_t blend(uint16_t a, uint16_t b, int t, int n) {  // t/n of the way a->b
    int r1 = (a >> 11) & 31, g1 = (a >> 5) & 63, b1 = a & 31;
    int r2 = (b >> 11) & 31, g2 = (b >> 5) & 63, b2 = b & 31;
    return (uint16_t)(((r1 + (r2 - r1) * t / n) << 11) | ((g1 + (g2 - g1) * t / n) << 5) | (b1 + (b2 - b1) * t / n));
  }

  const char* apiLabel(uint16_t* c) const {
    const char* i = s.apiInd;
    if (!strcmp(i, "none")) { *c = col::GREEN; return "API OK"; }
    if (!strcmp(i, "minor")) { *c = col::AMBER; return "DEGRADED"; }
    if (!strcmp(i, "major")) { *c = col::RED; return "OUTAGE"; }
    if (!strcmp(i, "critical")) { *c = col::RED; return "MAJOR OUT"; }
    if (!strcmp(i, "maintenance")) { *c = col::BLUE; return "MAINT"; }
    *c = col::GREY;
    return "STATUS ?";
  }

  // ---------- drawing ----------
  void drawSparkle(Canvas& c, int cx, int cy, int r, float rot, uint16_t color) {
    for (int i = 0; i < 8; i++) {
      float a = rot + i * PI / 4;
      float len = (i & 1) ? r * 0.62f : r;
      int x1 = cx + cosf(a) * len, y1 = cy + sinf(a) * len;
      c.drawLine(cx, cy, x1, y1, color);
      c.drawLine(cx + 1, cy, x1 + 1, y1, color);
    }
    c.fillCircle(cx, cy, 2, color);
  }

  void drawHeader(Canvas& c, bool online) {
    bool flash = millis() < flashUntil && ((millis() / 250) & 1);
    c.fillRect(0, 0, W, hdrH, flash ? col::AMBER : col::BG);
    int mid = hdrH / 2;
    drawSparkle(c, 10, mid, small ? 6 : 7, (online && s.cWork) ? frameNo * 0.08f : 0, col::ORANGE);
    c.setTextFont(2);
    c.setTextColor(flash ? col::BG : col::TEXT);
    c.drawString(small ? "Claude" : "Claude Buddy", 21, mid - 8);
    uint16_t sc;
    const char* lbl = apiLabel(&sc);
    c.setTextFont(1);
    int tw = c.textWidth(lbl) + 14;
    int px = W - (small ? 40 : 42) - tw;
    c.fillRoundRect(px, mid - 7, tw, 14, 7, flash ? col::BG : col::PANEL);
    c.fillCircle(px + 7, mid, 3, sc);
    c.setTextColor(sc);
    c.drawString(lbl, px + 12, mid - 4);
    c.setTextFont(2);
    c.setTextColor(flash ? col::BG : (online ? col::TEXT : col::DIM));
    c.drawRightString(online ? s.clockStr : "--:--", W - 3, mid - 8, 2);
  }

  void drawSky(Canvas& c) {
    int h = groundY - hdrH;
    for (int y = 0; y < h; y++) c.drawFastHLine(0, hdrH + y, W, blend(col::SKY1, col::SKY2, y, h));
    for (int i = 0; i < W / 12; i++) {
      uint32_t hsh = i * 2654435761u;
      int sx = hsh % W, sy = hdrH + 3 + (hsh >> 12) % max(1, h - 30);
      bool tw = ((frameNo / 8 + i) % 7) == 0;
      c.drawPixel(sx, sy, tw ? col::TEXT : col::DIM);
    }
    c.fillRect(0, groundY, W, footY - groundY, col::GROUND);
    c.drawFastHLine(0, groundY, W, col::GROUND2);
    for (int x = (frameNo / 2) % 16; x < W; x += 16) c.drawPixel(x, groundY + 4, col::GROUND2);
  }

  // One helper-bot. (x, gy) = feet centre on the ground line.
  void drawBit(Canvas& c, int x, int gy, char st, int task, float ph, int dir, bool walking) {
    using namespace col;
    bool sleeping = st == 'i';
    int bob = 0;
    if (st == 'w' && walking) bob = ((int)(ph * 2) & 1);
    if (st == 'a') bob = -(int)(fabsf(sinf(ph * 1.6f)) * (small ? 6 : 9));
    if (sleeping) bob = 4;
    int cy = gy - 16 + bob;

    if (sleeping) {
      c.fillRoundRect(x - 9, gy - 3, 7, 3, 1, ORANGE_D);
      c.fillRoundRect(x + 2, gy - 3, 7, 3, 1, ORANGE_D);
    } else {
      int sw = walking ? (int)(sinf(ph * 3.0f) * 3) : 0;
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
      c.setTextFont(1);
      c.setTextColor(DIM);
      for (int k = 0; k < 3; k++) {
        float t = fmodf(ph * 0.5f + k * 0.33f, 1.0f);
        int zy = cy - 14 - (int)(t * 22);
        if (zy > hdrH) c.drawString("z", x + 10 + (int)(t * 10), zy);
      }
    } else if (st == 'a') {
      int wy = cy - 6 + (int)(sinf(ph * 6) * 3);
      c.drawLine(x + 10, cy, x + 16, wy - 6, ORANGE_D);
      c.drawLine(x - 10, cy, x - 15, cy + 5, ORANGE_D);
      int bx = x - 22, by = max(hdrH + 1, cy - 40);
      c.fillRoundRect(bx, by, 14, 16, 4, AMBER);
      c.fillTriangle(bx + 9, by + 15, bx + 14, by + 15, bx + 15, by + 20, AMBER);
      c.fillRect(bx + 6, by + 3, 2, 7, VISOR);
      c.fillRect(bx + 6, by + 12, 2, 2, VISOR);
    } else if (task == 0) {  // carry a crate overhead
      c.drawLine(x - 9, cy - 3, x - 7, cy - 15, ORANGE_D);
      c.drawLine(x + 9, cy - 3, x + 7, cy - 15, ORANGE_D);
      int by = cy - 26;
      c.fillRect(x - 9, by, 18, 12, CRATE);
      c.drawRect(x - 9, by, 18, 12, CRATE_D);
      c.drawLine(x - 9, by, x + 8, by + 11, CRATE_D);
      c.drawLine(x + 8, by, x - 9, by + 11, CRATE_D);
    } else if (task == 1) {  // hammering a rock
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
        for (int k = 0; k < 4; k++) c.drawPixel(rx + random(-8, 8), gy - 12 - random(0, 8), (k & 1) ? AMBER : TEXT);
      c.drawLine(x - dir * 9, cy, x - dir * 13, cy + 6, ORANGE_D);
    } else {  // pushing a cart
      int cx0 = x + dir * 15;
      c.drawLine(x + dir * 8, cy, cx0, cy + 2, ORANGE_D);
      c.drawLine(x + dir * 8, cy + 3, cx0, cy + 2, ORANGE_D);
      int left = dir > 0 ? cx0 : cx0 - 22;
      c.fillRect(left, gy - 16, 22, 10, BLUE);
      c.drawRect(left, gy - 16, 22, 10, BLUE_D);
      c.fillRect(left + 3, gy - 21, 6, 5, CRATE);
      c.fillRect(left + 11, gy - 19, 7, 3, ROCK);
      float wr = ph * 4;
      for (int k = 0; k < 2; k++) {
        int wx = left + 5 + k * 12;
        c.fillCircle(wx, gy - 3, 3, VISOR);
        c.drawPixel(wx + (int)(cosf(wr) * 2), gy - 3 + (int)(sinf(wr) * 2), GREY);
      }
    }
  }

  void drawBots(Canvas& c, bool online) {
    if (!online || s.nSess == 0) {
      drawBit(c, W / 2, groundY, 'i', 0, frameNo * 0.05f, 1, false);
      return;
    }
    if (nBots != s.nSess) rebuildBots();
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
      drawBit(c, (int)b.x, groundY, b.st, b.task, b.phase, b.dir, walking);
      c.setTextFont(1);
      c.setTextColor(stateColor(b.st));
      char lbl[20];
      strlcpy(lbl, s.sess[i].proj, sizeof lbl);
      int maxw = W / nBots - 4;
      while (strlen(lbl) > 1 && c.textWidth(lbl) > maxw) lbl[strlen(lbl) - 1] = 0;
      c.drawCentreString(lbl, (int)b.home, groundY + 4, 1);
    }
  }

  void drawConfetti(Canvas& c) {
    if (millis() > confettiUntil) return;
    for (auto& p : parts) {
      if (!p.on) continue;
      p.x += p.vx;
      p.y += p.vy;
      p.vy += 0.08f;
      if (p.y > groundY) { p.on = false; continue; }
      c.fillRect((int)p.x, (int)p.y, 3, 2, p.c);
    }
  }

  void drawFooter(Canvas& c, bool online) {
    c.fillRect(0, footY, W, footH, col::PANEL);
    c.drawFastHLine(0, footY, W, col::PANEL_LINE);
    c.setTextFont(2);
    int x = small ? 5 : 8, y = footY + (small ? 2 : 5);
    int lineGap = small ? 19 : 23;
    if (!online) {
      c.setTextColor(col::DIM);
      c.drawString(s.everRx ? "PC bridge disconnected" : "Waiting for PC bridge...", x, y);
      c.setTextFont(1);
      c.drawString("run host/install.sh on your Mac", x, y + lineGap + 1);
      return;
    }
    struct { int n; uint16_t c; const char* l; } p3[] = {
        {s.cWork, col::GREEN, small ? "work" : "working"},
        {s.cWait, col::AMBER, small ? "need you" : "need you"},
        {s.cIdle, col::GREY, "idle"}};
    for (auto& e : p3) {
      c.fillCircle(x + 4, y + 8, 4, e.c);
      char b[24];
      snprintf(b, sizeof b, "%d %s", e.n, e.l);
      c.setTextColor(e.n ? col::TEXT : col::DIM);
      c.drawString(b, x + 11, y);
      x += 11 + c.textWidth(b) + (small ? 9 : 14);
    }

    char line[128];
    uint16_t color;
    const Msg& m = s.msg;
    bool fresh = m.at && millis() - m.at < 15000;
    if (fresh || (m.at && millis() - m.at < 120000 && m.lvl == 'a')) {
      const char* tag = m.lvl == 'd' ? "DONE " : m.lvl == 'a' ? "NEEDS YOU " : m.lvl == 's' ? "STATUS " : "";
      snprintf(line, sizeof line, "%s%s", tag, m.text);
      color = !fresh ? col::DIM : m.lvl == 'd' ? col::GREEN : m.lvl == 'a' ? col::AMBER : m.lvl == 's' ? col::RED : col::BLUE;
    } else {
      snprintf(line, sizeof line, "Claude status: %s", s.apiDesc);
      color = col::DIM;
    }
    int tx = small ? 5 : 8, ty = y + lineGap;
    int tw = c.textWidth(line);
    c.setTextColor(color);
    if (tw <= W - 2 * tx) {
      c.drawString(line, tx, ty);
    } else {
      int span = tw + 40;
      int off = (frameNo * 2) % span;
      c.drawString(line, tx - off, ty);
      c.drawString(line, tx - off + span, ty);
    }
  }

  void drawList(Canvas& c, bool online) {
    c.fillRect(0, hdrH, W, H - hdrH, col::PANEL);
    if (!online || s.nSess == 0) {
      c.setTextFont(2);
      c.setTextColor(col::DIM);
      c.drawCentreString(online ? "No Claude sessions" : "PC bridge offline", W / 2, H / 2 - 8, 2);
      return;
    }
    int rowH = (H - hdrH) / max(s.nSess, small ? 2 : 3);
    if (rowH > 36) rowH = 36;
    for (int i = 0; i < s.nSess; i++) {
      int y = hdrH + 2 + i * rowH;
      if (y + 14 > H) break;
      uint16_t sc = stateColor(s.sess[i].st);
      c.fillRoundRect(3, y + 2, 4, rowH - 6, 2, sc);
      c.setTextFont(2);
      c.setTextColor(col::TEXT);
      c.drawString(s.sess[i].proj, 12, y);
      const char* st = s.sess[i].st == 'w' ? "working" : s.sess[i].st == 'a' ? "NEEDS YOU" : "idle";
      c.setTextColor(sc);
      c.drawRightString(st, W - 5, y, 2);
      if (rowH >= 26) {
        c.setTextFont(1);
        c.setTextColor(col::DIM);
        char d[52];
        strlcpy(d, s.sess[i].det, sizeof d);
        while (strlen(d) > 1 && c.textWidth(d) > W - 18) d[strlen(d) - 1] = 0;
        c.drawString(d, 12, y + 17);
      }
    }
  }
};

}  // namespace buddy
