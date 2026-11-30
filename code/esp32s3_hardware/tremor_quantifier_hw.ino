#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "tremor_dsp.h"  // shared DSP pipeline (needs arduinoFFT v2.x)

// ---------- OLED Display ----------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ---------- ESP32-S3 Pin Definitions ----------
#define SDA_PIN 8
#define SCL_PIN 9
#define RED_LED_PIN 4     // Tremor detected (4.0 - 6.0 Hz)
#define GREEN_LED_PIN 5   // Normal state (outside 4.0 - 6.0 Hz)

// ---------- IMU Sensor (MPU-6050 / MPU-6500 / Clones) ----------
#define MPU_ADDR 0x68
#define REG_CONFIG       0x1A
#define REG_ACCEL_CONFIG 0x1C
#define REG_ACCEL_CFG2   0x1D
#define REG_ACCEL_XOUT_H 0x3B
#define REG_PWR_MGMT_1   0x6B
#define REG_WHO_AM_I     0x75

const float ACCEL_LSB_PER_G = 16384.0;  // ±2g range
const float G_TO_MS2 = 9.80665;

// ---------- Tremor analysis ----------
float bufX[tremor::SAMPLES], bufY[tremor::SAMPLES], bufZ[tremor::SAMPLES];
tremor::Analyzer analyzer;

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

int readReg(uint8_t reg) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

bool readAccel(float &ax, float &ay, float &az) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(REG_ACCEL_XOUT_H);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)6) != 6) return false;
  int16_t x = (Wire.read() << 8) | Wire.read();
  int16_t y = (Wire.read() << 8) | Wire.read();
  int16_t z = (Wire.read() << 8) | Wire.read();
  const float k = G_TO_MS2 / ACCEL_LSB_PER_G;
  ax = x * k; ay = y * k; az = z * k;
  return true;
}

void showMessage(const char *l1, const char *l2 = "") {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println(l1);
  display.println(l2);
  display.display();
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(RED_LED_PIN, OUTPUT);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  Wire.setTimeOut(50);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;) delay(10);
  }
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  showMessage("Tremor Quantifier", "Init sensor...");

  if (!writeReg(REG_PWR_MGMT_1, 0x00)) {
    Serial.println("Sensor not responding at 0x68");
    showMessage("Sensor error!", "Check wiring");
    while (1) delay(10);
  }
  delay(100);

  int who = readReg(REG_WHO_AM_I);
  Serial.print("WHO_AM_I = 0x");
  Serial.println(who, HEX);

  writeReg(REG_ACCEL_CONFIG, 0x00);  // ±2g range
  writeReg(REG_CONFIG, 0x04);        // DLPF ~21 Hz
  writeReg(REG_ACCEL_CFG2, 0x04);    // DLPF for MPU-6500 compatibility

  float x, y, z;
  if (!readAccel(x, y, z)) {
    Serial.println("Accel read failed");
    showMessage("Sensor error!", "Read failed");
    while (1) delay(10);
  }

  char buf[22];
  snprintf(buf, sizeof(buf), "WHO_AM_I: 0x%02X", who);
  showMessage("Sensor OK", buf);
  delay(1500);
}

void loop() {
  // 1. Collect 128 samples per axis at a strict 50 Hz sampling rate
  uint32_t next = micros();
  float ax = 0, ay = 0, az = 0;
  for (uint16_t i = 0; i < tremor::SAMPLES; i++) {
    while ((int32_t)(micros() - next) < 0) { }
    next += tremor::SAMPLE_PERIOD_US;

    // On a failed I2C read keep the previous sample instead of inserting a
    // zero spike into the spectrum.
    float x, y, z;
    if (readAccel(x, y, z)) { ax = x; ay = y; az = z; }
    bufX[i] = ax;
    bufY[i] = ay;
    bufZ[i] = az;
  }

  // 2. Per-axis gravity removal, FFT, band-limited peak search, threshold, EMA
  tremor::Result r = analyzer.process(bufX, bufY, bufZ);

  // 3. Tremor band (4.0 - 6.0 Hz) -> Red LED, otherwise Green LED
  digitalWrite(RED_LED_PIN, r.tremor ? HIGH : LOW);
  digitalWrite(GREEN_LED_PIN, r.tremor ? LOW : HIGH);

  Serial.printf("Freq: %.2f Hz (raw %.2f, amp %.3f), tremor: %d\n",
                r.shownFreq, r.rawFreq, r.amplitude, r.tremor);

  // 4. Update OLED display
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("Tremor Quantifier");
  display.setCursor(0, 20);
  display.print("Freq: ");
  display.print(r.shownFreq, 1);
  display.println(" Hz");
  display.setCursor(0, 44);
  display.print(r.tremor ? "TREMOR DETECTED!" : "Status: Normal");
  display.display();
}
