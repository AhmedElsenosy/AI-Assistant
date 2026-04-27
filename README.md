<div align="center">

# 🤖 AI Voice Assistant — ESP32-S3

**A real-time voice chatbot powered by ESP32-S3, cloud AI, and animated OLED eyes**

[![Arduino](https://img.shields.io/badge/Arduino-ESP32--S3-blue?logo=arduino&logoColor=white)](https://github.com/arduino/arduino-esp32)
[![Platform](https://img.shields.io/badge/Platform-ESP32--S3-red?logo=espressif&logoColor=white)](https://www.espressif.com/)
[![LLM](https://img.shields.io/badge/LLM-Groq%20%7C%20LLaMA%203-orange?logo=meta&logoColor=white)](https://groq.com/)
[![TTS](https://img.shields.io/badge/TTS-ElevenLabs-purple?logo=sound&logoColor=white)](https://elevenlabs.io/)
[![License](https://img.shields.io/badge/License-MIT-green.svg)](../../LICENSE)

</div>

---

## 📖 About The Project

This project is a **standalone AI voice assistant** built on the **ESP32-S3 N16R8** microcontroller. It listens to your voice through a microphone, converts speech to text, sends it to an AI model for a response, converts that response back to speech, and plays it through a speaker — all while showing animated robot eyes on an OLED display.

No server, no PC, no Raspberry Pi needed — just the ESP32-S3 board, a mic, a speaker, an OLED screen, and WiFi.

### ✨ Key Features

- 🎙️ **Voice Input** — INMP441 MEMS microphone with I2S digital audio
- 🧠 **AI Chat** — Groq API running LLaMA 3.1 8B (fast, free tier available)
- 🔊 **Voice Output** — ElevenLabs text-to-speech with natural human voices
- 👀 **Animated Eyes** — SSD1306 OLED display with RoboEyes library (reactive moods)
- 🔁 **Continuous Conversation** — Press BOOT button once, talk as long as you want
- 🛡️ **Memory-Safe** — Automatic heap monitoring, crash recovery, and ESP32 auto-restart
- 📶 **Robust WiFi** — Auto-reconnection with stale credential clearing

---

## 🔄 System Pipeline

The voice assistant follows a **5-stage pipeline** that loops continuously:

```
┌─────────────────────────────────────────────────────────────────┐
│                     AI VOICE ASSISTANT PIPELINE                  │
│                                                                  │
│  ┌──────────┐    ┌──────────┐    ┌──────────┐    ┌──────────┐  │
│  │  🎙️ MIC   │───▶│  🌐 ASR  │───▶│  🧠 LLM  │───▶│  🔊 TTS  │  │
│  │ INMP441  │    │ByteDance │    │  Groq /  │    │ElevenLabs│  │
│  │ (I2S In) │    │WebSocket │    │ LLaMA 3  │    │  Turbo   │  │
│  └──────────┘    └──────────┘    └──────────┘    └──────────┘  │
│       │                                               │         │
│       │              ┌──────────┐                     │         │
│       │              │  👀 OLED  │                     │         │
│       └──────────────│ RoboEyes │◀────────────────────┘         │
│                      │(Animated)│                               │
│                      └──────────┘                               │
│                                                                  │
│  Eyes: 😴 Idle → 👀 Listening → 🤔 Thinking → 😄 Speaking      │
└─────────────────────────────────────────────────────────────────┘
```

### Pipeline Stages

| Stage | Component | API / Protocol | What Happens |
|-------|-----------|---------------|--------------|
| **1. Listen** | INMP441 Microphone | I2S (16kHz, 16-bit, mono) | Records audio with Voice Activity Detection (VAD). Stops after 1s of silence. |
| **2. ASR** | ByteDance Speech API | WebSocket (streaming) | Streams audio chunks to cloud ASR in real-time. Returns transcribed text. |
| **3. LLM** | Groq API (LLaMA 3.1 8B) | HTTPS REST (OpenAI-compatible) | Sends transcribed text + system prompt. Gets AI response (20-30 words). |
| **4. TTS** | ElevenLabs | HTTPS REST → MP3 file | Converts AI response text to speech audio. Downloads MP3 to SPIFFS flash. |
| **5. Play** | MAX98357A Speaker | I2S (separate bus) | Plays MP3 file through the speaker. Eyes animate with happy/laugh mood. |

After playback completes, the system **loops back to Stage 1** automatically (continuous conversation mode).

---

## 🔌 Hardware Components

| Component | Model | Purpose |
|-----------|-------|---------|
| Microcontroller | **ESP32-S3 N16R8** (16MB Flash, 8MB PSRAM) | Main brain — runs all code |
| Microphone | **INMP441** (I2S MEMS) | Captures voice input |
| Audio Amplifier | **MAX98357A** (I2S DAC) | Drives the speaker |
| Speaker | **4Ω 2W** | Audio output |
| Display | **SSD1306 OLED** (128×64, I2C) | Shows animated robot eyes |

---

## 🔗 Wiring Diagram

<div align="center">
<img src="wiring_diagram.webp" alt="Wiring Diagram - ESP32-S3 with INMP441, MAX98357A, Speaker, and OLED" width="700"/>
</div>

### INMP441 Microphone → ESP32-S3

| INMP441 Pin | ESP32-S3 Pin | Wire Color (in diagram) |
|-------------|-------------|------------------------|
| VDD | 3.3V | Red |
| GND | GND | Black |
| L/R | GND | — (select left channel) |
| WS | GPIO 4 | Yellow |
| SCK | GPIO 5 | Green |
| SD | GPIO 6 | Blue |

> ⚠️ **WARNING**: Power the INMP441 with **3.3V only**. Using 5V will damage it!

### MAX98357A Speaker Amplifier → ESP32-S3

| MAX98357A Pin | ESP32-S3 Pin | Wire Color (in diagram) |
|---------------|-------------|------------------------|
| VIN | 3.3V | Red |
| GND | GND | Black |
| DIN (DOUT) | GPIO 47 | Orange |
| BCLK | GPIO 48 | Yellow |
| LRC | GPIO 45 | Blue |

### SSD1306 OLED Display → ESP32-S3

| OLED Pin | ESP32-S3 Pin | Wire Color (in diagram) |
|----------|-------------|------------------------|
| VCC | 3.3V | Red |
| GND | GND | Black |
| SCL | GPIO 9 | Yellow |
| SDA | GPIO 8 | Green |

### Speaker → MAX98357A

| Speaker Wire | MAX98357A Pin |
|-------------|--------------|
| + | Speaker + |
| − | Speaker − |

---

## 🚀 Installation & Setup

### Prerequisites

- [Arduino IDE](https://www.arduino.cc/en/software) (v2.0 or later)
- ESP32 board support installed
- Active WiFi network (2.4GHz only — ESP32 does NOT support 5GHz)

### Step 1: Install ESP32 Board Support

1. Open Arduino IDE → **File** → **Preferences**
2. In **Additional Board Manager URLs**, add:
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
3. Go to **Tools** → **Board** → **Boards Manager**
4. Search `esp32` and install **"esp32 by Espressif Systems"**

### Step 2: Install the DAZI-AI Library

**Option A — ZIP Install (Recommended):**
1. Download or clone this repository:
   ```bash
   git clone https://github.com/AhmedElsenosy/AI-Assistant.git
   ```
2. Zip the folder (or use the GitHub "Download ZIP")
3. Arduino IDE → **Sketch** → **Include Library** → **Add .ZIP Library...**
4. Select the downloaded ZIP

**Option B — Manual Install:**
1. Copy the project folder to your Arduino libraries directory:
   - **Windows**: `Documents\Arduino\libraries\`
   - **macOS**: `~/Documents/Arduino/libraries/`
   - **Linux**: `~/Arduino/libraries/`
2. Restart Arduino IDE

### Step 3: Install Dependencies

Open Arduino IDE → **Tools** → **Manage Libraries...** and install:

| Library | Version | Purpose |
|---------|---------|---------|
| ArduinoWebsocket | ≥ 0.5.4 | WebSocket for ASR streaming |
| ArduinoJson | ≥ 7.4.1 | JSON parsing for API responses |
| Seeed_Arduino_mbedtls | ≥ 3.0.2 | TLS/SSL encryption |
| Adafruit SSD1306 | Latest | OLED display driver |
| Adafruit GFX Library | Latest | Graphics primitives |

### Step 4: Get Your API Keys

You need **3 API keys** from free/paid services:

| Service | What It Does | Get Key From |
|---------|-------------|--------------|
| **ByteDance ASR** | Speech-to-Text | [ByteDance Console](https://console.volcengine.com/) |
| **Groq** | AI Chat (LLaMA 3) | [console.groq.com](https://console.groq.com/) — Free tier available! |
| **ElevenLabs** | Text-to-Speech | [elevenlabs.io](https://elevenlabs.io/) — Free tier: 10,000 chars/month |

### Step 5: Configure the Code

Open `chat_asr.ino` and update these lines:

```cpp
// WiFi settings (line 83-84)
const char* ssid     = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

// ByteDance ASR API (line 87-88)
const char* asr_api_key = "YOUR_BYTEDANCE_API_KEY";
const char* asr_cluster = "volcengine_input_en";   // English

// Groq LLM API (line 93-94)
const char* openai_apiKey = "YOUR_GROQ_API_KEY";
const char* openai_apiBaseUrl = "https://api.groq.com/openai";

// ElevenLabs TTS API (line 98-99)
const char* elevenlabs_apiKey = "YOUR_ELEVENLABS_API_KEY";
const char* elevenlabs_voiceId = "EXAVITQu4vr4xnSDxMaL";  // Bella voice
```

#### Available ElevenLabs Voices

| Voice ID | Name | Description |
|----------|------|-------------|
| `21m00Tcm4TlvDq8ikWAM` | Rachel | Neutral American female |
| `EXAVITQu4vr4xnSDxMaL` | Bella | Soft American female |
| `ErXwobaYiN019PkySvjV` | Antoni | Well-rounded American male |
| `VR6AewLTigWG4xSOukaG` | Arnold | Crisp American male |
| `pNInz6obpgDQGcFmaJgB` | Adam | Deep American male |
| `yoZ06aMxZJJ28mfd3POQ` | Sam | Dynamic American male |

### Step 6: Board Configuration in Arduino IDE

Go to **Tools** and set:

| Setting | Value |
|---------|-------|
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (or 8MB) |
| Partition Scheme | 8M with SPIFFS |
| PSRAM | OPI PSRAM |
| Upload Speed | 921600 |
| CPU Frequency | 240MHz |

### Step 7: Upload & Run

1. Connect your ESP32-S3 via USB
2. Select the correct **Port** in Arduino IDE
3. Click **Upload** ▶️
4. Open **Serial Monitor** (115200 baud)
5. Wait for WiFi connection and `System Ready` message
6. **Press the BOOT button** to start talking! 🎤

---

## 🎮 How to Use

| Action | What Happens |
|--------|-------------|
| **Press BOOT** (short press) | Start continuous conversation mode |
| **Press BOOT** again | Stop conversation mode |
| **Speak naturally** | The assistant listens, thinks, and replies |
| **Stay silent for 1s** | VAD detects silence and sends your speech |

### OLED Eye States

| Eye State | Meaning |
|-----------|---------|
| 😴 Closed | Idle — waiting for you to press BOOT |
| 👀 Open (Happy) | Listening — speak now! |
| 🤔 Tired | Thinking — processing your question |
| 😄 Laughing | Speaking — playing the AI response |

---

## 🛠️ Customization

### Change the AI Personality

Edit the `systemPrompt` in `chat_asr.ino` (line 118):

```cpp
const char* systemPrompt =
"You are a friendly AI assistant. "
"Be respectful, kind, and helpful. Use simple easy words. "
"Keep answers short (20-30 words max). You can chat about any topic. "
"Always be polite and supportive.";
```

> **Tip**: Keep the prompt under 50 words! Longer prompts use more ESP32 memory and may cause crashes.

### Enable Conversation Memory

Set this flag to `1` (line 45) — but only if you have enough free heap:

```cpp
#define ENABLE_CONVERSATION_MEMORY 1
```

> ⚠️ Conversation memory uses 2-4KB per exchange. If you get crashes, set it back to `0`.

---

## ❓ Troubleshooting

| Problem | Solution |
|---------|----------|
| WiFi shows "auth expired" or "wrong password" | The code already clears stale NVS credentials on boot. Make sure your SSID and password are correct and your router uses **2.4GHz WPA2**. |
| WiFi won't connect (status 6) | Disable WPA3 on your router. Use WPA2-PSK (AES) only. Change router to channel 1, 6, or 11. |
| "Guru Meditation Error" crash | Set `ENABLE_CONVERSATION_MEMORY` to `0`. This is usually a memory issue. |
| TTS fails with HTTP -1 | Check your ElevenLabs API key. The code uses `eleven_turbo_v2_5` model for stability. |
| No sound from speaker | Verify MAX98357A wiring (DIN→GPIO47, BCLK→GPIO48, LRC→GPIO45). Check speaker polarity. |
| Microphone not picking up | INMP441 L/R pin must be connected to **GND** for left channel. Power with 3.3V only. |
| OLED not displaying | Check I2C address (default `0x3C`). Verify SDA→GPIO8, SCL→GPIO9. |

---

## 📂 Project Structure

```
chat_asr/
├── chat_asr.ino              # Main application (WiFi, pipeline, state machine)
├── ArduinoASRChat.cpp/.h     # ByteDance ASR client (WebSocket streaming)
├── ArduinoGPTChat.cpp/.h     # Groq LLM + ElevenLabs TTS client
├── Audio.cpp/.h              # Modified ESP32-audioI2S (MP3/AAC/FLAC playback)
├── I2SAudioPlayer.cpp/.h     # I2S audio output helper
├── FluxGarage_RoboEyes.h     # Animated eye expressions for OLED
├── Adafruit_SSD1306.cpp/.h   # OLED display driver
├── Adafruit_GFX.cpp/.h       # Graphics library
├── wiring_diagram.webp       # Hardware wiring reference image
└── README.md                 # This file
```

---

## 📜 License

This project is open-source under the [MIT License](../../LICENSE).

---

## 🔗 Links

- 🐙 **GitHub**: [github.com/AhmedElsenosy/AI-Assistant](https://github.com/AhmedElsenosy/AI-Assistant)
- 🎮 **Groq Console**: [console.groq.com](https://console.groq.com/)
- 🗣️ **ElevenLabs**: [elevenlabs.io](https://elevenlabs.io/)
- 📡 **ByteDance ASR**: [console.volcengine.com](https://console.volcengine.com/)

---
