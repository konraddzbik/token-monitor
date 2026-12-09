/**
 * Claude Buddy - Seeed XIAO ESP32-S3 Plus + XIAO 1.47" IPS touch display
 * (JD9853A 172x320, AXS5106L touch). Library: Seeed_GFX2 + ClaudeBuddy.
 *
 * Controls: tap the screen -> session list / scene, long-press the screen -> next skin
 *           USR1 (D19) -> brightness
 *           USR2 (D15) click -> screen on/off, hold -> next skin
 * The chosen skin is remembered. Important messages wake the screen.
 */
#include <Seeed_GFX.h>
#include "board/boards/XIAO_LCD_Board.h"
#include "driver/tft/Driver_JD9853A.h"
#include "panel/Panel_TFT.h"
#include "touch/Touch_AXS5106L.h"
#include <Preferences.h>
#include <ClaudeBuddy.h>

#define FW_VERSION "1.2"

static constexpr int8_t LCD_RST_PIN = 13;
static constexpr int8_t LCD_BL_PIN = 12;
static constexpr int BTN_A = D19;
static constexpr int BTN_B = D15;

Seeed_GFX display;
Seeed_Sprite fb;
// the shared LCD/touch reset is already handled by display.begin()
Touch_AXS5106L touch(-1, D7, Wire, 172, 320);
bool touchOk = false;

buddy::BuddyState state;
buddy::BuddyUI<Seeed_Sprite> ui(state);
buddy::Button btnA(BTN_A), btnB(BTN_B), tapper(-1, 700);
Preferences prefs;

uint8_t brightLevels[] = {255, 190, 120, 50};
int brightIdx = 0;
bool screenOn = true;

void setScreen(bool on) {
  screenOn = on;
  ledcWrite(LCD_BL_PIN, on ? brightLevels[brightIdx] : 0);
}

void nextSkin() {
  ui.nextSkin();
  prefs.putUChar("skin", ui.skin());
}

void pollInput() {
  if (btnA.poll() == buddy::Button::CLICK) {
    brightIdx = (brightIdx + 1) % sizeof(brightLevels);
    setScreen(true);
  }
  int b = btnB.poll();
  if (b == buddy::Button::CLICK) setScreen(!screenOn);
  if (b == buddy::Button::HOLD) { setScreen(true); nextSkin(); }

  int32_t x, y;
  bool touching = touchOk && display.getTouch(&x, &y);
  int t = tapper.update(touching);
  if (t == buddy::Button::CLICK) {
    if (!screenOn) setScreen(true);
    else ui.toggleView();
  } else if (t == buddy::Button::HOLD && screenOn) {
    nextSkin();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);
  if (!display.begin<Board_XIAO_1inch47_Touch_Display<LCD_RST_PIN, LCD_BL_PIN>,
                     Config_Seeed_1inch47_Touch_JD9853A>())
    Serial.println(display.lastResult().message);
  touchOk = display.attachTouch(touch, display.panel().driver().bus());
  display.setRotation(1);
  ledcAttach(LCD_BL_PIN, 5000, 8);
  if (!fb.createSprite(display, display.width(), display.height())) Serial.println("sprite alloc failed");
  ui.begin(display.width(), display.height());
  prefs.begin("buddy");
  ui.setSkin(prefs.getUChar("skin", 0));
  setScreen(true);
  Serial.printf("HELLO buddy %s xiao_esp32s3_147 %dx%d touch=%d\n", FW_VERSION, display.width(),
                display.height(), touchOk);
}

void loop() {
  static uint32_t lastFrame = 0, lastPing = 0;
  state.feed(Serial);
  pollInput();
  if (millis() - lastFrame >= 33) {
    lastFrame = millis();
    ui.render(fb);
    if (screenOn) fb.pushSprite(0, 0);
    if ((ui.takeEvents() & (buddy::EV_ATTENTION | buddy::EV_STATUS)) && !screenOn) setScreen(true);
  }
  if (millis() - lastPing > 5000) {
    lastPing = millis();
    Serial.println("PING");
  }
}
