#include <M5Stack.h>

// --- HSV State ---
int hue = 0;        // 0-359
int saturation = 100; // 0-100
int value = 100;     // 0-100
int selectedSlider = 0; // 0=H, 1=S, 2=V

// --- UI Constants ---
const int PREVIEW_Y = 10;
const int PREVIEW_H = 70;
const int PREVIEW_X = 60;
const int PREVIEW_W = 200;

const int SLIDER_X = 20;
const int SLIDER_W = 280;
const int SLIDER_H = 24;
const int SLIDER_Y_START = 100;
const int SLIDER_GAP = 36;

const int HEX_Y = 210;
const int LABEL_Y = 225;

// --- Long press ---
unsigned long btnA_pressTime = 0;
unsigned long btnC_pressTime = 0;
bool btnA_held = false;
bool btnC_held = false;
const unsigned long LONG_PRESS_MS = 300;
const unsigned long REPEAT_MS = 50;
unsigned long lastRepeatA = 0;
unsigned long lastRepeatC = 0;

// --- Previous state for partial redraw ---
int prevHue = -1;
int prevSaturation = -1;
int prevValue = -1;
int prevSelectedSlider = -1;

// --- HSV to RGB conversion ---
void hsvToRgb(int h, int s, int v, uint8_t &r, uint8_t &g, uint8_t &b) {
  float fs = s / 100.0f;
  float fv = v / 100.0f;
  float c = fv * fs;
  float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
  float m = fv - c;

  float rf, gf, bf;
  if (h < 60)      { rf = c; gf = x; bf = 0; }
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

// --- Draw Preview Box ---
void drawPreview() {
  uint16_t color = hsvToRgb565(hue, saturation, value);
  M5.Lcd.fillRoundRect(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, 8, color);
  // Border
  M5.Lcd.drawRoundRect(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, 8, TFT_WHITE);
}

// --- Draw a single slider ---
void drawSlider(int index, const char* label, int val, int maxVal) {
  int y = SLIDER_Y_START + index * SLIDER_GAP;
  bool selected = (index == selectedSlider);

  // Clear slider area
  M5.Lcd.fillRect(0, y - 4, 320, SLIDER_H + 8, TFT_BLACK);

  // Label
  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(selected ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
  M5.Lcd.setCursor(2, y + 4);
  M5.Lcd.print(label);

  // Slider background with gradient
  for (int x = 0; x < SLIDER_W; x++) {
    int mapped = (int)((float)x / SLIDER_W * maxVal);
    uint16_t color;
    if (index == 0) {
      // Hue gradient
      color = hsvToRgb565(mapped, saturation, value);
    } else if (index == 1) {
      // Saturation gradient
      color = hsvToRgb565(hue, mapped, value);
    } else {
      // Value gradient
      color = hsvToRgb565(hue, saturation, mapped);
    }
    M5.Lcd.drawFastVLine(SLIDER_X + x, y, SLIDER_H, color);
  }

  // Slider border
  uint16_t borderColor = selected ? TFT_YELLOW : TFT_DARKGREY;
  M5.Lcd.drawRect(SLIDER_X - 1, y - 1, SLIDER_W + 2, SLIDER_H + 2, borderColor);

  // Thumb indicator
  int thumbX = SLIDER_X + (int)((float)val / maxVal * SLIDER_W);
  if (thumbX > SLIDER_X + SLIDER_W - 1) thumbX = SLIDER_X + SLIDER_W - 1;
  // Draw triangle thumb
  M5.Lcd.fillTriangle(thumbX - 4, y - 3, thumbX + 4, y - 3, thumbX, y + 1, TFT_WHITE);
  M5.Lcd.drawFastVLine(thumbX, y, SLIDER_H, TFT_WHITE);
  M5.Lcd.fillTriangle(thumbX - 4, y + SLIDER_H + 2, thumbX + 4, y + SLIDER_H + 2, thumbX, y + SLIDER_H - 2, TFT_WHITE);

  // Value text on right
  char buf[8];
  snprintf(buf, sizeof(buf), "%3d", val);
  M5.Lcd.setTextSize(1);
  M5.Lcd.setTextColor(selected ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
  M5.Lcd.setCursor(SLIDER_X + SLIDER_W + 6, y + 4);
  M5.Lcd.print(buf);
}

// --- Draw HEX color code ---
void drawHexCode() {
  uint8_t r, g, b;
  hsvToRgb(hue, saturation, value, r, g, b);
  char hex[10];
  snprintf(hex, sizeof(hex), "#%02X%02X%02X", r, g, b);

  M5.Lcd.fillRect(0, HEX_Y - 2, 320, 16, TFT_BLACK);
  M5.Lcd.setTextSize(2);
  M5.Lcd.setTextColor(TFT_WHITE, TFT_BLACK);
  int textW = strlen(hex) * 12; // approx width
  M5.Lcd.setCursor((320 - textW) / 2, HEX_Y - 2);
  M5.Lcd.print(hex);
}

// --- Draw button labels ---
void drawButtonLabels() {
  M5.Lcd.setTextSize(1);

  M5.Lcd.fillRect(0, LABEL_Y, 320, 15, TFT_BLACK);

  M5.Lcd.setTextColor(TFT_CYAN, TFT_BLACK);
  M5.Lcd.setCursor(40, LABEL_Y);
  M5.Lcd.print("[-]");

  const char* sliderNames[] = {"H", "S", "V"};
  char midLabel[16];
  snprintf(midLabel, sizeof(midLabel), "[%s>%s]",
    sliderNames[selectedSlider],
    sliderNames[(selectedSlider + 1) % 3]);
  M5.Lcd.setCursor(140, LABEL_Y);
  M5.Lcd.print(midLabel);

  M5.Lcd.setCursor(250, LABEL_Y);
  M5.Lcd.print("[+]");
}

// --- Full redraw ---
void drawAll() {
  drawPreview();
  drawSlider(0, "H", hue, 359);
  drawSlider(1, "S", saturation, 100);
  drawSlider(2, "V", value, 100);
  drawHexCode();
  drawButtonLabels();
}

// --- Get step size for current slider ---
int getStep() {
  if (selectedSlider == 0) return 5; // Hue: step 5
  return 2; // S/V: step 2
}

// --- Get max value for current slider ---
int getMaxVal() {
  if (selectedSlider == 0) return 359;
  return 100;
}

// --- Get current slider value pointer ---
int* getCurrentVal() {
  if (selectedSlider == 0) return &hue;
  if (selectedSlider == 1) return &saturation;
  return &value;
}

// --- Adjust current slider ---
void adjustValue(int delta) {
  int* val = getCurrentVal();
  int step = getStep();
  int maxV = getMaxVal();

  *val += delta * step;
  if (selectedSlider == 0) {
    // Hue wraps
    if (*val < 0) *val += 360;
    if (*val >= 360) *val -= 360;
  } else {
    if (*val < 0) *val = 0;
    if (*val > maxV) *val = maxV;
  }
}

// --- Check if redraw needed ---
bool needsRedraw() {
  return hue != prevHue || saturation != prevSaturation ||
         value != prevValue || selectedSlider != prevSelectedSlider;
}

void setup() {
  M5.begin();
  M5.Power.begin();
  M5.Lcd.fillScreen(TFT_BLACK);
  M5.Lcd.setRotation(1);

  drawAll();

  prevHue = hue;
  prevSaturation = saturation;
  prevValue = value;
  prevSelectedSlider = selectedSlider;
}

void loop() {
  M5.update();
  unsigned long now = millis();

  // --- Button A: decrease ---
  if (M5.BtnA.wasPressed()) {
    adjustValue(-1);
    btnA_pressTime = now;
    btnA_held = false;
    lastRepeatA = now;
  }
  if (M5.BtnA.isPressed()) {
    if (!btnA_held && (now - btnA_pressTime > LONG_PRESS_MS)) {
      btnA_held = true;
    }
    if (btnA_held && (now - lastRepeatA > REPEAT_MS)) {
      adjustValue(-1);
      lastRepeatA = now;
    }
  }
  if (M5.BtnA.wasReleased()) {
    btnA_held = false;
  }

  // --- Button B: switch slider ---
  if (M5.BtnB.wasPressed()) {
    selectedSlider = (selectedSlider + 1) % 3;
  }

  // --- Button C: increase ---
  if (M5.BtnC.wasPressed()) {
    adjustValue(1);
    btnC_pressTime = now;
    btnC_held = false;
    lastRepeatC = now;
  }
  if (M5.BtnC.isPressed()) {
    if (!btnC_held && (now - btnC_pressTime > LONG_PRESS_MS)) {
      btnC_held = true;
    }
    if (btnC_held && (now - lastRepeatC > REPEAT_MS)) {
      adjustValue(1);
      lastRepeatC = now;
    }
  }
  if (M5.BtnC.wasReleased()) {
    btnC_held = false;
  }

  // --- Redraw if changed ---
  if (needsRedraw()) {
    drawAll();
    prevHue = hue;
    prevSaturation = saturation;
    prevValue = value;
    prevSelectedSlider = selectedSlider;
  }

  delay(10);
}
