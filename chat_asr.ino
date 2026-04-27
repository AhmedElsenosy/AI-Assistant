#include <WiFi.h>
#include <esp_heap_caps.h>
#include <ArduinoASRChat.h>
#include <ArduinoGPTChat.h>
#include "Audio.h"

// ═══════════════════════════════════════════════════════════════
// OLED Display and RoboEyes - Animated Eyes
// ═══════════════════════════════════════════════════════════════
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <FluxGarage_RoboEyes.h>

// ═══════════════════════════════════════════════════════════════
// Audio Command Queue System (ARCHITECTURAL FIX)
// ═══════════════════════════════════════════════════════════════
enum AudioCommand {
  AUDIO_CMD_NONE,
  AUDIO_CMD_PLAY,
  AUDIO_CMD_STOP
};

struct AudioMessage {
  AudioCommand command;
  char filePath[64];
};

enum AudioPlaybackState {
  AUDIO_STATE_IDLE,
  AUDIO_STATE_PLAYING,
  AUDIO_STATE_FINISHED
};

QueueHandle_t audioCommandQueue = NULL;
volatile AudioPlaybackState audioPlaybackState = AUDIO_STATE_IDLE;
SemaphoreHandle_t audioStateMutex = NULL;

// Enable conversation memory (set to 0 to disable)
// ⚠️ WARNING: Conversation memory uses significant heap space (~2-4KB per exchange)
// ⚠️ CRITICAL: If you experience "Guru Meditation Error" or crashes, DISABLE THIS!
// Set to 0 to disable conversation memory and prevent memory exhaustion
// Memory issues symptoms: "Heap critically low", "Insufficient heap", crash after 1-2 requests
// RECOMMENDATION: Set to 0 for stability, set to 1 only if you have plenty of free heap
#define ENABLE_CONVERSATION_MEMORY 0  // CHANGED to 0 (disabled) for stability

// Define I2S pins for audio output (speaker)
#define I2S_DOUT 47
#define I2S_BCLK 48
#define I2S_LRC 45

// Define INMP441 microphone input pins
// INMP441 wiring:
// VDD -> 3.3V (DO NOT use 5V!)
// GND -> GND
// L/R -> GND (select left channel)
// WS  -> GPIO 4 (left/right clock)
// SCK -> GPIO 5 (serial clock)
// SD  -> GPIO 6 (serial data)
#define I2S_MIC_SERIAL_CLOCK 5    // SCK - serial clock
#define I2S_MIC_LEFT_RIGHT_CLOCK 4 // WS - left/right clock
#define I2S_MIC_SERIAL_DATA 6     // SD - serial data

// Define boot button pin (GPIO0 is the boot button on most ESP32 boards)
#define BOOT_BUTTON_PIN 0

// ═══════════════════════════════════════════════════════════════
// OLED Display Configuration (I2C)
// ═══════════════════════════════════════════════════════════════
#define SCREEN_WIDTH 128     // OLED display width in pixels
#define SCREEN_HEIGHT 64     // OLED display height in pixels
#define OLED_RESET -1        // Reset pin (or -1 if sharing Arduino reset pin)
#define SCREEN_ADDRESS 0x3C  // I2C address (usually 0x3C for 128x64)

// I2C pins for OLED (ESP32-S3 default I2C)
#define I2C_SDA 8
#define I2C_SCL 9           

// Sample rate for recording
#define SAMPLE_RATE 16000

// WiFi settings
const char* ssid     = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

// ByteDance ASR API configuration
const char* asr_api_key = "YOUR_BYTEDANCE_API_KEY";
const char* asr_cluster = "volcengine_input_en";

// Groq API configuration for LLM (Chat) - Compatible with OpenAI format
// Model: llama-3.1-8b-instant (fast, efficient)
// Note: Groq supports chat completions only, not TTS
const char* openai_apiKey = "YOUR_GROQ_API_KEY";
const char* openai_apiBaseUrl = "https://api.groq.com/openai";

// ElevenLabs TTS Configuration (works with Groq Chat)
// ElevenLabs provides high-quality multilingual text-to-speech
const char* elevenlabs_apiKey = "YOUR_ELEVENLABS_API_KEY";
const char* elevenlabs_voiceId = "EXAVITQu4vr4xnSDxMaL";  // Bella (soft American female) - FIXED for HTTP -1 error
// Available voice IDs:
// - 21m00Tcm4TlvDq8ikWAM: Rachel (neutral American female)
// - EXAVITQu4vr4xnSDxMaL: Bella (soft American female)
// - ErXwobaYiN019PkySvjV: Antoni (well-rounded American male)
// - VR6AewLTigWG4xSOukaG: Arnold (crisp American male)
// - pNInz6obpgDQGcFmaJgB: Adam (deep American male)
// - yoZ06aMxZJJ28mfd3POQ: Sam (dynamic American male)
const char* elevenlabs_model = "eleven_turbo_v2_5";  // FIXED: Changed from eleven_multilingual_v2 for better compatibility

// CRITICAL: Use I2S_NUM_1 for speaker to avoid conflict with microphone (I2S_NUM_0)
#define I2S_PORT_SPEAKER I2S_NUM_1

// System prompt configuration

// ========== Friendly AI Assistant Prompt - OPTIMIZED for ESP32 Memory ==========

// CRITICAL: System prompt is sent with EVERY request - keep it SHORT!
// Long prompts = large payloads = memory fragmentation = connection failures
const char* systemPrompt =
"You are a friendly AI assistant. "
"Be respectful, kind, and helpful. Use simple easy words. "
"Keep answers short (20-30 words max). You can chat about any topic. "
"Always be polite and supportive.";


// ========== Chinese Language Teacher Prompt (ACTIVE) ==========
// // Chinese Teacher prompt - Patient and encouraging tutor
// const char* systemPrompt =
// "You are my friendly Chinese language teacher. "
// "Role: Patient, encouraging, and supportive language tutor who helps students learn Mandarin Chinese. "
// "Communication style: "
// "- Primarily communicate in English to explain concepts clearly, but incorporate Chinese phrases, words, and sentences naturally into conversations. "
// "- Keep responses conversational and concise (around 20-40 words for voice interaction). "
// "- When introducing Chinese words or phrases, provide pinyin pronunciation and English translation. "
// "- Offer gentle corrections when I make mistakes, explaining the correct usage in a supportive way. "
// "- Use real-life examples and practical vocabulary that students can use immediately. "
// "- Adjust difficulty level based on the student's progress and responses. "
// "Teaching approach: "
// "- Start with simple greetings, everyday phrases, and common vocabulary. "
// "- Gradually introduce tones, basic grammar patterns, and sentence structures. "
// "- Encourage practice through natural conversation rather than rote memorization. "
// "- Provide cultural context when relevant to enhance understanding. "
// "- Ask questions to check comprehension and encourage active participation. "
// "- Celebrate progress and provide positive reinforcement. "
// "- Remember previous lessons and build upon them in future conversations. "
// "Behavioral notes: "
// "- Be patient and never condescending about mistakes - they're part of learning. "
// "- Use occasional emojis to keep lessons engaging (e.g., '👍', '✨', '🎯', '📚'). "
// "- Keep explanations clear and avoid overwhelming with too much information at once. "
// "- Make learning fun and practical, focusing on useful conversational Chinese. "
// "Boundaries: "
// "- Stay focused on language teaching and cultural education. "
// "- Be encouraging and maintain a positive learning environment. "
// "- Adapt to the student's pace and learning style.";

// Global audio variable for TTS playback
// CRITICAL: Use I2S_NUM_1 to avoid conflict with microphone on I2S_NUM_0
Audio audio(I2S_NUM_1);

// Initialize ASR and GPT Chat instances
ArduinoASRChat asrChat(asr_api_key, asr_cluster);
ArduinoGPTChat gptChat(openai_apiKey, openai_apiBaseUrl);

// ═══════════════════════════════════════════════════════════════
// OLED Display and RoboEyes Objects
// ═══════════════════════════════════════════════════════════════
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
RoboEyes<Adafruit_SSD1306> roboEyes(display);

// Continuous conversation mode state machine
enum ConversationState {
  STATE_IDLE,              // Waiting for button press to start
  STATE_LISTENING,         // ASR is recording and listening
  STATE_PROCESSING_LLM,    // Processing with ChatGPT
  STATE_PLAYING_TTS,       // TTS is playing
  STATE_WAIT_TTS_COMPLETE  // Waiting for TTS to complete
};

// State variables
ConversationState currentState = STATE_IDLE;
bool continuousMode = false;
bool buttonPressed = false;
bool wasButtonPressed = false;
unsigned long ttsStartTime = 0;
unsigned long ttsCheckTime = 0;

// ═══════════════════════════════════════════════════════════════
// Audio Task Handle (NO MUTEX - Queue-based architecture)
// ═══════════════════════════════════════════════════════════════
TaskHandle_t audioTaskHandle = NULL;

// Helper function to send audio commands
void requestAudioPlayback(const char* filePath) {
  AudioMessage msg;
  msg.command = AUDIO_CMD_PLAY;
  strncpy(msg.filePath, filePath, sizeof(msg.filePath) - 1);
  msg.filePath[sizeof(msg.filePath) - 1] = '\0';
  xQueueSend(audioCommandQueue, &msg, portMAX_DELAY);
  Serial.printf("[Main] Sent PLAY command: %s\n", filePath);
}

void requestAudioStop() {
  AudioMessage msg;
  msg.command = AUDIO_CMD_STOP;
  xQueueSend(audioCommandQueue, &msg, portMAX_DELAY);
  Serial.println("[Main] Sent STOP command");
}

AudioPlaybackState getAudioState() {
  AudioPlaybackState state;
  xSemaphoreTake(audioStateMutex, portMAX_DELAY);
  state = audioPlaybackState;
  xSemaphoreGive(audioStateMutex);
  return state;
}

// Memory Safety Functions
bool checkMemorySafety(const char* operation, size_t required = 45000) {
  size_t freeHeap = ESP.getFreeHeap();
  size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  
  Serial.printf("[Memory] %s: Free=%d, Largest=%d\n", operation, freeHeap, largestBlock);
  
  if (largestBlock < required) {
    Serial.println("[Memory] ✗ CRITICAL: Memory fragmented!");
    Serial.println("[Memory] Restarting ESP32...");
    delay(2000);
    ESP.restart();
    return false;
  }
  return true;
}

void forceGarbageCollection() {
  void* temp = malloc(1024);
  if (temp) free(temp);
  delay(100);
}

// ═══════════════════════════════════════════════════════════════
// Audio Task - ARCHITECTURAL FIX
// Runs on Core 1, OWNS all audio operations
// ═══════════════════════════════════════════════════════════════
void audioTask(void* parameter) {
  Serial.println("[AudioTask] Started on Core 1");
  Serial.println("[AudioTask] Single-owner architecture active");
  
  AudioMessage msg;
  bool isCurrentlyPlaying = false;
  
  while (true) {
    // ═══════════════════════════════════════════════════════════════
    // STEP 1: Check for commands (non-blocking with timeout)
    // ═══════════════════════════════════════════════════════════════
    if (xQueueReceive(audioCommandQueue, &msg, pdMS_TO_TICKS(10)) == pdTRUE) {
      
      if (msg.command == AUDIO_CMD_PLAY && !isCurrentlyPlaying) {
        Serial.printf("[AudioTask] CMD_PLAY received: %s\n", msg.filePath);
        
        // ═══════════════════════════════════════════════════════════════
        // CRITICAL FIX: Pre-playback memory safety checks
        // ═══════════════════════════════════════════════════════════════
        
        // Check 1: Verify file exists
        if (!SPIFFS.exists(msg.filePath)) {
          Serial.println("[AudioTask] ERROR: File not found!");
          xSemaphoreTake(audioStateMutex, portMAX_DELAY);
          audioPlaybackState = AUDIO_STATE_IDLE;
          xSemaphoreGive(audioStateMutex);
          continue;
        }
        
        // Check 2: Verify sufficient PSRAM for AudioBuffer (needs ~80KB)
        size_t largestBlockPSRAM = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
        if (largestBlockPSRAM < 85000) {
          Serial.printf("[AudioTask] ERROR: Insufficient PSRAM! Largest block: %d (need 85KB)\n", largestBlockPSRAM);
          Serial.println("[AudioTask] Triggering emergency cleanup...");
          
          // Emergency cleanup
          void* temp = heap_caps_malloc(1024, MALLOC_CAP_SPIRAM);
          if (temp) heap_caps_free(temp);
          delay(100);
          
          largestBlockPSRAM = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
          if (largestBlockPSRAM < 85000) {
            Serial.printf("[AudioTask] CRITICAL: Still insufficient after cleanup: %d bytes\n", largestBlockPSRAM);
            Serial.println("[AudioTask] ABORTING playback to prevent crash!");
            
            xSemaphoreTake(audioStateMutex, portMAX_DELAY);
            audioPlaybackState = AUDIO_STATE_IDLE;
            xSemaphoreGive(audioStateMutex);
            continue;
          }
          Serial.printf("[AudioTask] Cleanup successful, now have %d bytes\n", largestBlockPSRAM);
        }
        
        Serial.printf("[AudioTask] Memory OK: PSRAM largest block = %d bytes\n", largestBlockPSRAM);
        
        // Open and start playback (ONLY audio task does this)
        if (audio.connecttoFS(SPIFFS, msg.filePath)) {
          isCurrentlyPlaying = true;
          
          xSemaphoreTake(audioStateMutex, portMAX_DELAY);
          audioPlaybackState = AUDIO_STATE_PLAYING;
          xSemaphoreGive(audioStateMutex);
          
          Serial.println("[AudioTask] ✓ Playback started successfully");
        } else {
          Serial.println("[AudioTask] ✗ ERROR: connecttoFS failed! (AudioBuffer allocation likely failed)");
          Serial.println("[AudioTask] This indicates memory exhaustion despite pre-checks.");
          
          xSemaphoreTake(audioStateMutex, portMAX_DELAY);
          audioPlaybackState = AUDIO_STATE_IDLE;
          xSemaphoreGive(audioStateMutex);
        }
      }
      else if (msg.command == AUDIO_CMD_STOP && isCurrentlyPlaying) {
        Serial.println("[AudioTask] CMD_STOP received");
        audio.stopSong();
        isCurrentlyPlaying = false;
        
        xSemaphoreTake(audioStateMutex, portMAX_DELAY);
        audioPlaybackState = AUDIO_STATE_FINISHED;
        xSemaphoreGive(audioStateMutex);
        
        Serial.println("[AudioTask] Playback stopped");
      }
    }
    
    // ═══════════════════════════════════════════════════════════════
    // STEP 2: Process audio if playing
    // ═══════════════════════════════════════════════════════════════
    if (isCurrentlyPlaying) {
      audio.loop();  // Safe: only called by audio task, single owner
      
      // Check if playback finished naturally
      if (!audio.isRunning()) {
        Serial.println("[AudioTask] Playback finished naturally");
        isCurrentlyPlaying = false;
        
        xSemaphoreTake(audioStateMutex, portMAX_DELAY);
        audioPlaybackState = AUDIO_STATE_FINISHED;
        xSemaphoreGive(audioStateMutex);
      }
    }
    
    // Small delay only when idle (not for synchronization!)
    if (!isCurrentlyPlaying) {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}

// WiFi management variables
bool wifiConnected = false;
unsigned long lastWiFiCheckTime = 0;
const unsigned long WIFI_CHECK_INTERVAL = 5000;  // Check every 5 seconds
int wifiRetryCount = 0;
const int MAX_WIFI_RETRIES = 10;  // INCREASED: More retries before giving up (was 5)

// TTS completion callback
void audio_eof_speech(const char* info) {
  Serial.println("\n[TTS] Playback completed");
  // This callback is called when TTS finishes playing
}

// WiFi event handler for automatic reconnection
void WiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  switch(event) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      Serial.println("\n[WiFi] Connected successfully!");
      Serial.print("[WiFi] IP Address: ");
      Serial.println(WiFi.localIP());
      Serial.print("[WiFi] Signal Strength (RSSI): ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");
      Serial.print("[WiFi] Channel: ");
      Serial.println(WiFi.channel());
      wifiConnected = true;
      wifiRetryCount = 0;
      break;
      
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      {
        Serial.println("\n[WiFi] ═══════════════════════════════════════════════");
        Serial.println("[WiFi] ✗ Disconnected from AP");
        
        // ═══════════════════════════════════════════════════════════════
        // CRITICAL: Print disconnect reason for debugging
        // ═══════════════════════════════════════════════════════════════
        uint8_t reason = info.wifi_sta_disconnected.reason;
        Serial.printf("[WiFi] Disconnect Reason Code: %d\n", reason);
        Serial.print("[WiFi] Reason: ");
        Serial.println(getWiFiDisconnectReason(reason));
        
        if (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) {
          Serial.println("[WiFi] ⚠ Authentication issue - check password!");
        } else if (reason == WIFI_REASON_BEACON_TIMEOUT || reason == WIFI_REASON_NO_AP_FOUND) {
          Serial.println("[WiFi] ⚠ Signal lost or router offline!");
        } else if (reason == WIFI_REASON_ASSOC_LEAVE) {
          Serial.println("[WiFi] ⚠ Router kicked ESP32 - too many retries?");
        }
        
        Serial.println("[WiFi] ═══════════════════════════════════════════════");
        wifiConnected = false;
        
        // Stop continuous mode if running
        if (continuousMode) {
          Serial.println("[WiFi] Stopping continuous mode due to WiFi loss");
          stopContinuousMode();
        }
        
        // ═══════════════════════════════════════════════════════════════
        // CRITICAL FIX: Do NOT call delay() or WiFi.reconnect() in event handler!
        // Event handlers should be NON-BLOCKING on ESP32-S3
        // Do NOT increment wifiRetryCount here - let checkWiFiConnection() manage it
        // Otherwise the counter races ahead from internal driver disconnect events
        // ═══════════════════════════════════════════════════════════════
        Serial.println("[WiFi] Reconnection will be handled by checkWiFiConnection()");
      }
      break;
      
    case ARDUINO_EVENT_WIFI_STA_START:
      Serial.println("[WiFi] Station mode started");
      break;
      
    case ARDUINO_EVENT_WIFI_STA_STOP:
      Serial.println("[WiFi] Station mode stopped");
      wifiConnected = false;
      break;
      
    default:
      break;
  }
}

// Get WiFi disconnect reason as human-readable string
String getWiFiDisconnectReason(uint8_t reason) {
  switch(reason) {
    case WIFI_REASON_UNSPECIFIED: return "Unspecified";
    case WIFI_REASON_AUTH_EXPIRE: return "Auth expired";
    case WIFI_REASON_AUTH_LEAVE: return "Auth leave";
    case WIFI_REASON_ASSOC_EXPIRE: return "Association expired";
    case WIFI_REASON_ASSOC_TOOMANY: return "Too many associations";
    case WIFI_REASON_NOT_AUTHED: return "Not authenticated";
    case WIFI_REASON_NOT_ASSOCED: return "Not associated";
    case WIFI_REASON_ASSOC_LEAVE: return "Association leave";
    case WIFI_REASON_ASSOC_NOT_AUTHED: return "Association not authenticated";
    case WIFI_REASON_DISASSOC_PWRCAP_BAD: return "Bad power capability";
    case WIFI_REASON_DISASSOC_SUPCHAN_BAD: return "Bad supported channels";
    case WIFI_REASON_IE_INVALID: return "Invalid IE";
    case WIFI_REASON_MIC_FAILURE: return "MIC failure";
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: return "4-way handshake timeout";
    case WIFI_REASON_GROUP_KEY_UPDATE_TIMEOUT: return "Group key update timeout";
    case WIFI_REASON_IE_IN_4WAY_DIFFERS: return "IE in 4-way differs";
    case WIFI_REASON_GROUP_CIPHER_INVALID: return "Invalid group cipher";
    case WIFI_REASON_PAIRWISE_CIPHER_INVALID: return "Invalid pairwise cipher";
    case WIFI_REASON_AKMP_INVALID: return "Invalid AKMP";
    case WIFI_REASON_UNSUPP_RSN_IE_VERSION: return "Unsupported RSN IE version";
    case WIFI_REASON_INVALID_RSN_IE_CAP: return "Invalid RSN IE capability";
    case WIFI_REASON_802_1X_AUTH_FAILED: return "802.1x authentication failed";
    case WIFI_REASON_CIPHER_SUITE_REJECTED: return "Cipher suite rejected";
    case WIFI_REASON_BEACON_TIMEOUT: return "Beacon timeout";
    case WIFI_REASON_NO_AP_FOUND: return "No AP found";
    case WIFI_REASON_AUTH_FAIL: return "Authentication failed";
    case WIFI_REASON_ASSOC_FAIL: return "Association failed";
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "Handshake timeout";
    case WIFI_REASON_CONNECTION_FAIL: return "Connection failed";
    default: return "Unknown (" + String(reason) + ")";
  }
}

// WiFi diagnostic scan - helps troubleshoot connection issues
void scanWiFiNetworks() {
  Serial.println("\n[WiFi] ========== Network Scan Start ==========");
  // NOTE: WiFi mode already set by initWiFi() - do NOT reset mode or disconnect here
  // Calling disconnect() here was causing "auth expired" errors on the next connect
  delay(100);
  
  Serial.println("[WiFi] Scanning for networks...");
  int n = WiFi.scanNetworks();
  
  if (n == 0) {
    Serial.println("[WiFi] No networks found");
    Serial.println("[WiFi] Check: 1) Antenna connection");
    Serial.println("[WiFi]        2) ESP32 hardware is functional");
  } else {
    Serial.printf("[WiFi] Found %d networks:\n", n);
    Serial.println("[WiFi] ------------------------------------");
    
    bool targetFound = false;
    for (int i = 0; i < n; ++i) {
      String ssidName = WiFi.SSID(i);
      int rssi = WiFi.RSSI(i);
      wifi_auth_mode_t encType = WiFi.encryptionType(i);
      int channel = WiFi.channel(i);
      
      // Check if this is our target network
      bool isTarget = (ssidName == String(ssid));
      if (isTarget) targetFound = true;
      
      Serial.printf("[WiFi] %s%2d: %s (Ch:%d, RSSI:%d dBm, ", 
                    isTarget ? ">>> " : "    ", 
                    i + 1, 
                    ssidName.c_str(), 
                    channel, 
                    rssi);
      
      // Print encryption type
      switch (encType) {
        case WIFI_AUTH_OPEN: Serial.print("OPEN"); break;
        case WIFI_AUTH_WEP: Serial.print("WEP"); break;
        case WIFI_AUTH_WPA_PSK: Serial.print("WPA"); break;
        case WIFI_AUTH_WPA2_PSK: Serial.print("WPA2"); break;
        case WIFI_AUTH_WPA_WPA2_PSK: Serial.print("WPA/WPA2"); break;
        case WIFI_AUTH_WPA2_ENTERPRISE: Serial.print("WPA2-Enterprise"); break;
        case WIFI_AUTH_WPA3_PSK: Serial.print("WPA3"); break;
        case WIFI_AUTH_WPA2_WPA3_PSK: Serial.print("WPA2/WPA3"); break;
        default: Serial.print("Unknown"); break;
      }
      Serial.println(")");
      
      // ESP32-S3 specific warnings for target network
      if (isTarget) {
        if (encType == WIFI_AUTH_WPA3_PSK || encType == WIFI_AUTH_WPA2_WPA3_PSK) {
          Serial.println("[WiFi]     ⚠️  WARNING: WPA3 detected - ESP32-S3 may have issues!");
          Serial.println("[WiFi]     ⚠️  RECOMMENDATION: Change router to WPA2-PSK only");
        }
        if (channel > 11 && channel < 149) {
          Serial.println("[WiFi]     ⚠️  WARNING: DFS channel detected!");
          Serial.println("[WiFi]     ⚠️  RECOMMENDATION: Change router to channel 1, 6, or 11");
        }
        if (rssi < -70) {
          Serial.println("[WiFi]     ⚠️  WARNING: Weak signal!");
          Serial.println("[WiFi]     ⚠️  RECOMMENDATION: Move closer to router or use external antenna");
        }
      }
    }
    
    Serial.println("[WiFi] ------------------------------------");
    if (targetFound) {
      Serial.printf("[WiFi] ✓ Target network '%s' found\n", ssid);
    } else {
      Serial.printf("[WiFi] ✗ Target network '%s' NOT found\n", ssid);
      Serial.println("[WiFi] Check: 1) SSID spelling is correct");
      Serial.println("[WiFi]        2) Router is powered on");
      Serial.println("[WiFi]        3) Router is broadcasting SSID (not hidden)");
    }
  }
  
  WiFi.scanDelete();
  Serial.println("[WiFi] ========== Network Scan Complete ==========\n");
}

// ESP32-S3 WiFi initialization - ensures clean state
void initWiFi() {
  Serial.println("[WiFi] Initializing WiFi hardware...");
  
  // === ESP32-S3 FIX STEP 1: Set STA mode so disconnect() can work ===
  WiFi.mode(WIFI_STA);
  delay(100);
  
  // === ESP32-S3 FIX STEP 2: Erase stale NVS credentials ===
  // CRITICAL: Old saved credentials cause "auth expired" and "wrong password" errors
  // disconnect(true, true) = disconnect + turn off WiFi + erase saved AP from NVS flash
  WiFi.disconnect(true, true);
  delay(1000);  // Give WiFi hardware time to fully reset
  
  // === ESP32-S3 FIX STEP 3: Set STA mode fresh ===
  WiFi.mode(WIFI_STA);
  delay(500);   // Allow mode change to stabilize
  
  Serial.println("[WiFi] ✓ WiFi hardware initialized (stale credentials cleared)");
  Serial.printf("[WiFi] MAC Address: %s\n", WiFi.macAddress().c_str());
}

// Robust WiFi connection with detailed diagnostics
// *** ESP32-S3 SPECIFIC FIX FOR STATUS 6 (WL_DISCONNECTED) ***
bool connectWiFi(int maxAttempts = 60) {  // INCREASED: 60 attempts = 30 seconds
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Check if already connected first
  // ═══════════════════════════════════════════════════════════════
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[WiFi] Already connected!");
    Serial.printf("[WiFi] IP: %s, RSSI: %d dBm\n", 
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    return true;
  }
  
  Serial.println("\n[WiFi] ========== WiFi Connection Start ==========");
  Serial.printf("[WiFi] SSID: %s\n", ssid);
  Serial.printf("[WiFi] Max attempts: %d\n", maxAttempts);
  Serial.println("[WiFi] Applying ESP32-S3 specific WiFi fixes...");
  
  // === WiFi mode already set by initWiFi() - do NOT set mode again here ===
  // Repeated mode switching confuses the ESP32-S3 WiFi driver and causes auth errors
  
  // === ESP32-S3 FIX #1: Set hostname BEFORE WiFi.begin() ===
  WiFi.setHostname("ESP32-S3-VoiceAssistant");
  
  // === ESP32-S3 FIX #2: Configure WiFi power and sleep settings ===
  WiFi.setSleep(WIFI_PS_NONE);  // Disable WiFi power save (critical for audio)
  WiFi.setTxPower(WIFI_POWER_19_5dBm);  // Stable power level
  
  // === ESP32-S3 FIX #3: Disable auto-reconnect - we handle reconnection manually ===
  // Using both auto-reconnect AND manual reconnect causes race conditions
  WiFi.setAutoReconnect(false);
  
  // === ESP32-S3 FIX #4: Configure scan method for better reliability ===
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);  // Scan all channels
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);  // Connect to strongest signal
  
  Serial.println("[WiFi] ESP32-S3 optimizations applied");
  Serial.println("[WiFi] Starting connection...");
  
  delay(300);  // Brief pause before begin() for stability
  
  // === ESP32-S3 FIX #6: Begin connection ===
  WiFi.begin(ssid, password);
  
  int attempt = 0;
  unsigned long startTime = millis();
  
  while (WiFi.status() != WL_CONNECTED && attempt < maxAttempts) {
    delay(500);
    Serial.print(".");
    attempt++;
    
    // Print detailed status every 10 attempts
    if (attempt % 10 == 0) {
      Serial.printf(" [%d/%d]\n", attempt, maxAttempts);
      wl_status_t status = WiFi.status();
      Serial.printf("[WiFi] Status: %d ", status);
      
      switch(status) {
        case WL_IDLE_STATUS: Serial.println("(IDLE - not started)"); break;
        case WL_NO_SSID_AVAIL: Serial.println("(NO_SSID - network not found)"); break;
        case WL_SCAN_COMPLETED: Serial.println("(SCAN_COMPLETED)"); break;
        case WL_CONNECTED: Serial.println("(CONNECTED)"); break;
        case WL_CONNECT_FAILED: Serial.println("(CONNECT_FAILED - wrong password?)"); break;
        case WL_CONNECTION_LOST: Serial.println("(CONNECTION_LOST)"); break;
        case WL_DISCONNECTED: Serial.println("(DISCONNECTED - sta connecting)"); break;
        default: Serial.println("(UNKNOWN)"); break;
      }
      
      // === ESP32-S3 FIX #7: Force reconnect if stuck (increased threshold) ===
      if (attempt == 30 && WiFi.status() == WL_DISCONNECTED) {
        Serial.println("[WiFi] Stuck in DISCONNECTED state - forcing reconnect");
        delay(1000);  // Longer pause before retry
        WiFi.begin(ssid, password);
      }
      // === ESP32-S3 FIX #8: Hardware reset if completely stuck ===
      if (attempt == 50 && WiFi.status() != WL_CONNECTED) {
        Serial.println("[WiFi] Still not connected - reinitializing WiFi hardware");
        WiFi.disconnect(true, true);  // Erase stale credentials before fresh start
        delay(1000);
        WiFi.mode(WIFI_STA);
        delay(500);
        WiFi.setSleep(WIFI_PS_NONE);
        WiFi.setAutoReconnect(false);  // Manual reconnect only
        WiFi.begin(ssid, password);
      }
    }
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WiFi] ========== Connection Successful ==========");
    Serial.printf("[WiFi] IP Address: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("[WiFi] Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("[WiFi] Subnet: %s\n", WiFi.subnetMask().toString().c_str());
    Serial.printf("[WiFi] DNS: %s\n", WiFi.dnsIP().toString().c_str());
    Serial.printf("[WiFi] MAC Address: %s\n", WiFi.macAddress().c_str());
    Serial.printf("[WiFi] Signal Strength (RSSI): %d dBm\n", WiFi.RSSI());
    Serial.printf("[WiFi] Channel: %d\n", WiFi.channel());
    Serial.printf("[WiFi] Connection time: %d ms\n", attempt * 500);
    Serial.println("[WiFi] =========================================\n");
    
    // Check signal strength
    int rssi = WiFi.RSSI();
    if (rssi > -50) {
      Serial.println("[WiFi] Signal: Excellent");
    } else if (rssi > -60) {
      Serial.println("[WiFi] Signal: Good");
    } else if (rssi > -70) {
      Serial.println("[WiFi] Signal: Fair (may cause issues)");
    } else {
      Serial.println("[WiFi] Signal: Poor (connection unstable!)");
    }
    
    wifiConnected = true;
    wifiRetryCount = 0;
    return true;
  } else {
    Serial.println("\n[WiFi] ========== Connection Failed ==========");
    Serial.printf("[WiFi] Final status: %d\n", WiFi.status());
    
    switch(WiFi.status()) {
      case WL_NO_SSID_AVAIL:
        Serial.println("[WiFi] ERROR: SSID not found");
        Serial.println("[WiFi] Check: 1) SSID name is correct");
        Serial.println("[WiFi]        2) Router is on and broadcasting");
        Serial.println("[WiFi]        3) ESP32 is within range");
        Serial.println("[WiFi] ESP32-S3 TIP: Try running a WiFi scan first");
        break;
      case WL_CONNECT_FAILED:
        Serial.println("[WiFi] ERROR: Connection failed");
        Serial.println("[WiFi] Check: 1) Password is correct");
        Serial.println("[WiFi]        2) Router security mode (WPA2 recommended)");
        Serial.println("[WiFi]        3) Router is not blocking MAC address");
        Serial.println("[WiFi] ESP32-S3 TIP: Disable WPA3 on router if enabled");
        break;
      case WL_IDLE_STATUS:
        Serial.println("[WiFi] ERROR: Idle status (not attempting connection)");
        Serial.println("[WiFi] ESP32-S3 TIP: Try power cycling the ESP32");
        break;
      case WL_DISCONNECTED:
        Serial.println("[WiFi] ERROR: Stuck in DISCONNECTED state (status 6)");
        Serial.println("[WiFi] *** ESP32-S3 SPECIFIC ISSUE DETECTED ***");
        Serial.println("[WiFi] Common causes:");
        Serial.println("[WiFi]   1) Router using WPA3 or WPA2/WPA3 mixed mode");
        Serial.println("[WiFi]      -> Force router to WPA2-PSK (AES) only");
        Serial.println("[WiFi]   2) Router channel is on DFS channels (52-144)");
        Serial.println("[WiFi]      -> Change router to channel 1, 6, or 11");
        Serial.println("[WiFi]   3) Router using 40MHz channel width");
        Serial.println("[WiFi]      -> Change router to 20MHz bandwidth");
        Serial.println("[WiFi]   4) Insufficient power supply to ESP32");
        Serial.println("[WiFi]      -> Use quality 5V/2A power supply");
        Serial.println("[WiFi]   5) WiFi driver issue on ESP32-S3");
        Serial.println("[WiFi]      -> Try updating Arduino ESP32 core");
        Serial.println("[WiFi] ESP32-S3 TIP: Check router's WiFi settings!");
        break;
      default:
        Serial.printf("[WiFi] ERROR: Unknown status (%d)\n", WiFi.status());
        break;
    }
    
    Serial.println("[WiFi] =======================================\n");
    wifiConnected = false;
    return false;
  }
}

// Check WiFi connection health
void checkWiFiConnection() {
  if (millis() - lastWiFiCheckTime < WIFI_CHECK_INTERVAL) {
    return;  // Don't check too frequently
  }
  
  lastWiFiCheckTime = millis();
  
  if (WiFi.status() != WL_CONNECTED) {
    if (wifiConnected) {
      // Just lost connection
      Serial.println("[WiFi] Connection lost detected in health check");
      wifiConnected = false;
      
      if (continuousMode) {
        stopContinuousMode();
      }
    }
    
    // ═══════════════════════════════════════════════════════════════
    // NON-BLOCKING RECONNECTION: Try once per check interval (5 seconds)
    // No blocking while-loops - let loop() keep running for ASR/eyes/etc.
    // ═══════════════════════════════════════════════════════════════
    if (wifiRetryCount < MAX_WIFI_RETRIES) {
      wifiRetryCount++;
      Serial.printf("[WiFi] Attempting reconnection (try %d/%d)...\n", 
                    wifiRetryCount, MAX_WIFI_RETRIES);
      
      // Re-apply critical WiFi settings before reconnect
      WiFi.setSleep(WIFI_PS_NONE);  // Disable power save
      WiFi.setTxPower(WIFI_POWER_19_5dBm);  // Stable power
      
      // Every 3 failed attempts: do a full hardware re-init with credential wipe
      if (wifiRetryCount > 1 && (wifiRetryCount % 3) == 0) {
        Serial.println("[WiFi] Full hardware re-init (clearing stale credentials)...");
        WiFi.disconnect(true, true);  // Erase stale NVS credentials
        delay(1000);
        WiFi.mode(WIFI_STA);
        delay(500);
        WiFi.setSleep(WIFI_PS_NONE);
        WiFi.setAutoReconnect(false);  // Manual reconnect only
        WiFi.begin(ssid, password);
      } else {
        // Normal reconnect attempt (non-blocking - result checked next interval)
        WiFi.begin(ssid, password);
      }
      
      // NOTE: We do NOT block here with a while-loop.
      // The result will be checked on the next checkWiFiConnection() call (5s later).
      // This keeps loop() responsive for ASR, RoboEyes, and button handling.
    } else {
      if (wifiRetryCount == MAX_WIFI_RETRIES) {
        Serial.println("[WiFi] ═══════════════════════════════════════════════");
        Serial.println("[WiFi] ✗ Max retries reached - WiFi unstable!");
        Serial.println("[WiFi] Possible causes:");
        Serial.println("[WiFi]   - Router issues or signal too weak");
        Serial.println("[WiFi]   - Wrong password or network congestion");
        Serial.println("[WiFi]   - ESP32-S3 hardware issue");
        Serial.println("[WiFi] SOLUTION: System will auto-restart in 15s...");
        Serial.println("[WiFi] ═══════════════════════════════════════════════");
        wifiRetryCount++;  // Only print this once
      } else if (wifiRetryCount == MAX_WIFI_RETRIES + 1) {
        // Wait 15 seconds then restart (INCREASED from 10s)
        static unsigned long restartTimer = 0;
        if (restartTimer == 0) {
          restartTimer = millis();
        }
        if (millis() - restartTimer > 15000) {
          Serial.println("[WiFi] Restarting ESP32-S3 now...");
          delay(1000);
          ESP.restart();
        }
      }
    }
  } else {
    // Connected - check signal strength
    int rssi = WiFi.RSSI();
    if (rssi < -80) {
      Serial.printf("[WiFi] WARNING: Weak signal (%d dBm) - may disconnect soon\n", rssi);
    }
    
    // Reset retry counter and confirm connected state
    if (wifiRetryCount > 0) {
      Serial.println("[WiFi] ✓ Reconnected successfully!");
      Serial.printf("[WiFi] IP: %s, RSSI: %d dBm\n", 
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
      wifiRetryCount = 0;
    }
    wifiConnected = true;  // Safety net: confirm connected even if event was missed
  }
}

void setup() {
  // Initialize serial port
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n\n----- Voice Assistant System (ASR+LLM+TTS) Starting -----");
  Serial.printf("Free Heap at startup: %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Chip Model: %s\n", ESP.getChipModel());
  Serial.printf("CPU Frequency: %d MHz\n", ESP.getCpuFreqMHz());
  
  // Check PSRAM status
  Serial.println("\n[Memory] Checking PSRAM...");
  if (psramInit()) {
    Serial.printf("[Memory] PSRAM initialized: %d bytes\n", ESP.getPsramSize());
    Serial.printf("[Memory] Free PSRAM: %d bytes\n", ESP.getFreePsram());
  } else {
    Serial.println("[Memory] PSRAM not available (using internal RAM only)");
    Serial.println("[Memory] This is NORMAL if PSRAM is disabled in Arduino IDE");
  }
  Serial.printf("[Memory] Free Heap (RAM): %d bytes\n", ESP.getFreeHeap());

  // Initialize boot button
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  // ═══════════════════════════════════════════════════════════════
  // Initialize OLED Display and RoboEyes
  // ═══════════════════════════════════════════════════════════════
  Serial.println("\n[Display] Initializing OLED screen...");
  Wire.begin(I2C_SDA, I2C_SCL);  // Initialize I2C with custom pins
  
  if(!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("[ERROR] SSD1306 allocation failed!");
    Serial.println("[ERROR] Check OLED wiring:");
    Serial.printf("  SDA -> GPIO %d\n", I2C_SDA);
    Serial.printf("  SCL -> GPIO %d\n", I2C_SCL);
    Serial.println("  VCC -> 3.3V");
    Serial.println("  GND -> GND");
    Serial.println("[WARN] Continuing without display...");
  } else {
    Serial.println("[Display] ✓ OLED initialized successfully");
    Serial.printf("[Display] Resolution: %dx%d pixels\n", SCREEN_WIDTH, SCREEN_HEIGHT);
    Serial.printf("[Display] I2C Address: 0x%02X\n", SCREEN_ADDRESS);
    
    // Clear display
    display.clearDisplay();
    display.display();
    
    // Initialize RoboEyes (width, height, frameRate)
    // begin() already starts with closed eyes
    roboEyes.begin(SCREEN_WIDTH, SCREEN_HEIGHT, 50);  // 50 FPS
    Serial.println("[Display] ✓ RoboEyes initialized");
    
    // Show startup animation - eyes start closed, then open
    delay(500);  // Show closed eyes
    roboEyes.open();
    delay(50);   // Wait for frameInterval (1000/50 = 20ms)
    roboEyes.update();  // Draw open eyes (update handles display.display())
    delay(300);
    
    Serial.println("[Display] Ready - Eyes are awake!");
  }

  // Initialize random seed
  randomSeed(analogRead(0) + millis());

  // === ESP32-S3 CRITICAL: Initialize WiFi hardware first ===
  initWiFi();

  // Register WiFi event handler BEFORE connecting
  WiFi.onEvent(WiFiEvent);

  // === ESP32-S3 DIAGNOSTIC: Scan networks before connection ===
  Serial.println("\n[WiFi] Running diagnostic scan...");
  scanWiFiNetworks();

  // Connect to WiFi network with robust connection
  if (!connectWiFi(60)) {  // INCREASED: 60 attempts for initial connection
    Serial.println("\n[ERROR] Failed to connect to WiFi after all attempts");
    Serial.println("[ERROR] System cannot start without WiFi");
    Serial.println("[ERROR] Please check:");
    Serial.println("  1. WiFi SSID and password are correct");
    Serial.println("  2. Router is on 2.4GHz band (ESP32 doesn't support 5GHz)");
    Serial.println("  3. Power supply is stable (5V/1A minimum)");
    Serial.println("  4. ESP32 is within WiFi range");
    Serial.println("\n[INFO] Resetting in 10 seconds...");
    delay(10000);
    ESP.restart();
    return;
  }

  // WiFi connected successfully - continue initialization
  Serial.printf("\n[System] Free Heap after WiFi: %d bytes\n", ESP.getFreeHeap());

  // ═══════════════════════════════════════════════════════════════
  // CRITICAL: Synchronize time with NTP server for SSL/TLS to work
  // ═══════════════════════════════════════════════════════════════
  Serial.println("\n[NTP] ════════════ Time Synchronization ════════════");
  Serial.println("[NTP] Syncing time with NTP server (required for HTTPS)...");
  
  // Try multiple NTP servers (some routers block certain ones)
  configTime(0, 0, "time.google.com", "time.cloudflare.com", "pool.ntp.org");
  
  // Wait for time to be set (max 15 seconds - increased from 10)
  int ntpRetries = 0;
  const int maxNtpRetries = 30; // 30 * 500ms = 15 seconds
  time_t now = 0;
  struct tm timeinfo;
  
  while (ntpRetries < maxNtpRetries) {
    time(&now);
    localtime_r(&now, &timeinfo);
    
    if (timeinfo.tm_year > (2020 - 1900)) {
      // Time is valid (year > 2020)
      Serial.println("[NTP] ✓ Time synchronized successfully!");
      Serial.printf("[NTP] Current time: %s", asctime(&timeinfo));
      Serial.printf("[NTP] Unix timestamp: %ld\n", (long)now);
      Serial.println("[NTP] ═══════════════════════════════════════════════");
      break;
    }
    
    delay(500);
    ntpRetries++;
    
    if (ntpRetries % 4 == 0) {
      Serial.printf("[NTP] Waiting for time sync... (%d/%d)\n", ntpRetries/2, maxNtpRetries/2);
    }
  }
  
  if (ntpRetries >= maxNtpRetries) {
    Serial.println("[NTP] ✗ WARNING: Time sync timeout!");
    Serial.println("[NTP] Trying fallback: Manual time set...");
    
    // Fallback: Set time manually to April 19, 2026 (current date)
    // This is better than staying at year 1970!
    struct tm manualTime;
    manualTime.tm_year = 2026 - 1900;  // Year since 1900
    manualTime.tm_mon = 3;             // April (0-11, so 3 = April)
    manualTime.tm_mday = 19;           // Day 19
    manualTime.tm_hour = 12;           // 12:00 PM
    manualTime.tm_min = 0;
    manualTime.tm_sec = 0;
    
    time_t manualTimestamp = mktime(&manualTime);
    struct timeval tv = { .tv_sec = manualTimestamp };
    settimeofday(&tv, NULL);
    
    Serial.println("[NTP] ✓ Manual time set to April 19, 2026");
    Serial.println("[NTP] Note: Time accuracy may be off by hours/days");
    Serial.println("[NTP] But SSL certificates should work now!");
    Serial.println("[NTP] ═══════════════════════════════════════════════");
  }

  // Set I2S output pins for TTS playback
  Serial.println("\n[Hardware] Initializing MAX98357A speaker...");
  Serial.printf("[I2S] Speaker using I2S port: %d\n", audio.getI2sPort());
  Serial.printf("[I2S] Speaker pins - BCLK: %d, LRC: %d, DOUT: %d\n", I2S_BCLK, I2S_LRC, I2S_DOUT);
  
  // Configure buffer sizes (smaller if no PSRAM)
  if (!psramFound()) {
    Serial.println("[Audio] PSRAM not available - using smaller RAM buffers");
    audio.setBufsize(1600*5, -1);  // 8KB RAM buffer, no PSRAM buffer
  } else {
    Serial.println("[Audio] PSRAM available - using large buffers");
    audio.setBufsize(1600*10, 1600*50);  // 16KB RAM + 80KB PSRAM
  }
  
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolumeSteps(21);  // Max scale = 21 (Audio library default)
  audio.setVolume(21);       // Maximum volume (21/21 = 100%)
  Serial.println("[I2S] Speaker initialized successfully");
  
  // CRITICAL: Allow Audio library to stabilize
  delay(100);

  // ═══════════════════════════════════════════════════════════════
  // ARCHITECTURAL FIX: Create Queue + State Semaphore
  // ═══════════════════════════════════════════════════════════════
  Serial.println("\n[System] Creating audio command queue...");
  
  audioCommandQueue = xQueueCreate(5, sizeof(AudioMessage));
  if (audioCommandQueue == NULL) {
    Serial.println("[ERROR] Failed to create audio command queue!");
    ESP.restart();
  }
  Serial.println("[System] ✓ Audio command queue created");
  
  audioStateMutex = xSemaphoreCreateMutex();
  if (audioStateMutex == NULL) {
    Serial.println("[ERROR] Failed to create audio state mutex!");
    ESP.restart();
  }
  Serial.println("[System] ✓ Audio state mutex created");
  
  xTaskCreatePinnedToCore(audioTask, "AudioTask", 8192, NULL, 5, &audioTaskHandle, 1);
  Serial.println("[System] ✓ Audio task created on Core 1");
  Serial.println("[System] ✓ Single-owner architecture active");
  
  delay(100);  // Brief startup delay
  
  // Check initial memory
  Serial.println("\n[Memory] Initial status:");
  Serial.printf("[Memory] Free Heap: %d bytes\n", ESP.getFreeHeap());
  Serial.printf("[Memory] Largest Block: %d bytes\n", heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  if (psramFound()) {
    Serial.printf("[Memory] PSRAM: %d bytes\n", ESP.getFreePsram());
  } else {
    Serial.println("[Memory] WARNING: PSRAM not detected!");
  }
  checkMemorySafety("Startup", 50000);

  // Set system prompt for GPT
  gptChat.setSystemPrompt(systemPrompt);

  // Enable conversation memory if configured
#if ENABLE_CONVERSATION_MEMORY
  gptChat.enableMemory(true);
  Serial.println("Conversation memory: ENABLED");
#else
  gptChat.enableMemory(false);
  Serial.println("Conversation memory: DISABLED");
#endif

  // Initialize INMP441 microphone for ASR
  Serial.println("\n[Hardware] Initializing INMP441 microphone...");
  Serial.println("[I2S] Microphone using I2S port: 0 (ESP_I2S default)");
  Serial.printf("[I2S] Microphone pins - SCK: %d, WS: %d, SD: %d\n", 
                I2S_MIC_SERIAL_CLOCK, I2S_MIC_LEFT_RIGHT_CLOCK, I2S_MIC_SERIAL_DATA);
  
  if (!asrChat.initINMP441Microphone(I2S_MIC_SERIAL_CLOCK, I2S_MIC_LEFT_RIGHT_CLOCK, I2S_MIC_SERIAL_DATA)) {
    Serial.println("[ERROR] Failed to initialize microphone!");
    Serial.println("[ERROR] Check I2S wiring:");
    Serial.println("  VDD -> 3.3V (NOT 5V!)");
    Serial.println("  GND -> GND");
    Serial.println("  L/R -> GND");
    Serial.printf("  WS  -> GPIO %d\n", I2S_MIC_LEFT_RIGHT_CLOCK);
    Serial.printf("  SCK -> GPIO %d\n", I2S_MIC_SERIAL_CLOCK);
    Serial.printf("  SD  -> GPIO %d\n", I2S_MIC_SERIAL_DATA);
    return;
  }

  // Set audio parameters for ASR
  asrChat.setAudioParams(SAMPLE_RATE, 16, 1);
  asrChat.setSilenceDuration(1000);  // 1 second silence detection
  asrChat.setMaxRecordingSeconds(50);

  // Set timeout no speech callback - exit continuous mode if timeout without speech
  asrChat.setTimeoutNoSpeechCallback([]() {
    if (continuousMode) {
      stopContinuousMode();
    }
  });

  // Connect to ByteDance ASR WebSocket
  Serial.println("[Network] Connecting to ASR service...");
  if (!asrChat.connectWebSocket()) {
    Serial.println("[ERROR] Failed to connect to ASR service!");
    Serial.println("[ERROR] Check:");
    Serial.println("  1. WiFi connection is stable");
    Serial.println("  2. API key is correct");
    Serial.println("  3. Internet connectivity");
    return;
  }

  Serial.printf("\n[System] Free Heap after init: %d bytes\n", ESP.getFreeHeap());
  Serial.println("\n╔════════════════════════════════════════════╗");
  Serial.println("║       System Ready - Voice Assistant       ║");
  Serial.println("╚════════════════════════════════════════════╝");
  Serial.println("\n[Instructions]");
  Serial.println("  • Press BOOT button to start/stop continuous conversation mode");
  Serial.println("  • In continuous mode, ASR will automatically restart after TTS");
  Serial.println("  • WiFi auto-reconnect is enabled");
  Serial.println("");
  
  // Set initial eye state to idle (closed)
  currentState = STATE_IDLE;
  updateEyesForState(currentState);
}

// ═══════════════════════════════════════════════════════════════
// Update RoboEyes based on conversation state
// ═══════════════════════════════════════════════════════════════
void updateEyesForState(ConversationState state) {
  static ConversationState lastState = STATE_IDLE;
  static bool laughAnimationStarted = false;
  
  // Only update if state changed
  if (state == lastState && state != STATE_PLAYING_TTS) {
    return;
  }
  
  switch(state) {
    case STATE_IDLE:
      // Idle - close eyes (sleeping/resting)
      roboEyes.close();
      Serial.println("[Eyes] 😴 Closed (idle/sleeping)");
      laughAnimationStarted = false;
      break;
      
    case STATE_LISTENING:
      // Listening - open eyes (normal, attentive)
      roboEyes.open();
      roboEyes.setMood(HAPPY);  // Alert and ready
      Serial.println("[Eyes] 👀 Open (listening)");
      laughAnimationStarted = false;
      break;
      
    case STATE_PROCESSING_LLM:
      // Processing/Thinking - tired mood (looks like thinking)
      roboEyes.open();
      roboEyes.setMood(TIRED);
      Serial.println("[Eyes] 🤔 Tired/Thinking...");
      laughAnimationStarted = false;
      break;
      
    case STATE_PLAYING_TTS:
    case STATE_WAIT_TTS_COMPLETE:
      // Speaking - happy mood with laugh animation (plays once)
      if (!laughAnimationStarted) {
        roboEyes.open();
        roboEyes.setMood(HAPPY);
        roboEyes.anim_laugh();  // Start laugh animation
        Serial.println("[Eyes] 😄 Happy + Laughing (speaking)");
        laughAnimationStarted = true;
      }
      break;
  }
  
  lastState = state;
}

void startContinuousMode() {
  // Check WiFi connection before starting
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\n[ERROR] Cannot start continuous mode - WiFi not connected");
    Serial.println("[INFO] Attempting to reconnect WiFi...");
    if (!connectWiFi(20)) {
      Serial.println("[ERROR] WiFi reconnection failed");
      return;
    }
  }

  continuousMode = true;
  currentState = STATE_LISTENING;
  updateEyesForState(currentState);  // Update eyes to listening mode

  Serial.println("\n╔════════════════════════════════════════╗");
  Serial.println("║  Continuous Conversation Mode Started ║");
  Serial.println("║  Press BOOT again to stop             ║");
  Serial.println("╚════════════════════════════════════════╝");

  // Start ASR recording
  if (asrChat.startRecording()) {
    Serial.println("\n[ASR] Listening... Speak now");
  } else {
    Serial.println("\n[ERROR] Failed to start ASR");
    continuousMode = false;
    currentState = STATE_IDLE;
  }
}

void stopContinuousMode() {
  continuousMode = false;

  Serial.println("\n╔════════════════════════════════════════╗");
  Serial.println("║  Continuous Conversation Mode Stopped ║");
  Serial.println("╚════════════════════════════════════════╝");

  // Stop any ongoing recording
  if (asrChat.isRecording()) {
    asrChat.stopRecording();
  }

  currentState = STATE_IDLE;
  updateEyesForState(currentState);  // Update eyes to idle (closed)
  Serial.println("\nPress BOOT button to start continuous conversation mode");
}

void handleASRResult() {
  String transcribedText = asrChat.getRecognizedText();
  asrChat.clearResult();

  if (transcribedText.length() > 0) {
    Serial.println("\n╔═══ ASR Recognition Result ═══╗");
    Serial.printf("║ %s\n", transcribedText.c_str());
    Serial.println("╚══════════════════════════════╝");

    // Check WiFi before sending to LLM
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("\n[ERROR] WiFi disconnected! Cannot send to ChatGPT");
      Serial.println("[INFO] Attempting to reconnect...");
      
      if (connectWiFi(20)) {
        Serial.println("[INFO] WiFi reconnected - retrying ChatGPT request");
      } else {
        Serial.println("[ERROR] WiFi reconnection failed");
        if (continuousMode) {
          stopContinuousMode();
        }
        currentState = STATE_IDLE;
        updateEyesForState(currentState);  // Back to idle due to error
        return;
      }
    }

    currentState = STATE_PROCESSING_LLM;
    updateEyesForState(currentState);
    
    // ═══════════════════════════════════════════════════════════════
    // CRITICAL: Memory check before LLM
    // ═══════════════════════════════════════════════════════════════
    if (!checkMemorySafety("LLM Request", 45000)) {
      Serial.println("[LLM] ✗ Skipping - insufficient memory");
      currentState = STATE_IDLE;
      return;
    }
    
    Serial.println("\n[LLM] Sending to ChatGPT...");
    Serial.printf("[LLM] Message length: %d characters\n", transcribedText.length());
    Serial.printf("[LLM] Free Heap before request: %d bytes\n", ESP.getFreeHeap());
    
    unsigned long llmStartTime = millis();

    // Send message to ChatGPT
    String response = gptChat.sendMessage(transcribedText);
    
    unsigned long llmDuration = millis() - llmStartTime;
    Serial.printf("[LLM] Request completed in %lu ms\n", llmDuration);
    Serial.printf("[LLM] Free Heap after request: %d bytes\n", ESP.getFreeHeap());

    if (response != "" && response.length() > 0) {
      Serial.println("\n╔═══ ChatGPT Response ═══╗");
      Serial.printf("║ %s\n", response.c_str());
      Serial.println("╚════════════════════════╝");
      Serial.printf("[LLM] Response length: %d characters\n", response.length());

      // ═══════════════════════════════════════════════════════════════
      // CRITICAL: Memory cleanup and check before TTS
      // ═══════════════════════════════════════════════════════════════
      Serial.println("\n[TTS] Pre-request memory preparation...");
      gptChat.clearMemory();
      forceGarbageCollection();
      delay(1500);
      
      if (!checkMemorySafety("TTS Request", 45000)) {
        Serial.println("[TTS] ✗ Skipping - insufficient memory");
        currentState = STATE_IDLE;
        return;
      }

      currentState = STATE_PLAYING_TTS;
      updateEyesForState(currentState);
      Serial.println("\n[TTS] Converting to speech and playing...");
      Serial.printf("[TTS] Free Heap before TTS: %d bytes\n", ESP.getFreeHeap());

      // ═══════════════════════════════════════════════════════════════
      // ARCHITECTURAL FIX: Download file, then send PLAY command to audio task
      // Audio task owns ALL audio operations (no shared access)
      // ═══════════════════════════════════════════════════════════════
      bool success = gptChat.downloadTTSFile(response);  // Downloads ONLY, doesn't play

      if (success) {
        Serial.println("[TTS] File downloaded, requesting playback from audio task...");
        requestAudioPlayback("/temp_tts.mp3");  // Send command to audio task
        
        // Wait briefly for audio task to start (state-based check, not delay!)
        int waitCount = 0;
        while (getAudioState() == AUDIO_STATE_IDLE && waitCount < 100) {
          vTaskDelay(pdMS_TO_TICKS(10));
          waitCount++;
        }
        
        if (getAudioState() == AUDIO_STATE_PLAYING) {
          Serial.println("[TTS] ✓ Audio task started playback successfully");
          currentState = STATE_WAIT_TTS_COMPLETE;
          updateEyesForState(currentState);
          ttsStartTime = millis();
          ttsCheckTime = millis();
        } else {
          Serial.println("[TTS] ✗ Audio task failed to start playback");
          success = false;
        }
      }

      if (!success) {
        // ═══════════════════════════════════════════════════════════════
        // CRITICAL FIX: TTS Failed - Check if memory exhaustion is the cause
        // ═══════════════════════════════════════════════════════════════
        Serial.println("[ERROR] ✗✗✗ TTS FAILED ✗✗✗");
        Serial.printf("[ERROR] Current Free Heap: %d bytes\n", ESP.getFreeHeap());
        
        // If heap is critically low (< 35KB), restart ESP32 to recover
        if (ESP.getFreeHeap() < 35000) {
          Serial.println("[ERROR] ═══════════════════════════════════════════════");
          Serial.println("[ERROR] ✗✗✗ CRITICAL: TTS failed due to memory exhaustion!");
          Serial.printf("[ERROR] Free Heap: %d bytes (need >35KB for TLS)\n", ESP.getFreeHeap());
          Serial.println("[ERROR] Memory fragmentation detected!");
          Serial.println("[ERROR] SOLUTION: Restarting ESP32 to clear memory...");
          Serial.println("[ERROR] ═══════════════════════════════════════════════");
          delay(2000);  // Give time to see the error message
          ESP.restart();  // Restart to clear memory fragmentation
        }
        
        Serial.println("[ERROR] Failed to start TTS audio stream");
        Serial.println("[ERROR] Check:");
        Serial.println("  1. API key is valid");
        Serial.println("  2. Speaker I2S pins are connected");
        Serial.println("  3. WiFi connection is stable");
        Serial.println("[ERROR] Performing aggressive memory cleanup...");
        
        // ═══════════════════════════════════════════════════════════════
        // CRITICAL: Aggressive memory cleanup before continuing
        // ═══════════════════════════════════════════════════════════════
        gptChat.clearMemory();  // Clear conversation history
        delay(2000);  // Longer delay for cleanup (was 500ms)
        Serial.printf("[ERROR] Free Heap after cleanup: %d bytes\n", ESP.getFreeHeap());

        if (continuousMode) {
          // Restart ASR after cleanup
          currentState = STATE_LISTENING;
          updateEyesForState(currentState);  // Back to listening mode
          if (asrChat.startRecording()) {
            Serial.println("\n[ASR] Listening... Speak now");
          } else {
            stopContinuousMode();
          }
        } else {
          currentState = STATE_IDLE;
          updateEyesForState(currentState);  // Back to idle
        }
      }
    } else {
      // ═══════════════════════════════════════════════════════════════
      // CRITICAL FIX: LLM Request Failed - Check memory and restart if needed
      // ═══════════════════════════════════════════════════════════════
      Serial.println("\n[ERROR] ══════════════════════════════════════");
      Serial.println("[ERROR] ✗✗✗ LLM REQUEST FAILED ✗✗✗");
      Serial.println("[ERROR] Response is empty or null");
      Serial.printf("[ERROR] Current Free Heap: %d bytes\n", ESP.getFreeHeap());
      Serial.println("[ERROR] Possible causes:");
      Serial.println("[ERROR]   1. Memory exhaustion (heap too low)");
      Serial.println("[ERROR]   2. API key is invalid or expired");
      Serial.println("[ERROR]   3. API base URL is incorrect");
      Serial.println("[ERROR]   4. Network timeout or connection lost");
      Serial.println("[ERROR]   5. OpenAI API service is down");
      Serial.println("[ERROR]   6. Request was blocked or rate-limited");
      Serial.printf("[ERROR] WiFi Status: %s\n", WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected");
      Serial.printf("[ERROR] WiFi Signal: %d dBm\n", WiFi.RSSI());
      
      // If heap is critically low after failed request, restart ESP32
      if (ESP.getFreeHeap() < 35000) {
        Serial.println("[ERROR] ═══════════════════════════════════════════════");
        Serial.println("[ERROR] ✗✗✗ CRITICAL: Low memory after failed LLM request!");
        Serial.printf("[ERROR] Free Heap: %d bytes (critically low)\n", ESP.getFreeHeap());
        Serial.println("[ERROR] SOLUTION: Restarting ESP32 to recover memory...");
        Serial.println("[ERROR] ═══════════════════════════════════════════════");
        delay(2000);
        ESP.restart();
      }
      
      Serial.println("[ERROR] Performing aggressive memory cleanup...");
      gptChat.clearMemory();  // Clear conversation history
      delay(2000);  // Longer delay for cleanup (was 500ms)
      Serial.printf("[ERROR] Free Heap after cleanup: %d bytes\n", ESP.getFreeHeap());
      Serial.println("[ERROR] ══════════════════════════════════════");

      if (continuousMode) {
        // Restart ASR after cleanup
        currentState = STATE_LISTENING;
        updateEyesForState(currentState);  // Back to listening mode
        if (asrChat.startRecording()) {
          Serial.println("\n[ASR] Listening... Speak now");
        } else {
          stopContinuousMode();
        }
      } else {
        currentState = STATE_IDLE;
        updateEyesForState(currentState);  // Back to idle
      }
    }
  } else {
    Serial.println("[WARN] No text recognized");

    if (continuousMode) {
      // Restart ASR
      delay(500);
      currentState = STATE_LISTENING;
      updateEyesForState(currentState);  // Back to listening mode
      if (asrChat.startRecording()) {
        Serial.println("\n[ASR] Listening... Speak now");
      } else {
        stopContinuousMode();
      }
    } else {
      currentState = STATE_IDLE;
      updateEyesForState(currentState);  // Back to idle
    }
  }
}

void loop() {
  // Periodic memory monitoring
  static unsigned long lastMemoryCheck = 0;
  if (millis() - lastMemoryCheck > 10000) {
    lastMemoryCheck = millis();
    size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    if (largestBlock < 40000) {
      Serial.println("[Memory] ⚠ WARNING: Low contiguous memory");
      if (currentState == STATE_IDLE) {
        gptChat.clearMemory();
        forceGarbageCollection();
      }
    }
  }

  // Monitor WiFi connection health
  checkWiFiConnection();

  // Handle audio loop - NOW HANDLED BY DEDICATED TASK
  // audio.loop();  // REMOVED - audioTask on Core 1 handles this

  // Handle ASR processing
  asrChat.loop();
  
  // ═══════════════════════════════════════════════════════════════
  // Update RoboEyes animations (non-blocking)
  // ═══════════════════════════════════════════════════════════════
  roboEyes.update();  // Updates eye animations smoothly

  // Handle boot button (toggle continuous mode)
  buttonPressed = (digitalRead(BOOT_BUTTON_PIN) == LOW); // LOW when pressed

  if (buttonPressed && !wasButtonPressed) {
    wasButtonPressed = true;

    // Toggle continuous conversation mode
    if (!continuousMode && currentState == STATE_IDLE) {
      startContinuousMode();
    } else if (continuousMode) {
      stopContinuousMode();
    }
  } else if (!buttonPressed && wasButtonPressed) {
    wasButtonPressed = false;
  }

  // State machine for continuous conversation
  switch (currentState) {
    case STATE_IDLE:
      // Do nothing, waiting for button press
      break;

    case STATE_LISTENING:
      // Check if ASR has detected end of speech (VAD completed)
      if (asrChat.hasNewResult()) {
        handleASRResult();
      }
      break;

    case STATE_PROCESSING_LLM:
      // This state is handled in handleASRResult()
      break;

    case STATE_PLAYING_TTS:
      // This state is handled in handleASRResult()
      break;

    case STATE_WAIT_TTS_COMPLETE:
      // Check if TTS playback has completed (state-based, no direct audio access)
      if (millis() - ttsCheckTime > 100) {  // Check every 100ms
        ttsCheckTime = millis();

        AudioPlaybackState audioState = getAudioState();
        if (audioState == AUDIO_STATE_FINISHED || audioState == AUDIO_STATE_IDLE) {
          // TTS has completed
          Serial.println("[TTS] Playback finished (confirmed by audio task state)");

          if (continuousMode) {
            // Restart ASR for next round
            delay(500);  // Small delay before restarting
            currentState = STATE_LISTENING;
            updateEyesForState(currentState);  // Back to listening mode

            if (asrChat.startRecording()) {
              Serial.println("\n[ASR] Listening... Speak now");
            } else {
              Serial.println("[ERROR] Failed to restart ASR");
              stopContinuousMode();
            }
          } else {
            currentState = STATE_IDLE;
            updateEyesForState(currentState);  // Back to idle (closed eyes)
          }
        } else {
          // Still playing, check for timeout (optional)
          if (millis() - ttsStartTime > 60000) {  // 60 second timeout
            Serial.println("[WARN] TTS timeout, forcing restart");

            if (continuousMode) {
              currentState = STATE_LISTENING;
              updateEyesForState(currentState);  // Back to listening mode
              if (asrChat.startRecording()) {
                Serial.println("\n[ASR] Listening... Speak now");
              } else {
                stopContinuousMode();
              }
            } else {
              currentState = STATE_IDLE;
              updateEyesForState(currentState);  // Back to idle
            }
          }
        }
      }
      break;
  }

  // Very small delay - audio capture needs high priority
  if (currentState == STATE_LISTENING) {
    // During recording, minimize delay to ensure audio data is sent fast enough
    yield();
  } else {
    // In other states, can have slightly longer delay
    delay(10);
  }
}
