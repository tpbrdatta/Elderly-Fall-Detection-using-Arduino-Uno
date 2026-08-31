# 🚨 Elderly Fall Detection & Vitals Alert Band

A wearable, low-cost embedded system that detects falls in elderly users using motion sensing, and instantly notifies a caregiver over **Telegram** — built for **BRAC University, CSE360: Computer Interfacing**.

> **Falls are dangerous — the wait for help is worse.** This project senses abnormal motion in real time, confirms it isn't a false alarm, and sends a Wi-Fi alert within seconds, all from a ~2,700 BDT prototype.

---

## 📋 Table of Contents

- [Overview](#-overview)
- [Features](#-features)
- [Gallery](#-gallery)
- [System Architecture](#-system-architecture)
- [Hardware Components](#-hardware-components)
- [Circuit / Pin Configuration](#-circuit--pin-configuration)
- [How Fall Detection Works](#-how-fall-detection-works)
- [Sensor Calibration](#-sensor-calibration)
- [Getting Started](#-getting-started)
- [Repository Structure](#-repository-structure)
- [Results & Testing](#-results--testing)
- [Limitations](#-limitations)
- [Future Work](#-future-work)
- [Cost Breakdown](#-cost-breakdown)
- [References](#-references)

---

## 🩺 Overview

Elderly individuals living alone face a real risk: a fall itself is dangerous, but the time it takes for someone to notice and respond is often worse. This project builds a **wearable prototype** that continuously monitors body motion using an accelerometer + gyroscope, applies a **state-based (rule-based) detection algorithm** — not a single-threshold trigger — and raises both a **local alarm** (buzzer + LEDs + LCD) and a **remote alert** (Telegram message via Wi-Fi) when a fall is suspected.

The system is intentionally **not** a black-box ML model. It's built to demonstrate real hardware-to-microcontroller interfacing: I2C sensors, analog inputs, digital I/O, inter-board serial communication, and wireless networking — all working together.

---

## ✨ Features

- 📡 **Real-time motion sensing** — 3-axis accelerometer + 3-axis gyroscope via MPU6050
- 🧠 **Smart multi-stage fall detection** — avoids false alarms from jumping, sitting down fast, or sudden movement by requiring free-fall → impact → rotation → confirmation, in sequence
- 💬 **Instant Telegram alerts** — caregiver gets notified the moment a fall is confirmed
- 🔔 **Local alarm system** — buzzer + red/green LED status indicators
- 🖥️ **Live I2C LCD display** — shows system state and BPM in real time
- ❤️ **Pulse/BPM monitoring** — optional heart-rate readout via analog pulse sensor
- ❌ **False-alarm cancellation** — a physical cancel button stops the alert before it's sent
- 🔁 **Reliable dual-MCU communication** — Arduino Uno ↔ ESP8266 over SoftwareSerial with retry + cooldown logic to prevent duplicate alerts
- 🔋 **Portable power** — runs off a Li-ion battery pack for true wearability
- 💸 **Low-cost** — full prototype built for ~2,700 BDT (~$25 USD)

---

## 📸 Gallery

Real hardware, architecture diagram, workflow flowchart, and Wokwi simulation — drop your image files into an `assets/` folder in the repo and update the paths below.

### System Architecture

<p align="center">
  <img src="assets/architecture.png" alt="System architecture diagram" width="700">
</p>

### Workflow / Detection Flowchart

<p align="center">
  <img src="assets/flowchart.png" alt="Fall detection workflow flowchart" width="700">
</p>

### Wokwi Circuit Simulation

<p align="center">
  <img src="assets/wokwi_schematic_1.png" alt="Wokwi schematic — Arduino Uno with MPU6050, pulse sensor, buttons, LCD, LEDs, and buzzer" width="700">
</p>

<p align="center">
  <img src="assets/wokwi_schematic_2.png" alt="Wokwi schematic — Arduino Uno to ESP8266 voltage-divider link" width="700">
</p>

### Real Build

<p align="center">
  <img src="assets/build_1.jpg" alt="Prototype wired on breadboard" width="400">
</p>

> Replace the placeholder paths above with your actual image filenames once uploaded to the repo (e.g. `assets/architecture.png`).

---

## 🏗 System Architecture

*(See the [Gallery](#-gallery) section above for the architecture diagram image.)*

**Why split across two boards?** The Arduino Uno (ATmega328P) has plenty of headroom for the rule-based motion math, but no built-in Wi-Fi. Rather than overload it with networking, the ESP8266 is dedicated purely to connecting to Wi-Fi and pushing the Telegram alert — the two boards talk over a simple serial command (`FALL_DETECTED`).

---

## 🔧 Hardware Components

| Component | Purpose |
|---|---|
| **Arduino Uno** (ATmega328P) | Main microcontroller — sensor processing & fall-state logic |
| **MPU6050** | 3-axis accelerometer + 3-axis gyroscope (I2C) |
| **ESP8266** | Wi-Fi module — sends the Telegram alert |
| **I2C LCD (16×2)** | Displays live system status / BPM |
| **Red LED** | Lights up during alarm / fall-related state |
| **Green LED** | Lights up when system is normal |
| **Buzzer** | Local audible alarm |
| **Push buttons (×2)** | Cancel alarm / toggle pulse monitoring |
| **Pulse sensor** | Analog BPM readout (extra vitals monitoring) |
| **330 Ω resistors (×2)** | Current limiting for LEDs |
| **1 kΩ & 2 kΩ resistors** | Voltage divider (5V → 3.3V) for safe ESP8266 logic level |
| **Breadboard & jumper wires** | Prototyping |
| **Li-ion battery + charger** | Portable power |

---

## 🔌 Circuit / Pin Configuration

### Arduino Uno pin map

| Pin | Connected to |
|---|---|
| `A0` | Pulse sensor (analog) |
| `A4` (SDA) / `A5` (SCL) | MPU6050 + I2C LCD (shared I2C bus) |
| `D2` | ESP8266 RX (via SoftwareSerial) |
| `D3` | ESP8266 TX (via SoftwareSerial) |
| `D6` | Pulse monitor toggle button |
| `D7` | Cancel button |
| `D8` | Buzzer |
| `D9` | Green LED |
| `D10` | Red LED |

### I2C addresses

| Device | Address |
|---|---|
| MPU6050 | `0x68` |
| I2C LCD | `0x27` |

> ⚠️ The ESP8266 runs on **3.3V logic**, while the Arduino Uno runs on **5V** — a resistor voltage divider (1kΩ/2kΩ) steps the Uno's TX line down to a safe 3.3V before it reaches the ESP8266's RX pin.

---

## 🧩 How Fall Detection Works

A single sudden acceleration spike isn't enough to call something a "fall" — jumping, sitting down quickly, or bumping the sensor can look identical to a real fall on paper. So instead of one threshold check, the firmware runs a **4-stage state machine**:

```
NORMAL
   │  accel magnitude < 0.50g for 2 consecutive samples (free fall)
   ▼
POSSIBLE_EVENT
   │  impact (accel > 2.50g) AND rapid rotation (gyro > 150°/s)
   │  both detected within a 500ms window
   ▼
FALL_CANDIDATE
   │  no cancel + no recovery movement for 2 seconds
   ▼
SUSPECTED_FALL
   │  → buzzer + red LED activate
   │  → "FALL_DETECTED" sent to ESP8266
   │  → Telegram alert sent to caregiver
   │  → waits for physical cancel button (D7)
   ▼
back to NORMAL (once cancelled)
```

**Detection thresholds:**

| Condition | Threshold |
|---|---|
| Free-fall trigger | Acceleration magnitude < **0.50 g** |
| Impact trigger | Acceleration magnitude > **2.50 g** |
| Rapid rotation trigger | Gyroscope magnitude > **150 °/s** |
| Fall confirmation window | Impact + rotation must both occur within **500 ms** |
| Candidate confirmation wait | **2 seconds** of no cancellation |
| Alarm duration | **10 seconds** (auto, unless cancelled) |

This layered approach — *free fall → impact + rotation together → confirmation delay* — is what filters out everyday high-motion activity (jumping, sitting down hard, quick turns) from an actual fall.

---

## ⚙️ Sensor Calibration

The MPU6050 was calibrated at rest before testing to remove sensor bias/offset error.

**Accelerometer (±2g range):**
```
X offset = 247.5      X scale = 16367.5
Y offset = 58.0        Y scale = 16354.0
Z offset = 1645.5      Z scale = 16571.5
```

**Gyroscope (±500 °/s range):**
```
X bias = -99.40 (avg across sessions)
Y bias =  9.12
Z bias =  58.29
Sensitivity = 65.5
```

After calibration, stationary readings settled at ≈ **1 g**, confirming a correctly compensated accelerometer.

> 💡 These values are specific to the individual sensor unit used in this project. If you rebuild this with a different MPU6050, **re-run your own calibration** — don't reuse these numbers blindly.

---

## 🚀 Getting Started

### 1. Requirements

**Hardware:** See [Hardware Components](#-hardware-components) above, wired per the [pin map](#-circuit--pin-configuration).

**Software / Libraries (Arduino IDE):**
- `Wire.h` (built-in)
- `LiquidCrystal_I2C`
- `SoftwareSerial` (built-in)
- `ESP8266WiFi`
- `ESP8266HTTPClient`
- `WiFiClientSecure`

### 2. Flash the Arduino Uno

1. Open the Uno sketch in Arduino IDE.
2. Select **Board: Arduino Uno**.
3. Upload.

### 3. Configure & flash the ESP8266

1. Open the ESP8266 sketch.
2. Set your Wi-Fi credentials:
   ```cpp
   const char* ssid     = "Your_Wifi";
   const char* password = "Wifi_password";
   ```
3. Set up a Telegram bot via [@BotFather](https://t.me/BotFather), grab your **bot token** and **chat ID**, and fill them in:
   ```cpp
   const char* botToken = "YOUR_BOT_TOKEN_HERE";
   const char* chatID   = "YOUR_CHAT_ID_HERE";
   ```
4. Select the correct **ESP8266 board** in Arduino IDE and upload.

### 4. Power on & test

- Watch the LCD show `STATUS: NORMAL` on boot.
- Simulate a fall (safely!) to confirm the buzzer, red LED, and Telegram alert fire.
- Press the cancel button (D7) during the alarm to confirm cancellation works.

---

## 📁 Repository Structure

```
.
├── uno_elder_fall.ino          # Main Arduino Uno firmware — sensing, state machine, alarm, LCD
├── esp8266_fall_notifier.ino   # ESP8266 firmware — Wi-Fi + Telegram alert dispatch
└── README.md
```

---

## 📊 Results & Testing

Tested across ~4,164 motion samples covering standing, sitting, walking, bending, lying down, and simulated falls:

| Metric | Value |
|---|---|
| Acceleration range | 0.62 g – 1.69 g |
| Acceleration mean | 1.009 g |
| Acceleration P95 / P99 | 1.16 g / 1.32 g |
| Gyroscope range | 0.2 – 139.8 °/s |
| Gyroscope mean | 30.11 °/s |
| Gyroscope P95 / P99 | 84.27 °/s / 102.3 °/s |
| Effective sample rate | ~17.8 samples/sec (~56 ms interval) |

**Functional test results:**

| Test | Result |
|---|---|
| MPU6050 I2C detection | ✅ Successful (0x68) |
| Accelerometer / gyroscope calibration | ✅ Successful |
| LCD I2C communication | ✅ Successful (0x27) |
| LED / buzzer / button operation | ✅ Successful |
| Wi-Fi connection + IP assignment | ✅ Successful |
| HTTP request (200 response) | ✅ Successful |
| Telegram notification | ✅ Successful |
| Simulated fall detection | ✅ Fall detected |
| Normal high-motion activity | ⚠️ Some false triggering observed |

---

## ⚠️ Limitations

- Fall detection isn't foolproof — high-intensity normal activity (jumping, standing up fast) can occasionally trigger a false event.
- Tested primarily on simulated falls by one person, not a large real-world dataset.
- Sensor placement affects accuracy — this prototype assumes upper-chest mounting.
- Remote alerts require an active Wi-Fi connection; no fallback if offline.
- No GPS — a caregiver is notified but not given a location.
- Arduino Uno's 2 KB SRAM constrains how much processing can be added.

---

## 🔮 Future Work

- Collect data from multiple people and real (safety-rigged) fall scenarios
- Increase sampling rate for finer-grained impact detection
- Combine orientation + post-impact stillness into a smarter state machine
- Support multiple caregiver alerts / a web dashboard
- Migrate to a single **ESP32** board to merge processing + Wi-Fi and shrink the wearable
- Design a proper wearable enclosure with secure mounting and battery management

---

## 💰 Cost Breakdown

| Component | Qty | Cost (BDT) |
|---|---|---|
| Arduino Uno | 1 | 990 |
| MPU6050 | 1 | 300 |
| ESP8266 | 1 | 600 |
| Pulse Sensor | 1 | 250 |
| I2C LCD | 1 | 300 |
| Buzzer | 1 | 15 |
| LEDs | 2 | 4 |
| Push Buttons | 2 | 10 |
| 330 Ω Resistors | 2 | 5 |
| 1k / 2k Resistors | 2 | 10 |
| Breadboard/Jumper Wires | — | 100 |
| Battery/Power Components | — | 120 |
| **Total** | | **~2,704 BDT** |

---

## 📚 References

- Arduino. (2026). *UNO R3 hardware documentation*. [docs.arduino.cc](https://docs.arduino.cc/hardware/uno-rev3/)
- Espressif/ESP8266 Arduino community. (2026). *ESP8266 Arduino Core documentation*. [arduino-esp8266.readthedocs.io](https://arduino-esp8266.readthedocs.io/en/latest/)
- ESP8266 Arduino. (2026). *ESP8266WiFi library*. [GitHub](https://github.com/esp8266/Arduino/blob/master/doc/esp8266wifi/readme.rst)
- InvenSense. (2013). *MPU-6000 and MPU-6050 product specification*, rev. 3.4.
- Telegram. (n.d.). *Telegram Bot API*. [core.telegram.org/bots/api](https://core.telegram.org/bots/api)

---

<p align="center">Built for CSE360: Computer Interfacing, BRAC University 🎓</p>
