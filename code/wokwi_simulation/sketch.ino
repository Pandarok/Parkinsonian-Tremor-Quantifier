#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_SSD1306.h>
#include "tremor_dsp.h"  // shared DSP pipeline (needs arduinoFFT v2.x)

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

Adafruit_MPU6050 mpu;


float bufX[tremor::SAMPLES], bufY[tremor::SAMPLES], bufZ[tremor::SAMPLES];
tremor::Analyzer analyzer;

const int GREEN_LED_PIN = 25; 
const int RED_LED_PIN = 26;   

void setup() {
  Serial.begin(115200);

  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(RED_LED_PIN, OUTPUT);

  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    for(;;);
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.print("System Initializing...");
  display.display();

  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 chip");
    display.setCursor(0, 20);
    display.print("MPU6050 Error!");
    display.display();
    while (1) { delay(10); }
  }

  mpu.setAccelerometerRange(MPU6050_RANGE_2_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  delay(1000);
  display.clearDisplay();
}

void loop() {
  // 1. Collect 128 samples per axis at a strict 50 Hz sampling rate
  uint32_t next = micros();
  for (uint16_t i = 0; i < tremor::SAMPLES; i++) {
    while ((int32_t)(micros() - next) < 0) { }
    next += tremor::SAMPLE_PERIOD_US;

    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    bufX[i] = a.acceleration.x;
    bufY[i] = a.acceleration.y;
    bufZ[i] = a.acceleration.z;
  }

  // 2. Per-axis gravity removal, FFT, band-limited peak search, threshold, EMA
  tremor::Result r = analyzer.process(bufX, bufY, bufZ);
  bool tremorDetected = r.tremor;

  if (tremorDetected) {
    digitalWrite(RED_LED_PIN, HIGH);
    digitalWrite(GREEN_LED_PIN, LOW);
  } else {
    digitalWrite(RED_LED_PIN, LOW);
    digitalWrite(GREEN_LED_PIN, HIGH);
  }

  Serial.printf("Freq: %.2f Hz (raw %.2f, amp %.3f), tremor: %d\n",
                r.shownFreq, r.rawFreq, r.amplitude, tremorDetected);

  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("Tremor Quantifier");

  display.setCursor(0, 20);
  display.print("Freq: ");
  display.print(r.shownFreq, 1);
  display.println(" Hz");

  display.setCursor(0, 40);
  if (tremorDetected) {
    display.print("Status: TREMOR DETECTED");
  } else {
    display.print("Status: Normal");
  }

  display.display();
}
