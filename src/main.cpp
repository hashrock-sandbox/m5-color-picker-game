#include <M5Stack.h>

// ============================================================
// Color Tamagotchi Game - Partial Sprite Buffering
// ============================================================

// --- Sprite for character area only (reduces RAM) ---
static const int SPR_W = 180;
static const int SPR_H = 150;
static const int SPR_X = 70;  // screen x offset
static const int SPR_Y = 10;  // screen y offset
TFT_eSprite spr = TFT_eSprite(&M5.Lcd);

// --- Game States ---
enum GameState { STATE_MAIN, STATE_PICKER, STATE_GAMEOVER };
GameState gameState = STATE_MAIN;

// --- Character State ---
int lives = 3;
int missCount = 0;
bool isHungry = false;
uint8_t wantR = 0, wantG = 0, wantB = 0;
unsigned long lastHungerTime = 0;
const unsigned long HUNGER_INTERVAL = 10000; // 10 seconds

// --- Animation ---
unsigned long animTimer = 0;
int bounceOffset = 0;
int bouncePhase = 0;
bool eyesClosed = false;
unsigned long blinkTimer = 0;
unsigned long nextBlinkTime = 3000;

// --- Reaction animation ---
bool showReaction = false;
unsigned long reactionStart = 0;
const unsigned long REACTION_DURATION = 1500;
bool reactionGood = false;

// --- Damage animation ---
bool showDamage = false;
unsigned long damageStart = 0;
const unsigned long DAMAGE_DURATION = 400;
int shakeOffset = 0;

// --- Feeding animation ---
bool showFeeding = false;
unsigned long feedStart = 0;
const unsigned long FEED_DURATION = 600;
uint8_t feedR = 0, feedG = 0, feedB = 0;

// --- HSV Picker State ---
int hue = 0;
int saturation = 100;
int value = 100;
int selectedSlider = 0;

// --- Long press ---
unsigned long btnA_pressTime = 0;
unsigned long btnC_pressTime = 0;
bool btnA_held = false;
bool btnC_held = false;
const unsigned long LONG_PRESS_MS = 300;
const unsigned long REPEAT_MS = 50;
unsigned long lastRepeatA = 0;
unsigned long lastRepeatC = 0;

// --- Picker UI Constants ---
const int PREVIEW_Y = 10;
const int PREVIEW_H = 60;
const int PREVIEW_X = 60;
const int PREVIEW_W = 200;

const int SLIDER_X = 20;
const int SLIDER_W = 280;
const int SLIDER_H = 24;
const int SLIDER_Y_START = 90;
const int SLIDER_GAP = 36;

// --- Picker prev state ---
int prevHue = -1;
int prevSaturation = -1;
int prevValue = -1;
int prevSelectedSlider = -1;

// --- Main screen UI state ---
int prevLives = -1;
bool prevIsHungry = false;
bool mainStaticDirty = true;

// ============================================================
// HSV to RGB conversion
// ============================================================
void hsvToRgb(int h, int s, int v, uint8_t &r, uint8_t &g, uint8_t &b) {
  float fs = s / 100.0f;
  float fv = v / 100.0f;
  float c = fv * fs;
  float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
  float m = fv - c;

  float rf, gf, bf;
  if (h < 60)       { rf = c; gf = x; bf = 0; }
  else if (h < 120) { rf = x; gf = c; bf = 0; }
  else if (h < 180) { rf = 0; gf = c; bf = x; }
  else if (h < 240) { rf = 0; gf = x; bf = c; }
  else if (h < 300) { rf = x; gf = 0; bf = c; }
  else              { rf = c; gf = 0; bf = x; }

  r = (uint8_t)((rf + m) * 255);
  g = (uint8_t)((gf + m) * 255);
  b = (uint8_t)((bf + m) * 255);
}

uint16_t hsvToRgb565(int h, int s, int v) {
  uint8_t r, g, b;
  hsvToRgb(h, s, v, r, g, b);
  return M5.Lcd.color565(r, g, b);
}

uint16_t rgb888to565(uint8_t r, uint8_t g, uint8_t b) {
  return M5.Lcd.color565(r, g, b);
}

// ============================================================
// Sound effects (using M5.Speaker beep)
// ============================================================
void soundPipo() {
  M5.Speaker.tone(1200, 40);
  delay(50);
  M5.Speaker.tone(800, 40);
}

void soundGood() {
  M5.Speaker.tone(880, 30);
  delay(40);
  M5.Speaker.tone(1100, 30);
  delay(40);
  M5.Speaker.tone(1320, 50);
}

void soundBad() {
  M5.Speaker.tone(400, 50);
  delay(60);
  M5.Speaker.tone(250, 100);
}

void soundHungry() {
  M5.Speaker.tone(1000, 25);
}

void soundGameOver() {
  M5.Speaker.tone(500, 75);
  delay(90);
  M5.Speaker.tone(400, 75);
  delay(90);
  M5.Speaker.tone(300, 150);
}

// ============================================================
// Generate random wanted color
// ============================================================
void generateWantedColor() {
  wantR = random(0, 256);
  wantG = random(0, 256);
  wantB = random(0, 256);
  isHungry = true;
  soundHungry();
}

// ============================================================
// Calculate color distance
// ============================================================
float colorDistance(uint8_t r1, uint8_t g1, uint8_t b1,
                   uint8_t r2, uint8_t g2, uint8_t b2) {
  float dr = (float)r1 - r2;
  float dg = (float)g1 - g2;
  float db = (float)b1 - b2;
  return sqrtf(dr * dr + dg * dg + db * db);
}

// ============================================================
// Draw Character to sprite (coordinates relative to sprite)
// ============================================================
void drawCharacterSpr(int cx, int cy) {
  uint16_t bodyColor = rgb888to565(0x2B, 0xBC, 0xFF);
  int bw = 66, bh = 46;
  int bx = cx - bw / 2;
  int by = cy - bh / 2;
  spr.fillRoundRect(bx, by, bw, bh, 6, bodyColor);

  int footW = 12, footH = 8;
  int footY = by + bh;
  spr.fillRoundRect(bx + 10, footY, footW, footH, 3, bodyColor);
  spr.fillRoundRect(bx + bw - 10 - footW, footY, footW, footH, 3, bodyColor);

  if (!eyesClosed) {
    int eyeW = 5, eyeH = 14;
    int eyeY = by + 12;
    spr.fillRect(cx - 12, eyeY, eyeW, eyeH, TFT_BLACK);
    spr.fillRect(cx + 7, eyeY, eyeW, eyeH, TFT_BLACK);
  } else {
    int eyeY = by + 18;
    spr.drawFastHLine(cx - 14, eyeY, 8, TFT_BLACK);
    spr.drawFastHLine(cx + 6, eyeY, 8, TFT_BLACK);
  }
}

// ============================================================
// Draw speech bubble to sprite (coordinates relative to sprite)
// ============================================================
void drawBubbleSpr(int cx, int cy) {
  if (!isHungry) return;

  int bubbleW = 120, bubbleH = 40;
  int bx = cx - bubbleW / 2;
  int by = cy - 75 + bounceOffset;

  spr.fillRoundRect(bx, by, bubbleW, bubbleH, 8, TFT_WHITE);
  spr.fillTriangle(cx - 6, by + bubbleH, cx + 6, by + bubbleH,
                    cx, by + bubbleH + 10, TFT_WHITE);

  int swatchSize = 20;
  int swatchX = bx + 8;
  int swatchY = by + (bubbleH - swatchSize) / 2;
  uint16_t wantColor565 = rgb888to565(wantR, wantG, wantB);
  spr.fillRect(swatchX, swatchY, swatchSize, swatchSize, wantColor565);
  spr.drawRect(swatchX, swatchY, swatchSize, swatchSize, TFT_DARKGREY);

  char hex[10];
  snprintf(hex, sizeof(hex), "#%02X%02X%02X", wantR, wantG, wantB);
  spr.setTextSize(2);
  spr.setTextColor(TFT_BLACK);
  spr.setCursor(swatchX + swatchSize + 6, by + (bubbleH - 14) / 2);
  spr.print(hex);
}

// ============================================================
// Draw reaction to sprite
// ============================================================
// Draw reaction directly to LCD (below sprite area)
void drawReactionLcd() {
  int y = 168;
  M5.Lcd.fillRect(80, y - 2, 160, 28, TFT_BLACK);
  if (!showReaction) return;
  M5.Lcd.setTextSize(3);
  if (reactionGood) {
    M5.Lcd.setTextColor(TFT_GREEN, TFT_BLACK);
    M5.Lcd.setCursor(124, y);
    M5.Lcd.print("GOOD!");
  } else {
    M5.Lcd.setTextColor(TFT_RED, TFT_BLACK);
    M5.Lcd.setCursor(130, y);
    M5.Lcd.print("BAD!");
  }
}

// ============================================================
// Draw lives directly to LCD
// ============================================================
void drawLives() {
  int startX = 10;
  int y = 200;
  M5.Lcd.fillRect(0, y - 2, 120, 22, TFT_BLACK);
  for (int i = 0; i < 3; i++) {
    int hx = startX + i * 22;
    if (i < lives) {
      uint16_t heartColor = rgb888to565(0xFF, 0x40, 0x60);
      M5.Lcd.fillCircle(hx + 5, y + 5, 5, heartColor);
      M5.Lcd.fillCircle(hx + 13, y + 5, 5, heartColor);
      M5.Lcd.fillTriangle(hx, y + 7, hx + 18, y + 7, hx + 9, y + 17, heartColor);
    } else {
      M5.Lcd.drawCircle(hx + 5, y + 5, 5, TFT_DARKGREY);
      M5.Lcd.drawCircle(hx + 13, y + 5, 5, TFT_DARKGREY);
      M5.Lcd.drawTriangle(hx, y + 7, hx + 18, y + 7, hx + 9, y + 17, TFT_DARKGREY);
    }
  }
}

// ============================================================
// Draw main screen button labels directly to LCD
// ============================================================
void drawMainButtons() {
  int y = 226;
  M5.Lcd.fillRect(0, y - 2, 320, 16, TFT_BLACK);
  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
  M5.Lcd.setCursor(45, y);
  M5.Lcd.print("[  ]");

  M5.Lcd.setTextColor(isHungry ? TFT_CYAN : TFT_DARKGREY, TFT_BLACK);
  M5.Lcd.setCursor(135, y);
  M5.Lcd.print("[esa]");

  M5.Lcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
  M5.Lcd.setCursor(245, y);
  M5.Lcd.print("[  ]");
}

// ============================================================
// Draw main screen: sprite for animated area, LCD for static
// ============================================================
void drawMainScreen() {
  // Static parts: only redraw when changed
  if (mainStaticDirty) {
    M5.Lcd.fillScreen(TFT_BLACK);
    drawLives();
    drawMainButtons();
    if (showReaction) drawReactionLcd();
    mainStaticDirty = false;
    prevLives = lives;
    prevIsHungry = isHungry;
  }
  if (prevLives != lives) {
    drawLives();
    prevLives = lives;
  }
  if (prevIsHungry != isHungry) {
    drawMainButtons();
    prevIsHungry = isHungry;
  }

  // Animated part: character + bubble + reaction via sprite
  // Sprite center coords (relative to sprite)
  int scx = SPR_W / 2;    // 90
  int scy = 100;           // character center in sprite

  spr.fillSprite(TFT_BLACK);
  drawBubbleSpr(scx, scy + bounceOffset);

  // During damage, flash character red/white
  if (showDamage) {
    unsigned long elapsed = millis() - damageStart;
    int flashPhase = (elapsed / 80) % 2;
    if (flashPhase == 1) {
      // Draw character in red tint
      uint16_t dmgColor = rgb888to565(0xFF, 0x40, 0x40);
      int bw = 66, bh = 46;
      int bx = scx - bw / 2;
      int by = (scy + bounceOffset) - bh / 2;
      spr.fillRoundRect(bx, by, bw, bh, 6, dmgColor);
      int footY = by + bh;
      spr.fillRoundRect(bx + 10, footY, 12, 8, 3, dmgColor);
      spr.fillRoundRect(bx + bw - 22, footY, 12, 8, 3, dmgColor);
    } else {
      drawCharacterSpr(scx, scy + bounceOffset);
    }
  } else {
    drawCharacterSpr(scx, scy + bounceOffset);
  }

  // Falling food animation in sprite
  if (showFeeding) {
    unsigned long elapsed = millis() - feedStart;
    float t = (float)elapsed / FEED_DURATION;
    if (t > 1.0f) t = 1.0f;
    // Food drops from top to character mouth (eased with t*t for acceleration)
    int foodStartY = 5;
    int foodEndY = scy + bounceOffset - 10;
    int foodY = foodStartY + (int)((foodEndY - foodStartY) * t * t);
    int foodSize = 14;
    uint16_t foodColor = rgb888to565(feedR, feedG, feedB);
    spr.fillRoundRect(scx - foodSize / 2, foodY - foodSize / 2, foodSize, foodSize, 4, foodColor);
    spr.drawRoundRect(scx - foodSize / 2, foodY - foodSize / 2, foodSize, foodSize, 4, TFT_WHITE);
  }

  // "I'm hungry!" text in sprite
  if (isHungry && !showReaction && !showFeeding) {
    spr.setTextSize(2);
    spr.setTextColor(TFT_YELLOW);
    spr.setCursor(scx - 66, scy + 30);
    spr.print("I'm hungry!");
  }

  // Push sprite with shake offset
  spr.pushSprite(SPR_X + shakeOffset, SPR_Y);
  // Clear shake residue on sides
  if (shakeOffset != 0) {
    if (shakeOffset > 0) {
      M5.Lcd.fillRect(SPR_X, SPR_Y, shakeOffset, SPR_H, TFT_BLACK);
    } else {
      M5.Lcd.fillRect(SPR_X + SPR_W + shakeOffset, SPR_Y, -shakeOffset, SPR_H, TFT_BLACK);
    }
  }

  // Reaction text below sprite (direct LCD)
  static bool prevShowReaction = false;
  if (showReaction != prevShowReaction) {
    drawReactionLcd();
    prevShowReaction = showReaction;
  }
}

// ============================================================
// Picker drawing functions (direct to LCD, no flicker issue)
// ============================================================
void drawPickerPreview() {
  uint16_t color = hsvToRgb565(hue, saturation, value);
  M5.Lcd.fillRoundRect(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, 8, color);
  M5.Lcd.drawRoundRect(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, 8, TFT_WHITE);

  uint16_t targetColor = rgb888to565(wantR, wantG, wantB);
  M5.Lcd.fillRect(PREVIEW_X + 4, PREVIEW_Y + 4, 24, 24, targetColor);
  M5.Lcd.drawRect(PREVIEW_X + 4, PREVIEW_Y + 4, 24, 24, TFT_WHITE);

  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Lcd.setCursor(PREVIEW_X + 4, PREVIEW_Y + 30);
  M5.Lcd.print("target");
}

void drawSlider(int index, const char* label, int val, int maxVal) {
  int y = SLIDER_Y_START + index * SLIDER_GAP;
  bool selected = (index == selectedSlider);

  M5.Lcd.fillRect(0, y - 4, 320, SLIDER_H + 8, TFT_BLACK);

  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(selected ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
  M5.Lcd.setCursor(2, y + 4);
  M5.Lcd.print(label);

  for (int x = 0; x < SLIDER_W; x++) {
    int mapped = (int)((float)x / SLIDER_W * maxVal);
    uint16_t color;
    if (index == 0) color = hsvToRgb565(mapped, saturation, value);
    else if (index == 1) color = hsvToRgb565(hue, mapped, value);
    else color = hsvToRgb565(hue, saturation, mapped);
    M5.Lcd.drawFastVLine(SLIDER_X + x, y, SLIDER_H, color);
  }

  uint16_t borderColor = selected ? TFT_YELLOW : TFT_DARKGREY;
  M5.Lcd.drawRect(SLIDER_X - 1, y - 1, SLIDER_W + 2, SLIDER_H + 2, borderColor);

  int thumbX = SLIDER_X + (int)((float)val / maxVal * SLIDER_W);
  if (thumbX > SLIDER_X + SLIDER_W - 1) thumbX = SLIDER_X + SLIDER_W - 1;
  M5.Lcd.fillTriangle(thumbX - 4, y - 3, thumbX + 4, y - 3, thumbX, y + 1, TFT_WHITE);
  M5.Lcd.drawFastVLine(thumbX, y, SLIDER_H, TFT_WHITE);
  M5.Lcd.fillTriangle(thumbX - 4, y + SLIDER_H + 2, thumbX + 4, y + SLIDER_H + 2, thumbX, y + SLIDER_H - 2, TFT_WHITE);

  char buf[8];
  snprintf(buf, sizeof(buf), "%3d", val);
  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(selected ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
  M5.Lcd.setCursor(SLIDER_X + SLIDER_W + 6, y + 4);
  M5.Lcd.print(buf);
}

void drawPickerButtons() {
  int y = 225;
  M5.Lcd.fillRect(0, y - 2, 320, 16, TFT_BLACK);
  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(TFT_CYAN, TFT_BLACK);
  M5.Lcd.setCursor(40, y);
  M5.Lcd.print("[-]");

  const char* sliderNames[] = {"H", "S", "V"};
  char midLabel[20];
  snprintf(midLabel, sizeof(midLabel), "[%s] hold:OK", sliderNames[selectedSlider]);
  M5.Lcd.setCursor(115, y);
  M5.Lcd.print(midLabel);

  M5.Lcd.setCursor(250, y);
  M5.Lcd.print("[+]");
}

void drawPickerScreen() {
  M5.Lcd.fillScreen(TFT_BLACK);
  drawPickerPreview();
  drawSlider(0, "H", hue, 359);
  drawSlider(1, "S", saturation, 100);
  drawSlider(2, "V", value, 100);
  drawPickerButtons();
}

void updatePickerScreen() {
  drawPickerPreview();
  drawSlider(0, "H", hue, 359);
  drawSlider(1, "S", saturation, 100);
  drawSlider(2, "V", value, 100);
  drawPickerButtons();
}

// ============================================================
// Game Over screen (direct to LCD, static)
// ============================================================
void drawGameOverScreen() {
  M5.Lcd.fillScreen(TFT_BLACK);

  int cx = 160, cy = 90;
  uint16_t grayColor = rgb888to565(0x80, 0x80, 0x80);
  int bw = 66, bh = 46;
  int bx = cx - bw / 2;
  int by = cy - bh / 2;
  M5.Lcd.fillRoundRect(bx, by, bw, bh, 6, grayColor);

  int eyeY = by + 14;
  M5.Lcd.drawLine(cx - 14, eyeY - 4, cx - 6, eyeY + 4, TFT_BLACK);
  M5.Lcd.drawLine(cx - 14, eyeY + 4, cx - 6, eyeY - 4, TFT_BLACK);
  M5.Lcd.drawLine(cx + 6, eyeY - 4, cx + 14, eyeY + 4, TFT_BLACK);
  M5.Lcd.drawLine(cx + 6, eyeY + 4, cx + 14, eyeY - 4, TFT_BLACK);

  int footY = by + bh;
  M5.Lcd.fillRoundRect(bx + 10, footY, 12, 8, 3, grayColor);
  M5.Lcd.fillRoundRect(bx + bw - 22, footY, 12, 8, 3, grayColor);

  M5.Lcd.setTextSize(3);
  M5.Lcd.setTextColor(TFT_RED);
  M5.Lcd.setCursor(79, 150);
  M5.Lcd.print("GAME OVER");

  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(TFT_CYAN, TFT_BLACK);
  M5.Lcd.setCursor(115, 226);
  M5.Lcd.print("[BtnB] retry");
}

// ============================================================
// Picker helpers
// ============================================================
int getStep() {
  if (selectedSlider == 0) return 5;
  return 2;
}

int getMaxVal() {
  if (selectedSlider == 0) return 359;
  return 100;
}

int* getCurrentVal() {
  if (selectedSlider == 0) return &hue;
  if (selectedSlider == 1) return &saturation;
  return &value;
}

void adjustValue(int delta) {
  int* val = getCurrentVal();
  int step = getStep();
  int maxV = getMaxVal();
  *val += delta * step;
  if (selectedSlider == 0) {
    if (*val < 0) *val += 360;
    if (*val >= 360) *val -= 360;
  } else {
    if (*val < 0) *val = 0;
    if (*val > maxV) *val = maxV;
  }
}

// ============================================================
// Reset game
// ============================================================
void resetGame() {
  lives = 3;
  missCount = 0;
  isHungry = false;
  showReaction = false;
  lastHungerTime = millis();
  hue = 0;
  saturation = 100;
  value = 100;
  selectedSlider = 0;
  mainStaticDirty = true;
  gameState = STATE_MAIN;
}

// ============================================================
// Start feeding animation (called from picker confirm)
// ============================================================
void startFeeding() {
  hsvToRgb(hue, saturation, value, feedR, feedG, feedB);
  showFeeding = true;
  feedStart = millis();
  mainStaticDirty = true;
  gameState = STATE_MAIN;
  soundPipo();
}

// ============================================================
// Judge color match (called after feeding animation ends)
// ============================================================
void judgeColor() {
  float dist = colorDistance(feedR, feedG, feedB, wantR, wantG, wantB);

  const float GOOD_THRESHOLD = 150.0f;

  showReaction = true;
  reactionStart = millis();

  if (dist < GOOD_THRESHOLD) {
    reactionGood = true;
    missCount = 0;
    isHungry = false;
    lastHungerTime = millis();
    soundGood();
  } else {
    reactionGood = false;
    showDamage = true;
    damageStart = millis();
    shakeOffset = 0;
    missCount++;
    lives--;
    if (lives <= 0) {
      showReaction = false;
      showDamage = false;
      showFeeding = false;
      shakeOffset = 0;
      gameState = STATE_GAMEOVER;
      drawGameOverScreen();
      soundGameOver();
      return;
    }
    isHungry = false;
    lastHungerTime = millis();
    soundBad();
  }
}

// ============================================================
// Setup
// ============================================================
void setup() {
  M5.begin();
  M5.Power.begin();
  M5.Lcd.fillScreen(TFT_BLACK);
  M5.Lcd.setRotation(1);
  M5.Speaker.setVolume(1); // volume 1/10

  // Create partial sprite for character area only
  spr.setColorDepth(16);
  spr.createSprite(SPR_W, SPR_H);

  randomSeed(analogRead(0) ^ millis());
  resetGame();

  generateWantedColor();
  lastHungerTime = millis();

  drawMainScreen();
}

// ============================================================
// Loop
// ============================================================
void loop() {
  M5.update();
  unsigned long now = millis();

  switch (gameState) {
    case STATE_MAIN: {
      // Hunger timer
      if (!isHungry && (now - lastHungerTime >= HUNGER_INTERVAL)) {
        generateWantedColor();
      }

      // Bounce animation
      if (now - animTimer > 100) {
        animTimer = now;
        const int bounceTable[] = {0, -2, -4, -5, -4, -2, 0, 1, 2, 1};
        bouncePhase = (bouncePhase + 1) % 10;
        bounceOffset = bounceTable[bouncePhase];
      }

      // Blink animation
      if (now - blinkTimer > nextBlinkTime) {
        blinkTimer = now;
        if (!eyesClosed) {
          eyesClosed = true;
          nextBlinkTime = 150;
        } else {
          eyesClosed = false;
          nextBlinkTime = 2000 + random(2000);
        }
      }

      // Reaction timeout
      if (showReaction && (now - reactionStart > REACTION_DURATION)) {
        showReaction = false;
      }

      // Feeding animation complete -> judge
      if (showFeeding) {
        unsigned long elapsed = now - feedStart;
        if (elapsed >= FEED_DURATION) {
          showFeeding = false;
          judgeColor();
          if (gameState != STATE_MAIN) break;
        }
      }

      // Damage shake animation
      if (showDamage) {
        unsigned long elapsed = now - damageStart;
        if (elapsed < DAMAGE_DURATION) {
          const int shakeTable[] = {-4, 4, -3, 3, -2, 2, -1, 1, 0};
          int idx = (elapsed / 50) % 9;
          shakeOffset = shakeTable[idx];
        } else {
          showDamage = false;
          shakeOffset = 0;
        }
      }

      // Button B: enter picker if hungry
      if (M5.BtnB.wasPressed() && isHungry) {
        gameState = STATE_PICKER;
        prevHue = -1;
        hue = 0;
        saturation = 100;
        value = 100;
        selectedSlider = 0;
        drawPickerScreen();
        break;
      }

      drawMainScreen();
      break;
    }

    case STATE_PICKER: {
      bool changed = false;

      // Button A: decrease
      if (M5.BtnA.wasPressed()) {
        adjustValue(-1);
        btnA_pressTime = now;
        btnA_held = false;
        lastRepeatA = now;
        changed = true;
      }
      if (M5.BtnA.isPressed()) {
        if (!btnA_held && (now - btnA_pressTime > LONG_PRESS_MS)) btnA_held = true;
        if (btnA_held && (now - lastRepeatA > REPEAT_MS)) {
          adjustValue(-1);
          lastRepeatA = now;
          changed = true;
        }
      }
      if (M5.BtnA.wasReleased()) btnA_held = false;

      // Button B: short = switch slider, long = confirm
      {
        static unsigned long btnB_pressStart = 0;
        static bool btnB_longHandled = false;
        if (M5.BtnB.wasPressed()) {
          btnB_pressStart = now;
          btnB_longHandled = false;
        }
        if (M5.BtnB.isPressed() && !btnB_longHandled && (now - btnB_pressStart > 500)) {
          btnB_longHandled = true;
          startFeeding();
          break;
        }
        if (M5.BtnB.wasReleased() && !btnB_longHandled) {
          selectedSlider = (selectedSlider + 1) % 3;
          changed = true;
        }
      }

      // Button C: increase
      if (M5.BtnC.wasPressed()) {
        adjustValue(1);
        btnC_pressTime = now;
        btnC_held = false;
        lastRepeatC = now;
        changed = true;
      }
      if (M5.BtnC.isPressed()) {
        if (!btnC_held && (now - btnC_pressTime > LONG_PRESS_MS)) btnC_held = true;
        if (btnC_held && (now - lastRepeatC > REPEAT_MS)) {
          adjustValue(1);
          lastRepeatC = now;
          changed = true;
        }
      }
      if (M5.BtnC.wasReleased()) btnC_held = false;

      if (changed) {
        updatePickerScreen();
        prevHue = hue;
        prevSaturation = saturation;
        prevValue = value;
        prevSelectedSlider = selectedSlider;
      }
      break;
    }

    case STATE_GAMEOVER: {
      if (M5.BtnB.wasPressed()) {
        resetGame();
        generateWantedColor();
        drawMainScreen();
      }
      break;
    }
  }

  delay(16);
}
