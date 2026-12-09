/**
 * Claude Buddy - M5StickC Plus (ESP32-PICO-D4, ST7789v2 135x240, AXP192 PMU).
 * Library: Seeed_GFX2 (builds on esp32 core 4.x; M5GFX/M5Unified don't yet)
 *          + firmware/libraries/ClaudeBuddy.
 *
 * Controls:
 *   BtnA (big front "M5" button, G37) click   -> session list / scene
 *   BtnB (side button, G39)           click   -> brightness
 *   BtnB                              hold 1s -> sound on/off
 *   Power button (AXP192)             click   -> screen on/off  (hold 6s = power off)
 * Extras: buzzer chirps on "needs you" / "done", red LED blinks while a
 * session needs you, important messages wake the screen.
 */
#include <Wire.h>
#include <Seeed_GFX.h>
#include "board/ConfiguredSpiBoard.h"
#include "driver/tft/Driver_ST7789.h"
#include "panel/Panel_TFT.h"
#include <ClaudeBuddy.h>

#define FW_VERSION "1.1"

// ---- M5StickC Plus wiring ----
static constexpr int PIN_LCD_MOSI = 15, PIN_LCD_SCLK = 13, PIN_LCD_CS = 5, PIN_LCD_DC = 23, PIN_LCD_RST = 18;
static constexpr int PIN_BTN_A = 37, PIN_BTN_B = 39;  // input-only, external pull-ups, active low
static constexpr int PIN_LED = 10;                    // red LED, active low
static constexpr int PIN_BUZZER = 2;
static constexpr int PIN_SDA = 21, PIN_SCL = 22;
static constexpr uint8_t AXP192_ADDR = 0x34;

struct Config_M5StickCPlus_Board {
  static const char* name() { return "M5StickC Plus"; }
  static BoardPinConfig pins() {
    // backlight is on AXP192 LDO2, not a GPIO
    return BoardPinConfig(PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST, -1, PIN_LCD_MOSI, -1, PIN_LCD_SCLK);
  }
  static SpiBusConfig spi() { return SpiBusConfig(40000000, 12000000); }
};
using Board_M5StickCPlus = ConfiguredSpiBoard<Config_M5StickCPlus_Board>;

Seeed_GFX display;
Seeed_Sprite fb;
buddy::BuddyState state;
buddy::BuddyUI<Seeed_Sprite> ui(state);

// ---- AXP192 power management ----
uint8_t axpRead(uint8_t reg) {
  Wire.beginTransmission(AXP192_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(AXP192_ADDR, (uint8_t)1);
  return Wire.available() ? Wire.read() : 0;
}
void axpWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(AXP192_ADDR);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}
void axpBegin() {
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  axpWrite(0x30, 0x80);                     // VBUS limit off
  axpWrite(0x28, 0xCC);                     // LDO2 (backlight) 3.0V, LDO3 (LCD logic) 3.0V
  axpWrite(0x82, 0xFF);                     // ADCs on
  axpWrite(0x33, 0xC0);                     // charge 4.2V / 100mA
  axpWrite(0x12, axpRead(0x12) | 0x4D);     // DCDC1, LDO2, LDO3, EXTEN on
  axpWrite(0x36, 0x0C);                     // power key: 128ms on, 1s short-press threshold
  axpWrite(0x46, 0xFF);                     // clear pending IRQs
}
// level 0..8 -> LDO2 2.5V..3.3V; 'off' disables LDO2
void axpBacklight(bool on, uint8_t level) {
  uint8_t v = 7 + min<uint8_t>(level, 8);
  axpWrite(0x28, (uint8_t)((v << 4) | (axpRead(0x28) & 0x0F)));
  uint8_t r = axpRead(0x12);
  axpWrite(0x12, on ? (r | 0x04) : (r & ~0x04));
}
bool axpPowerClicked() {
  uint8_t s = axpRead(0x46);
  if (s & 0x03) axpWrite(0x46, 0x03);
  return s & 0x02;  // short press
}

// ---- UI state ----
uint8_t brightLevels[] = {8, 5, 3, 1};
int brightIdx = 0;
bool screenOn = true, soundOn = true;

void setScreen(bool on) {
  screenOn = on;
  axpBacklight(on, brightLevels[brightIdx]);
}

void chirp(int f1, int f2) {
  if (!soundOn) return;
  tone(PIN_BUZZER, f1, 70);
  delay(90);
  tone(PIN_BUZZER, f2, 90);
}

struct Button {
  int pin;
  bool prev = true;
  uint32_t downAt = 0;
  bool held = false;
  // returns 1 click, 2 hold(>=1s), 0 nothing
  int poll() {
    bool v = digitalRead(pin);
    int r = 0;
    if (!v && prev) { downAt = millis(); held = false; }
    if (!v && !held && millis() - downAt > 1000) { held = true; r = 2; }
    if (v && !prev && !held && millis() - downAt > 30) r = 1;
    prev = v;
    return r;
  }
};
Button btnA{PIN_BTN_A}, btnB{PIN_BTN_B};

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN_A, INPUT);
  pinMode(PIN_BTN_B, INPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  axpBegin();
  if (!display.begin<Board_M5StickCPlus, Config_Seeed_1inch14_LCD_ST7789>())
    Serial.println(display.lastResult().message);
  display.setRotation(1);  // landscape 240x135, M5 button on the left
  if (!fb.createSprite(display, display.width(), display.height())) Serial.println("sprite alloc failed");
  ui.begin(display.width(), display.height());
  setScreen(true);
  Serial.printf("HELLO buddy %s m5stickc_plus %dx%d\n", FW_VERSION, display.width(), display.height());
}

void loop() {
  static uint32_t lastFrame = 0, lastPing = 0, lastPwr = 0;
  state.feed(Serial);

  int a = btnA.poll(), b = btnB.poll();
  if (a == 1) {
    if (!screenOn) setScreen(true);
    else ui.toggleView();
  }
  if (b == 2) {
    soundOn = !soundOn;
    if (soundOn) chirp(1800, 2400);
  } else if (b == 1) {
    brightIdx = (brightIdx + 1) % sizeof(brightLevels);
    setScreen(true);
  }
  if (millis() - lastPwr > 100) {
    lastPwr = millis();
    if (axpPowerClicked()) setScreen(!screenOn);
  }

  if (millis() - lastFrame >= 33) {
    lastFrame = millis();
    ui.render(fb);  // keeps animations/events ticking even while dark
    if (screenOn) fb.pushSprite(0, 0);
    uint8_t ev = ui.takeEvents();
    if (ev & (buddy::EV_ATTENTION | buddy::EV_STATUS)) {
      if (!screenOn) setScreen(true);
      chirp(1400, 2100);
    } else if (ev & buddy::EV_DONE) {
      chirp(2000, 2600);
    }
    bool waiting = state.online() && state.cWait > 0;
    digitalWrite(PIN_LED, (waiting && ((millis() / 400) & 1)) ? LOW : HIGH);
  }
  if (millis() - lastPing > 5000) {
    lastPing = millis();
    Serial.println("PING");
  }
}
