/**
 * ClaudeBuddy - device-independent core of the Claude Buddy display.
 *
 *  - BuddyState: parses the host line protocol (see host/bridge.py) and keeps
 *    session / status / message state.
 *  - BuddyUI<Canvas>: renders scenery + characters (see BuddySkins.h), header,
 *    footer and session list into any TFT_eSPI-style canvas (Seeed_Sprite, ...).
 *    Layout adapts to the canvas size (tested 320x172 and 240x135).
 *
 * A device sketch only does: hardware init, feed serial bytes to state.feed(),
 * map its buttons/touch to ui.toggleView() / ui.nextSkin(), call
 * ui.render(canvas) and push the canvas, and react to ui.takeEvents().
 */
#pragma once
#include <Arduino.h>
#include "BuddySkins.h"

namespace buddy {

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
          memset(&s, 0, sizeof s);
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

#ifdef ARDUINO_ARCH_ESP32
/** Debounced active-low push button: poll() returns CLICK on release or HOLD once after holdMs. */
struct Button {
  enum { NONE = 0, CLICK = 1, HOLD = 2 };
  int pin;
  uint32_t holdMs;
  bool prev = true, held = false;
  uint32_t downAt = 0;
  Button(int p, uint32_t hold = 800) : pin(p), holdMs(hold) {}
  int poll() { return update(digitalRead(pin) == LOW); }
  /** Feed any boolean "pressed" source (e.g. touch). */
  int update(bool pressed) {
    bool up = !pressed;
    int r = NONE;
    if (!up && prev) { downAt = millis(); held = false; }
    if (!up && !held && millis() - downAt > holdMs) { held = true; r = HOLD; }
    if (up && !prev && !held && millis() - downAt > 30) r = CLICK;
    prev = up;
    return r;
  }
};
#endif

template <class Canvas>
class BuddyUI {
 public:
  enum View { VIEW_SCENE, VIEW_LIST };

  explicit BuddyUI(BuddyState& st) : s(st) {}

  void begin(int w, int h) {
    W = w;
    H = h;
    small = H < 160;
    hdrH = small ? 18 : 22;
    footH = small ? 40 : 54;
    footY = H - footH;
    groundY = footY - 14;
  }

  void toggleView() {
    view = view == VIEW_SCENE ? VIEW_LIST : VIEW_SCENE;
    viewSince = millis();
  }

  uint8_t skin() const { return _skin; }
  const char* skinName() const { return THEMES[_skin].name; }
  void setSkin(uint8_t k, bool announce = false) {
    _skin = k % SKIN_COUNT;
    if (announce) toastUntil = millis() + 1800;
  }
  void nextSkin() {
    setSkin(_skin + 1, true);
    view = VIEW_SCENE;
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
      drawScenery(c, _skin, W, hdrH, groundY, footY, frameNo);
      drawBots(c, online);
      drawConfetti(c);
      drawToast(c);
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
  int W = 320, H = 172, hdrH = 22, footH = 54, footY = 118, groundY = 104;
  bool small = false;
  uint8_t _skin = SKIN_BITS;
  uint32_t frameNo = 0, viewSince = 0, flashUntil = 0, confettiUntil = 0, toastUntil = 0;
  uint8_t _pendingEvents = 0;
  Bot bots[BuddyState::MAX_SESS];
  int nBots = 0;
  Particle parts[40];

  const Theme& theme() const { return THEMES[_skin]; }

  // which working animations move around (the rest stay in place)
  bool walks(int task) const {
    switch (_skin) {
      case SKIN_BITS: return task != 1;
      case SKIN_BLOBS: return task == 0;
      case SKIN_BOOS: return task == 0;
      default: return false;
    }
  }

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
    uint16_t bg = flash ? col::AMBER : theme().header;
    c.fillRect(0, 0, W, hdrH, bg);
    int mid = hdrH / 2;
    drawSparkle(c, 10, mid, small ? 6 : 7, (online && s.cWork) ? frameNo * 0.08f : 0, col::ORANGE);
    c.setTextFont(2);
    c.setTextColor(flash ? col::BG : col::TEXT);
    c.drawString(small ? "Claude" : "Claude Buddy", 21, mid - 8);
    uint16_t sc;
    const char* lbl = apiLabel(&sc);
    const char* clk = online ? s.clockStr : "--:--";
    int clockW = c.textWidth(clk, 2);
    c.setTextFont(1);
    if (small && !strcmp(lbl, "MAJOR OUT")) lbl = "OUTAGE";
    int tw = c.textWidth(lbl) + 14;
    int px = W - 3 - clockW - 6 - tw;
    c.fillRoundRect(px, mid - 7, tw, 14, 7, flash ? col::BG : theme().panel);
    c.fillCircle(px + 7, mid, 3, sc);
    c.setTextColor(sc);
    c.drawString(lbl, px + 12, mid - 4);
    c.setTextFont(2);
    c.setTextColor(flash ? col::BG : (online ? col::TEXT : col::DIM));
    c.drawRightString(clk, W - 3, mid - 8, 2);
  }

  void label(Canvas& c, const char* text, int cx, int y, uint16_t color) {
    c.setTextFont(1);
    c.setTextColor(col::INK);
    c.drawCentreString(text, cx + 1, y + 1, 1);
    c.setTextColor(color);
    c.drawCentreString(text, cx, y, 1);
  }

  void drawBots(Canvas& c, bool online) {
    CharCtx k;
    k.gy = groundY;
    k.top = hdrH;
    k.small = small;
    if (!online || s.nSess == 0) {
      k.x = W / 2; k.st = 'i'; k.task = 0; k.ph = frameNo * 0.05f; k.dir = 1; k.walking = false; k.idx = 0;
      drawCharacter(c, _skin, k);
      return;
    }
    if (nBots != s.nSess) rebuildBots();
    for (int i = 0; i < nBots; i++) {
      Bot& b = bots[i];
      bool walking = false;
      float speed = 0.06f;
      if (b.st == 'w' && walks(b.task) && b.range > 2) {
        walking = true;
        b.x += b.dir * (b.task == 2 ? 0.6f : 0.9f);
        if (b.x > b.home + b.range) { b.x = b.home + b.range; b.dir = -1; }
        if (b.x < b.home - b.range) { b.x = b.home - b.range; b.dir = 1; }
        speed = 0.12f;
      } else if (b.st == 'w' || b.st == 'a') {
        speed = 0.10f;
        if (!walks(b.task) && fabsf(b.x - b.home) > 0.5f) b.x += (b.home - b.x) * 0.1f;
      }
      b.phase += speed;
      k.x = (int)b.x; k.st = b.st; k.task = b.task; k.ph = b.phase; k.dir = b.dir; k.walking = walking; k.idx = i;
      drawCharacter(c, _skin, k);
      char lbl[20];
      strlcpy(lbl, s.sess[i].proj, sizeof lbl);
      c.setTextFont(1);
      int maxw = W / nBots - 8;
      while (strlen(lbl) > 1 && c.textWidth(lbl) > maxw) lbl[strlen(lbl) - 1] = 0;
      label(c, lbl, (int)b.home, groundY + 4, stateColor(b.st));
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

  void drawToast(Canvas& c) {
    if (millis() > toastUntil) return;
    char t[32];
    snprintf(t, sizeof t, "Skin: %s", skinName());
    c.setTextFont(2);
    int w = c.textWidth(t) + 20, h = 22;
    int x = (W - w) / 2, y = hdrH + 6;
    c.fillRoundRect(x, y, w, h, 8, theme().panel);
    c.drawRoundRect(x, y, w, h, 8, col::ORANGE);
    c.setTextColor(col::TEXT);
    c.drawString(t, x + 10, y + 3);
  }

  void drawFooter(Canvas& c, bool online) {
    const Theme& t = theme();
    c.fillRect(0, footY, W, footH, t.panel);
    c.drawFastHLine(0, footY, W, t.panelLine);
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
        {s.cWork, col::GREEN, small ? "work" : "working"}, {s.cWait, col::AMBER, "need you"}, {s.cIdle, col::GREY, "idle"}};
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
    c.fillRect(0, hdrH, W, H - hdrH, theme().panel);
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
