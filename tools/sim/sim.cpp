// Claude Buddy simulator: renders the real firmware drawing code
// (firmware/libraries/ClaudeBuddy) into PPM frames on a Mac.
//   tools/sim/render.sh  -> docs/skins/*.png and docs/skins/*.gif
#include <Arduino.h>
#include <string>
#include <vector>
#include "Font16.h"
#include "Font_GLCD.h"
#include "ClaudeBuddy.h"

uint32_t g_millis = 0;

class SimCanvas {
 public:
  SimCanvas(int w, int h) : W(w), H(h), px(w * h, 0) {}
  int width() const { return W; }
  int height() const { return H; }

  void drawPixel(int32_t x, int32_t y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < W && y < H) px[y * W + x] = (uint16_t)c;
  }
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t c) { for (int i = 0; i < w; i++) drawPixel(x + i, y, c); }
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t c) { for (int i = 0; i < h; i++) drawPixel(x, y + i, c); }
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) { for (int j = 0; j < h; j++) drawFastHLine(x, y + j, w, c); }
  void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) {
    drawFastHLine(x, y, w, c); drawFastHLine(x, y + h - 1, w, c);
    drawFastVLine(x, y, h, c); drawFastVLine(x + w - 1, y, h, c);
  }
  void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
      drawPixel(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * e;
      if (e2 >= dy) { e += dy; x0 += sx; }
      if (e2 <= dx) { e += dx; y0 += sy; }
    }
  }
  void fillCircle(int32_t x, int32_t y, int32_t r, uint32_t c) { fillEllipse(x, y, r, r, c); }
  void drawCircle(int32_t x, int32_t y, int32_t r, uint32_t c) { drawEllipse(x, y, r, r, c); }
  void fillEllipse(int32_t x, int32_t y, int32_t rx, int32_t ry, uint32_t c) {
    if (rx <= 0 || ry <= 0) { drawPixel(x, y, c); return; }
    for (int j = -ry; j <= ry; j++) {
      int w = (int)(rx * sqrtf(1.0f - (float)(j * j) / (ry * ry + 0.0001f)) + 0.5f);
      drawFastHLine(x - w, y + j, 2 * w + 1, c);
    }
  }
  void drawEllipse(int32_t x, int32_t y, int32_t rx, int32_t ry, uint32_t c) {
    if (rx <= 0 || ry <= 0) { drawPixel(x, y, c); return; }
    int n = 8 * max(rx, ry);
    for (int i = 0; i < n; i++) {
      float a = 2 * PI * i / n;
      drawPixel(x + (int)lroundf(cosf(a) * rx), y + (int)lroundf(sinf(a) * ry), c);
    }
  }
  void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t c) {
    r = min(r, min(w, h) / 2);
    fillRect(x + r, y, w - 2 * r, h, c);
    fillRect(x, y + r, w, h - 2 * r, c);
    fillCircle(x + r, y + r, r, c); fillCircle(x + w - r - 1, y + r, r, c);
    fillCircle(x + r, y + h - r - 1, r, c); fillCircle(x + w - r - 1, y + h - r - 1, r, c);
  }
  void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t c) {
    drawFastHLine(x + r, y, w - 2 * r, c); drawFastHLine(x + r, y + h - 1, w - 2 * r, c);
    drawFastVLine(x, y + r, h - 2 * r, c); drawFastVLine(x + w - 1, y + r, h - 2 * r, c);
    drawCircle(x + r, y + r, r, c); drawCircle(x + w - r - 1, y + r, r, c);
    drawCircle(x + r, y + h - r - 1, r, c); drawCircle(x + w - r - 1, y + h - r - 1, r, c);
  }
  void fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t c) {
    int minx = min(x0, min(x1, x2)), maxx = max(x0, max(x1, x2));
    int miny = min(y0, min(y1, y2)), maxy = max(y0, max(y1, y2));
    for (int y = miny; y <= maxy; y++)
      for (int x = minx; x <= maxx; x++) {
        int a = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
        int b = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
        int d = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
        if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) drawPixel(x, y, c);
      }
  }

  // ---- text (font 1 = GLCD 6x8, font 2 = 16px proportional) ----
  void setTextFont(uint8_t f) { font = f; }
  void setTextColor(uint16_t c) { fg = c; }
  int16_t textWidth(const char* s) { return textWidth(s, font); }
  int16_t textWidth(const char* s, uint8_t f) {
    int w = 0;
    for (; *s; s++) w += charW(*s, f);
    return w;
  }
  int16_t drawString(const char* s, int32_t x, int32_t y) {
    int x0 = x;
    for (; *s; s++) x += drawChar(*s, x, y);
    return x - x0;
  }
  int16_t drawCentreString(const char* s, int32_t x, int32_t y, uint8_t f) {
    uint8_t o = font; font = f; int w = textWidth(s); drawString(s, x - w / 2, y); font = o; return w;
  }
  int16_t drawRightString(const char* s, int32_t x, int32_t y, uint8_t f) {
    uint8_t o = font; font = f; int w = textWidth(s); drawString(s, x - w, y); font = o; return w;
  }

  void writePPM(const std::string& path) {
    FILE* f = fopen(path.c_str(), "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (uint16_t p : px) {
      unsigned char rgb[3] = {(unsigned char)(((p >> 11) & 31) * 255 / 31), (unsigned char)(((p >> 5) & 63) * 255 / 63),
                              (unsigned char)((p & 31) * 255 / 31)};
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
  }

 private:
  int W, H;
  std::vector<uint16_t> px;
  uint8_t font = 1;
  uint16_t fg = 0xFFFF;

  int charW(char ch, uint8_t f) {
    if (f == 2) {
      int i = (unsigned char)ch - 32;
      return (i < 0 || i >= 96) ? 0 : widtbl_f16[i] + 1;
    }
    return 6;
  }
  int drawChar(char ch, int x, int y) {
    if (font == 2) {
      int i = (unsigned char)ch - 32;
      if (i < 0 || i >= 96) return 0;
      int w = widtbl_f16[i], bpr = (w + 7) / 8;
      const unsigned char* d = chrtbl_f16[i];
      for (int r = 0; r < 16; r++)
        for (int b = 0; b < w; b++)
          if (d[r * bpr + b / 8] & (0x80 >> (b % 8))) drawPixel(x + b, y + r, fg);
      return w + 1;
    }
    const unsigned char* g = glcd_font + (unsigned char)ch * 5;
    for (int c = 0; c < 5; c++)
      for (int r = 0; r < 8; r++)
        if (g[c] & (1 << r)) drawPixel(x + c, y + r, fg);
    return 6;
  }
};

int main(int argc, char** argv) {
  if (argc < 6) {
    fprintf(stderr, "usage: sim <skin> <w> <h> <frames> <outprefix> [scenario]\n");
    return 1;
  }
  int skin = atoi(argv[1]), W = atoi(argv[2]), H = atoi(argv[3]), frames = atoi(argv[4]);
  std::string out = argv[5];
  std::string scen = argc > 6 ? argv[6] : "busy";
  srand(42);

  SimCanvas c(W, H);
  buddy::BuddyState st;
  buddy::BuddyUI<SimCanvas> ui(st);
  ui.begin(W, H);
  ui.setSkin(skin);

  auto feed = [&](const char* l) { st.handleLine(l); };
  auto snapshot = [&]() {
    feed("T 14:32");
    feed("A none|All Systems Operational");
    if (scen == "busy") {
      feed("C 3 1 1");
      feed("R");
      feed("S w|token-monitor|Bash");
      feed("S w|event-gallery|Edit");
      feed("S w|pr-pulse|thinking");
      feed("S a|dotfiles|Claude needs your permission to use Bash");
      feed("S i|notes|done");
      feed("E");
    } else {
      feed("C 0 0 0");
      feed("R");
      feed("E");
    }
  };
  for (int f = 0; f < frames; f++) {
    g_millis = 20000 + f * 33;
    if (f % 15 == 0) snapshot();
    if (f == 1 && scen == "busy") feed("M a|dotfiles: Claude needs your permission to use Bash");
    ui.render(c);
    char path[512];
    snprintf(path, sizeof path, "%s%04d.ppm", out.c_str(), f);
    c.writePPM(path);
  }
  return 0;
}
