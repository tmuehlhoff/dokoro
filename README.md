# Dokoro — Doppelkopf Robot Table Interface

Dokoro replaces a 4th physical player at a 3-player Doppelkopf table. A
Raspberry Pi host runs a C++20 application that scans a 12-card hand into a
virtual hand (P4), then searches and physically ejects the card the remote P4
wants to play. It includes an embedded Web UI, a computer-vision pipeline
(OpenCV DNN / ONNX), and an ESP32-CAM remote client.

This repository contains the **software stack**. The mechanical parts
(OpenSCAD) remain in `dokoRo.scad`.

## Table of contents
1. [Hardware & OS](#hardware--os)
2. [Raspberry Pi setup](#raspberry-pi-setup)
3. [Build](#build)
4. [Run](#run)
5. [Calibration](#calibration)
6. [Project structure](#project-structure)
7. [Dataset & model training](#dataset--model-training)
8. [ESP32-CAM firmware](#esp32-cam-firmware)
9. [API reference](#api-reference)
10. [Doppelkopf rules engine](#doppelkopf-rules-engine)

---

## Hardware & OS

**Target:** Raspberry Pi OS or DietPi (Debian Bookworm, 64-bit, kernel 6.6+).

| Function | Hardware | Connection |
|----------|----------|------------|
| Card feed motor | GA12-N20 DC gear motor 12V 200RPM | Adafruit DC & Stepper Motor HAT, terminal **M3** |
| Motor driver | PCA9685 + TB6612FNG (Motor HAT) | I2C `/dev/i2c-1`, address `0x60` |
| Eject servo | SG90 9g | BCM GPIO 18 via `liblgpio` (external 5V regulator) |
| Camera | V4L2 / libcamera | `cv::VideoCapture`, single or dual |

Default terminal for the DC motor is **M3** (configurable). Default servo GPIO
is **BCM 18** (configurable).

---

## Raspberry Pi setup

Run these on the Pi (Bookworm/DietPi):

```bash
# 1. Enable I2C
sudo raspi-config nonint do_i2c 0

# 2. Install system dependencies
sudo apt update
sudo apt install -y \
    cmake g++ git \
    libopencv-dev \
    liblgpio-dev \
    i2c-tools \
    v4l-utils

# 3. Verify I2C and the Motor HAT at 0x60
sudo i2cdetect -y 1   # expect 0x60

# 4. Add your user to the gpio/i2c groups
sudo usermod -a -G gpio,i2c $USER
# then log out and back in
```

> **Note:** `wiringPi` is deprecated and **not** used. The SG90 servo is driven
> with `liblgpio` (`lgpio.h`), which is Bookworm-compatible.

### Python (dataset / training) dependencies

```bash
sudo apt install -y python3-pip python3-venv
python3 -m venv ~/dokoro-venv
source ~/dokoro-venv/bin/activate
pip install --upgrade pip
pip install datasets ultralytics opencv-python-headless pillow
```


---

## Build

```bash
cd /home/tomas/git/dokoro
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

`CMakeLists.txt` uses `FetchContent` to pull `cpp-httplib` and
`nlohmann/json`, and links OpenCV + `liblgpio` (if installed). On a machine
without `liblgpio`, the servo code compiles to a stub (logging only).

The binary is produced at `build/dokoro`.

---

## Run

```bash
cd build
./dokoro --help
```

Common invocations:

```bash
# Table host (main robot at the 3-player table), simulation mode:
./dokoro --mode host --simulate-hw --simulate-vision --port 8080

# Table host with real hardware (on the Pi):
./dokoro --mode host --port 8080

# Same binary at P4's remote location (remote P4 client):
./dokoro --mode remote --port 8080

# AI bot mode (autonomous P4 player):
./dokoro --mode bot --port 8080 --simulate-hw --simulate-vision

# With a trained ONNX model:
./dokoro --mode host --onnx /path/to/model.onnx --port 8080
```

Then open the Web UI: **`http://<PI_IP>:8080/`**

CLI flags:
- `--mode host|remote|referee|bot`
- `--port <n>` (default 8080)
- `--config <path>` (default `settings.json`)
- `--onnx <path>` (default `model.onnx`)
- `--simulate-hw` — skip I2C/GPIO (log actions only)
- `--simulate-vision` — mock card detection (no model/camera needed)

---

## Calibration

All mechanical parameters live in `include/config.hpp` (compile-time defaults)
and are persisted to `settings.json` (runtime overrides, editable via the Web
UI under **Calibration / Settings**).

Key parameters to calibrate on your physical unit:

| Parameter | Meaning | Default |
|-----------|---------|---------|
| `T_FEED_MS` | ms to advance bottom card into `roi_feeder` | 450 |
| `T_RETURN_MS` | ms to reverse card back to top of stack | 500 |
| `T_EJECT_MS` | ms to drive forward while ejecting | 800 |
| `VISION_SETTLE_MS` | pause before capture (motion-blur-free) | 150 |
| `SERVO_IDLE_DEG` | servo angle blocking the card | 0 |
| `SERVO_EJECT_DEG` | servo angle diverting the card | 20 |
| `MOTOR_CHANNEL` | Motor HAT terminal (1..4) | 3 |
| `MOTOR_SPEED_PWM` | motor speed 0..255 | 180 |
| `roi_feeder` / `roi_table` | ROI rectangles (x, y, w, h) | see config.hpp |

Workflow:
1. Start Dokoro with `--simulate-hw` so no motors move.
2. Open `http://<PI_IP>:8080/`, adjust `roi_feeder` while watching the
   **FEEDER** MJPEG stream until the card is centered in the box.
3. With real hardware, feed a card and tune `T_FEED_MS`/`T_RETURN_MS` until the
   card reliably advances and returns.
4. Tune `SERVO_IDLE_DEG` / `SERVO_EJECT_DEG` and `T_EJECT_MS` for reliable
   ejection.
5. Click **Save Settings** — values are written to `settings.json`.

---

## Project structure

```
.
├── CMakeLists.txt              # build: FetchContent cpp-httplib + nlohmann/json
├── README.md
├── include/
│   ├── card.hpp                # Doppelkopf card model (48 cards, 24 unique x2)
│   ├── config.hpp              # static defaults + Config (JSON persistence)
│   ├── hw_controller.hpp       # PCA9685 driver, lgpio servo, state machine
│   ├── vision.hpp              # OpenCV capture, DNN ONNX detector, MJPEG
│   ├── doko_rules.hpp          # DDV TSR 2026 rules, IDokoAgent, bots
│   └── web_server.hpp          # REST API + WebSocket server
├── src/
│   ├── card.cpp
│   ├── config.cpp
│   ├── hw_controller.cpp
│   ├── vision.cpp
│   ├── doko_rules.cpp
│   ├── web_server.cpp
│   └── main.cpp                # CLI: --mode host|remote|bot, sim flags
├── web/
│   └── index.html              # embedded SPA: hand, MJPEG, play, settings
├── scripts/
│   ├── prepare_dataset.py      # HF Hcs101/French-Playing-Cards -> 24 classes
│   └── train_yolo.py           # YOLOv8n-cls train + ONNX export
└── firmware/
    └── esp32_cam_p4/
        └── esp32_cam_p4.ino    # ESP32-CAM (AI-Thinker) remote P4 client
```

---

## Dataset & model training

`scripts/prepare_dataset.py` loads
`Hcs101/French-Playing-Cards` from Hugging Face, keeps only the 24
Doppelkopf classes (ranks 9, 10, B, D, K, A × suits Kreuz/Pik/Herz/Karo),
normalizes labels to standard codes (`9C, 10C, BC, DC, KC, AC, ...`), and
writes a stratified train/val ImageFolder dataset plus `labels.txt` and
`data.yaml`.

```bash
source ~/dokoro-venv/bin/activate
cd /home/tomas/git/dokoro
python3 scripts/prepare_dataset.py --out dataset
# -> dataset/train/<class>/, dataset/val/<class>/, dataset/labels.txt, dataset/data.yaml

python3 scripts/train_yolo.py --data dataset/data.yaml --epochs 20 --imgsz 224
# -> runs/dokoro_cls/train/weights/best.pt  (+ ONNX export)
```

Copy the exported `.onnx` to the Pi and run `./dokoro --onnx model.onnx`.

The 24 canonical class codes (index order matches `card.hpp` `index()`):
`9C 10C BC DC KC AC 9S 10S BS DS KS AS 9H 10H BH DH KH AH 9D 10D BD DD KD AD`

---

## ESP32-CAM firmware

`firmware/esp32_cam_p4/esp32_cam_p4.ino` is a complete Arduino sketch for the
AI-Thinker ESP32-CAM. It connects to Wi-Fi, captures a JPEG, and POSTs it to
`http://<DOKORO_PI_IP>:8080/api/v1/remote/scan-frame`.

Edit the top configuration block (`WIFI_SSID`, `WIFI_PASSWORD`,
`DOKORO_PI_IP`), then upload via the Arduino IDE (ESP32 board package,
"AI-Thinker ESP32-CAM" board).

Features:
- Physical trigger button (GPIO 13, active-low)
- Auto-trigger mode (`AUTO_INTERVAL_MS`)
- Flash LED pulse before capture (GPIO 14 default, external LED recommended)
- JPEG quality/framesize tuning


---

## API reference (embedded HTTP + JSON server)

Base: `http://<PI_IP>:8080`

| Endpoint | Method | Description |
|----------|--------|-------------|
| `/` | GET | Web UI (single-page app) |
| `/api/v1/status` | GET | state, P4 hand, table trick, hw status, settings |
| `/api/v1/settings` | GET | all calibration parameters |
| `/api/v1/settings` | POST | update settings live (saved to settings.json) |
| `/api/v1/cards` | GET | full 48-card deck (deckofcardsapi style) |
| `/api/v1/command/scan-hand` | POST | Sequence A: scan 12-card hand |
| `/api/v1/remote/play-card` | POST | `{"code":"10H"}` Sequence B: eject target card |
| `/api/v1/remote/scan-frame` | POST | JPEG upload (ESP32-CAM), detect + eject |
| `/stream/feeder` | GET | MJPEG stream (feeder camera) |
| `/stream/table` | GET | MJPEG stream (table camera) |
| `/ws` | WebSocket | real-time status pushes |

Response style follows `deckofcardsapi.com`:
`{"success": true, "deck_id": "dokoro_local", "cards": [...], "remaining": 11}`

---

## Doppelkopf rules engine

`include/doko_rules.hpp` / `src/doko_rules.cpp` implement the
**DDV Turnier-Spielregeln (TSR, Stand 21.02.2026)**:

- **Trump hierarchy:** Normalspiel (26 trumps: ♥10 Dulle, clubs/spades/hearts
  Dames, clubs/spades/hearts Jacks, all diamonds), Farbsolo, Damensolo,
  Bubensolo, Fleischloser.
- **Tie-breaking:** first identical card wins (unless *Zweite Dulle sticht*).
- **Bedienpflicht:** `legal_plays()` / `is_valid_play()` enforce suit/trump
  following.
- **Announcements:** Re, Kontra, Keine 90/60/30, Schwarz.
- **Scoring:** 240 Augen total, Doppelkopf ≥ 40, Fuchs gefangen, Karlchen.
- **Hochzeit:** both ♣D in hand.
- **Amateur toggles** (in `settings.json`): Armut, Schmeißerei, zweite Dulle,
  Karlchen fangen.

**Phase 3 AI:** `IDokoAgent` interface with a built-in `HeuristicDokoBot`
and a `FreeDokoNetworkAdapter` stub ready to bridge to FreeDoko's network
player protocol.

---

## License

GPL-2.0 (see `LICENSE`). Hardware mechanical files are OpenSCAD.

