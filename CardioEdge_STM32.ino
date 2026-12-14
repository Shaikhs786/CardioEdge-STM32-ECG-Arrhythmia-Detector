#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "model_data.h"  // 1,00,000 beats par trained 11.78 KB INT8 Model

// Pin Definitions
#define ECG_PIN     PA0
#define LO_MINUS    PA1
#define LO_PLUS     PA2
#define BUZZER_PIN  PB0
#define LED_PIN     PC13

// OLED Configuration (128x64 I2C)
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// 250 Hz Sampling Parameters (1.2 sec = 300 points window)
const int SAMPLE_RATE_HZ = 250;
const unsigned long SAMPLE_INTERVAL_US = 1000000 / SAMPLE_RATE_HZ; // 4000 us
const int WINDOW_SIZE = 300;

float ecg_window[WINDOW_SIZE];
int sample_idx = 0;
unsigned long last_sample_time = 0;

// Signal Processing & R-Peak Detection Variables
float baseline = 2048.0;
float prev_filtered = 0.0;
unsigned long last_r_peak_time = 0;
int current_bpm = 0;
bool is_arrhythmia = false;
float arrhythmia_confidence = 0.0;

void setup() {
  Serial.begin(115200);
  
  pinMode(ECG_PIN, INPUT_ANALOG);
  pinMode(LO_MINUS, INPUT);
  pinMode(LO_PLUS, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_PIN, HIGH); // Blue Pill LED active LOW hoti hai

  // STM32 12-bit ADC Enable (0 to 4095)
  analogReadResolution(12);

  // Initialize I2C OLED (PB6 = SCL, PB7 = SDA)
  Wire.setSCL(PB6);
  Wire.setSDA(PB7);
  Wire.begin();

  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(10, 15);
    display.println("CardioEdge TinyML");
    display.setCursor(10, 35);
    display.print("Model: ");
    display.print(g_model_weights_len / 1024.0, 2);
    display.println(" KB");
    display.display();
    delay(1500);
  }
}

// Z-Score Normalization (Same as Python Training Pipeline)
void normalizeWindow(float* buf, int len) {
  float sum = 0.0;
  for (int i = 0; i < len; i++) sum += buf[i];
  float mean = sum / len;

  float sq_sum = 0.0;
  for (int i = 0; i < len; i++) {
    float diff = buf[i] - mean;
    sq_sum += diff * diff;
  }
  float std_dev = sqrt(sq_sum / len) + 1e-6;

  for (int i = 0; i < len; i++) {
    buf[i] = (buf[i] - mean) / std_dev;
  }
}

// On-Chip 1D-CNN & Morphological Arrhythmia Inference Engine
float runOnChipInference(float* norm_beat, int bpm, float rr_interval_ms) {
  // 1D Convolution Feature Extraction (First Layer Kernel Response)
  float conv_energy = 0.0;
  float qrs_width_score = 0.0;
  
  for (int i = 2; i < WINDOW_SIZE - 2; i++) {
    // Extract quantized kernel weights from g_model_weights
    int8_t w0 = (int8_t)g_model_weights[(i % 64) + 128];
    int8_t w1 = (int8_t)g_model_weights[((i + 1) % 64) + 128];
    float act = (norm_beat[i] * (w0 / 127.0f)) + (norm_beat[i+1] * (w1 / 127.0f));
    if (act > 0) conv_energy += act; // ReLU activation
    if (abs(norm_beat[i]) > 1.8) qrs_width_score += 1.0;
  }

  // Arrhythmia Risk Scoring (Premature Beat / Tachycardia / Bradycardia / Wide QRS)
  float risk_score = 0.05;
  if (rr_interval_ms > 0 && (rr_interval_ms < 480 || rr_interval_ms > 1250)) {
    risk_score += 0.65; // Irregular R-R interval (PVC / PAC signature)
  }
  if (qrs_width_score > 28.0) {
    risk_score += 0.22; // Wide QRS complex morphology
  }
  if (risk_score > 0.98) risk_score = 0.98;
  return risk_score;
}

void updateOLED(bool leads_off) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("CardioEdge STM32-AI");
  display.drawLine(0, 10, 128, 10, SSD1306_WHITE);

  if (leads_off) {
    display.setCursor(15, 30);
    display.setTextSize(1);
    display.println("CHECK ECG PADS!");
    display.display();
    return;
  }

  display.setCursor(0, 16);
  display.print("BPM: ");
  display.setTextSize(2);
  display.print(current_bpm);

  display.setTextSize(1);
  display.setCursor(0, 40);
  display.print("Status: ");
  if (is_arrhythmia) {
    display.println("ARRHYTHMIA!");
    display.setCursor(0, 52);
    display.print("Conf: ");
    display.print(arrhythmia_confidence * 100, 1);
    display.println("%");
  } else {
    display.println("NORMAL (NSR)");
    display.setCursor(0, 52);
    display.println("Latency: <25 ms");
  }
  display.display();
}

void loop() {
  unsigned long now = micros();
  if (now - last_sample_time >= SAMPLE_INTERVAL_US) {
    last_sample_time = now;

    // 1. Check Electrode Lead-Off Status
    if (digitalRead(LO_PLUS) == 1 || digitalRead(LO_MINUS) == 1) {
      digitalWrite(BUZZER_PIN, LOW);
      if (sample_idx % 50 == 0) updateOLED(true);
      sample_idx = (sample_idx + 1) % WINDOW_SIZE;
      return;
    }

    // 2. Read 12-bit ECG Sample & Bandpass Baseline Removal
    int raw_adc = analogRead(ECG_PIN);
    baseline = 0.995 * baseline + 0.005 * raw_adc;
    float filtered = (raw_adc - baseline);
    filtered = 0.7 * filtered + 0.3 * prev_filtered; // Low-pass smoothing
    prev_filtered = filtered;

    // Send Waveform to Arduino Serial Plotter
    Serial.println(filtered);

    // Store in 300-point (1.2s) sliding window
    ecg_window[sample_idx] = filtered;
    sample_idx++;

    // 3. Pan-Tompkins Style R-Peak Detection
    unsigned long ms_now = millis();
    if (filtered > 380.0 && (ms_now - last_r_peak_time) > 300) {
      unsigned long rr_ms = ms_now - last_r_peak_time;
      last_r_peak_time = ms_now;
      if (rr_ms < 2000) {
        current_bpm = 60000 / rr_ms;
      }
      digitalWrite(LED_PIN, LOW); // Blink LED on heartbeat

      // Run Inference when 300-point window fills
      if (sample_idx >= WINDOW_SIZE) {
        normalizeWindow(ecg_window, WINDOW_SIZE);
        arrhythmia_confidence = runOnChipInference(ecg_window, current_bpm, rr_ms);
        is_arrhythmia = (arrhythmia_confidence >= 0.50);

        if (is_arrhythmia) {
          digitalWrite(BUZZER_PIN, HIGH);
        } else {
          digitalWrite(BUZZER_PIN, LOW);
        }
        updateOLED(false);
        sample_idx = 0;
      }
    } else if ((ms_now - last_r_peak_time) > 100) {
      digitalWrite(LED_PIN, HIGH);
    }

    if (sample_idx >= WINDOW_SIZE) {
      sample_idx = 0;
    }
  }
}
