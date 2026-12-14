# 🫀 CardioEdge — STM32-Based Smart Edge-AI ECG Arrhythmia Detector

![Platform](https://img.shields.io/badge/MCU-STM32F103C8T6%20(Blue%20Pill)-blue?style=flat-square&logo=stmicroelectronics)
![Core](https://img.shields.io/badge/Architecture-ARM%20Cortex--M3%20%40%2072%20MHz-0091BD?style=flat-square&logo=arm)
![TinyML](https://img.shields.io/badge/TinyML-INT8%201D--CNN%20(~11.78%20KB)-FF6F00?style=flat-square&logo=tensorflow)
![Latency](https://img.shields.io/badge/Inference%20Latency-%3C%2025%20ms-success?style=flat-square)
![Accuracy](https://img.shields.io/badge/Test%20Accuracy-96.40%25%20(MIT--BIH)-brightgreen?style=flat-square)

**CardioEdge** is a standalone, fully offline Edge-AI biomedical hardware prototype that performs real-time cardiac rhythm acquisition, digital signal conditioning, live heart-rate (BPM) estimation, and on-chip arrhythmia classification directly on an **STM32F103C8T6 ("Blue Pill")** microcontroller—with **zero cloud, Wi-Fi, or smartphone dependency**.

Developed as a final-year B.Tech (E&TC) project at **MGM's College of Engineering, Nanded**.

---

## 📸 Hardware Prototype & Live OLED Results

| Normal Sinus Rhythm (`NORMAL (NSR)`) | Arrhythmia Alert (`ARRHYTHMIA!`) | Hardware Safety Interlock (`LO+`/`LO-`) |
| :---: | :---: | :---: |
| <img src="images/normal_oled.jpeg" width="240" alt="Normal Sinus Rhythm OLED Output"> | <img src="images/arrhythmia_oled.jpeg" width="240" alt="Arrhythmia Classification OLED Output"> | <img src="images/check_electrodes.jpeg" width="240" alt="Lead-Off Safety Warning OLED"> |
| Live BPM + `< 25 ms` on-chip inference latency | Immediate classification with confidence % & buzzer alert | Pauses inference & warns `CHECK ECG PADS!` on detachment |

---

## ✨ Key Engineering Highlights

- **Deterministic 250 Hz Acquisition:** Samples Lead-I cardiac biopotentials from an **AD8232** analog front-end at a strict `4000 µs` (`250 Hz`) interval via STM32's 12-bit ADC (`PA0`), buffering a `300-sample` (`1.2 s`) sliding window.
- **On-Device DSP & BPM Estimation:** Performs mid-rail DC baseline removal (`2048.0`), digital exponential smoothing, and adaptive-threshold R-peak detection (`BPM = 60 × 250 / N`).
- **Ultra-Compact INT8 1D-CNN (~11.78 KB):** Trained on the **MIT-BIH Arrhythmia Database** (resampled to 250 Hz) and quantized via TensorFlow Lite INT8 post-training quantization to coexist with the SSD1306 graphics buffer inside **128 KB Flash** and **20 KB SRAM**.
- **Hardware Lead-Off Safety Interlock:** Continuously monitors AD8232 `LO-` (`PA1`) and `LO+` (`PA2`) comparator pins; immediately halts inference and displays `CHECK ECG PADS!` if electrodes detach or hydrogel dries out, preventing false arrhythmia alarms.
- **50 Hz Mains Interference Isolation:** Identified and eliminated 50 Hz SMPS charger noise (which caused R-peak double-counting around `187–197 BPM`) by isolating power via a 5V power bank / laptop battery and optimizing Right-Leg Drive (`RL`) electrode placement.
- **Bare-Metal Build & Flashing Workflow:** Compiled using `arm-none-eabi-gcc` (`Arduino_Core_STM32`) into a raw binary (`firmware.bin`) and flashed directly to `0x08000000` via **OpenOCD** and **ST-Link V2 (SWD)**.

---

## 📊 Model Training & Evaluation (MIT-BIH Dataset)

Evaluated on **20,000 unseen test beats** (`16,000` Normal, `4,000` Arrhythmia):

| Metric | Score |
| :--- | :--- |
| **Overall Test Accuracy** | **96.40%** |
| **Arrhythmia Sensitivity (Recall)** | **94.53%** |
| **Normal Specificity** | **96.88%** |
| **Quantized Model Footprint (INT8)** | **~11.78 KB** |
| **On-Chip Inference Time (STM32F103)** | **< 25 ms / window** |

<p align="center">
  <img src="images/accuracy.png" width="680" alt="1D-CNN Training Evaluation, Confusion Matrix, and INT8 Quantization">
</p>

---

## 🔌 Hardware Pinout & Wiring

| Component / Pin | STM32F103C8T6 Pin | Interface / Role |
| :--- | :--- | :--- |
| **AD8232** `3.3V` / `GND` | `3.3V` / `GND` | Analog front-end power |
| **AD8232** `OUTPUT` | `PA0` | 12-bit ADC1 Channel 0 (ECG input) |
| **AD8232** `LO-` | `PA1` | Digital input (Lead-Off Minus) |
| **AD8232** `LO+` | `PA2` | Digital input (Lead-Off Plus) |
| **SSD1306 OLED** `SDA` | `PB7` | I2C1 Data |
| **SSD1306 OLED** `SCL` | `PB6` | I2C1 Clock |
| **Active Piezo Buzzer** `+` | `PB0` | GPIO audible alert output |
| **ST-Link V2** `SWDIO` / `SWCLK` | `PA13` / `PA14` | SWD flashing & debugging |

### Electrode Placement (Einthoven Lead-I)
- **Red (`RA`):** Right Wrist
- **Yellow (`LA`):** Left Wrist
- **Green (`RL`):** Right Forearm or Lower Right Abdomen (Right-Leg Drive reference)

---
---

## 👨‍💻 Developed By

**Shaikh Suleman Daud**  
**Santosh S. Puri**  
Electronics & Telecommunication Engineering  
MGM's College of Engineering, Nanded

> *Note: CardioEdge is an educational and research prototype and is not a certified medical device.*
> 
## 🛠️ Build & Flash Instructions

```bash
# Flash compiled raw binary to STM32F103C8T6 internal Flash using OpenOCD + ST-Link V2
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -c "program firmware.bin verify reset exit 0x08000000"
