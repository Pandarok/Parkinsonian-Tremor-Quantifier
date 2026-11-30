# Parkinsonian Tremor Quantifier

An embedded real-time Digital Signal Processing (DSP) system built on the **ESP32-S3** to detect and quantify Parkinsonian resting tremors (`4.0 – 6.0 Hz`) using 3-axis accelerometer telemetry and Fast Fourier Transform (FFT) spectral analysis.

---

## Project Materials & Video Demonstration

All submission deliverables—including the **hardware video demonstration**, **full technical report (PDF)**, and **A3 showcase poster**—are available in the project folder:

📂 **[Open Project Materials & Video Demo (Google Drive)](https://drive.google.com/drive/folders/18LsQ1-t6IG1z_b3kSkqlwVJ2NOWjOlFK)**

---

## Hardware Prototype

![Hardware Prototype](docs/prototype.jpg)

*Autonomous ESP32-S3 prototype powered via USB-C power bank: displaying `Status: Normal` (`0.0 Hz`) on the SSD1306 OLED with the green status LED active and the tethered IMU sensor ready for oscillation testing.*

---

## Wokwi Online Simulation

You can test and run the virtual circuit directly in your browser without physical hardware:

🔗 **[Launch Interactive Wokwi Simulation](https://wokwi.com/projects/478310285761660929)**

![Wokwi Simulation](docs/image.png)

*Virtual circuit simulation running `code/wokwi_simulation/sketch.ino` with real-time FFT peak detection and LED/OLED feedback.*

---

## Key Features

* **Real-Time 50 Hz Sampling:** Deterministic `20,000 µs` microsecond timer loop capturing 128 samples per analysis window (`2.56 s`).
* **Orientation-Independent Gravity Removal:** Subtracts the mean of each axis separately (removing gravity for any static sensor orientation) and sums the power spectra of the X, Y and Z axes, so tremor is detected in any direction — including perpendicular to gravity.
* **Spectral Analysis (FFT):** Applies a **Hamming Window** to minimize spectral leakage, followed by a 128-point FFT per axis, a peak search limited to `2 – 12 Hz` (slow voluntary movement cannot mask the tremor) and parabolic peak interpolation for sub-bin frequency accuracy.
* **Noise Floor Filtering:** Suppresses ambient micro-vibrations below `0.15 m/s²` (`0.0 Hz` baseline) and applies Exponential Moving Average (EMA) smoothing to stabilize readings.
* **Dual Visual Feedback:** Real-time frequency readout (`Hz`) and status classification on a `128×64` OLED display paired with Red/Green LED alerts.

---

## Repository Structure

```text
Parkinsonian-Tremor-Quantifier/
├── code/
│   ├── esp32s3_hardware/
│   │   ├── tremor_dsp.h               # Shared DSP pipeline (identical copy in both folders)
│   │   └── tremor_quantifier_hw.ino   # Production firmware for physical ESP32-S3 hardware
│   └── wokwi_simulation/
│       ├── diagram.json               # Wokwi circuit diagram
│       ├── tremor_dsp.h               # Shared DSP pipeline (identical copy in both folders)
│       └── sketch.ino                 # Simulation firmware for Wokwi
├── docs/
│   ├── image.png                      # Wokwi circuit simulation screenshot
│   ├── prototype.jpg                  # Assembled hardware prototype photo
│   └── schematics.md                  # Bill of Materials, pinouts, and block diagram
├── tests/
│   ├── dsp_test.cpp                   # Host-side tests of the DSP pipeline
│   └── Makefile
├── .github/workflows/ci.yml           # Runs the tests and compiles both sketches
├── .gitignore
├── LICENSE
└── README.md
```

---

## Hardware Wiring (ESP32-S3-WROOM-1)

| Component | Module Pin | ESP32-S3 Pin | Function |
| :--- | :--- | :--- | :--- |
| **MPU-6050 / 6500** | `VCC` / `GND` | `3V3` / `GND` | 3.3V power supply |
| **MPU-6050 / 6500** | `SDA` / `SCL` | `GPIO 8` / `GPIO 9` | Shared I2C bus (`100 kHz`, addr `0x68`) |
| **SSD1306 OLED** | `VCC` / `GND` | `3V3` / `GND` | 3.3V power supply |
| **SSD1306 OLED** | `SDA` / `SCL` | `GPIO 8` / `GPIO 9` | Shared I2C bus (`100 kHz`, addr `0x3C`) |
| **Red LED** | Anode (`+`) / Cathode (`-`) | `GPIO 4` / `GND` | Tremor alert (`4.0 – 6.0 Hz`) |
| **Green LED** | Anode (`+`) / Cathode (`-`) | `GPIO 5` / `GND` | Normal baseline indicator |

*(Full wiring diagrams and Wokwi pin mappings are documented in [`docs/schematics.md`](docs/schematics.md).)*

---

## Firmware Versions

* **`code/esp32s3_hardware/tremor_quantifier_hw.ino`** — Designed for the physical ESP32-S3 prototype. Communicates directly with IMU registers over I2C (`100 kHz`) for compatibility with both MPU-6050 and MPU-6500 modules.
* **`code/wokwi_simulation/sketch.ino`** — Adapted for virtual circuit testing in Wokwi using standard ESP32 I2C pins (`GPIO 21` / `GPIO 22`). When updating the online Wokwi project, add `tremor_dsp.h` as a second file next to `sketch.ino`.

Both sketches use the same signal-processing code in `tremor_dsp.h`; keep the two copies identical (the test suite checks this).

---

## Tests

The DSP pipeline is tested on a regular computer (no hardware needed) with a simulated accelerometer: tremor at different frequencies, amplitudes and directions, sensor tilt, noise, voluntary movement and failed I2C reads.

```bash
make -C tests
```

Requires `g++`, `make` and `git` (the Makefile downloads arduinoFFT v2.0.4). GitHub Actions runs these tests and compiles both sketches on every push.

---

## Required Libraries (Arduino IDE)

1. **`arduinoFFT`** (v2.x) by Enrique Condes
2. **`Adafruit SSD1306`** by Adafruit
3. **`Adafruit GFX Library`** by Adafruit
4. **`Adafruit MPU6050`** *(required only for `wokwi_simulation/sketch.ino`)*

### Arduino IDE Settings for ESP32-S3
* **Board:** `ESP32S3 Dev Module`
* **USB CDC On Boot:** `Enabled` *(required for Serial Monitor output)*
* **Serial Monitor Baud Rate:** `115200`
