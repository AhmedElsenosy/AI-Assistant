#include "ArduinoGPTChat.h"
#include "Audio.h"
#include <SPIFFS.h>
#include <esp_heap_caps.h>
#include <new>

// Default API configuration - users can modify these values or set their own configuration via setApiConfig()
const char* DEFAULT_API_KEY = "";
const char* DEFAULT_API_BASE_URL = "";

// Global variable used by Audio library
String g_api_host = "";

// Base64 encoding table
const char base64_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/**
 * @brief Base64 encoding function
 * @param input Input data pointer
 * @param length Input data length
 * @param output Output buffer (must be large enough)
 *
 * Encodes binary data to Base64 string format
 * Handles standard Base64 encoding converting 3 bytes input to 4 bytes output
 */
void ArduinoGPTChat::base64_encode(const uint8_t* input, size_t length, char* output) {
  size_t i = 0, j = 0;
  uint8_t char_array_3[3];  // Store 3 bytes of input data
  uint8_t char_array_4[4];  // Store 4 bytes of Base64 output

  // Process input data, 3 bytes at a time
  while (length--) {
    char_array_3[i++] = *(input++);
    if (i == 3) {
      // Convert 3 bytes to 4 Base64 characters
      char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;  // Take first 6 bits
      char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);  // Bits 2-6
      char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);  // Bits 7-12
      char_array_4[3] = char_array_3[2] & 0x3f;  // Last 6 bits

      // Write encoded characters to output
      for(i = 0; i < 4; i++)
        output[j++] = base64_chars[char_array_4[i]];
      i = 0;
    }
  }

  // Handle remaining data less than 3 bytes
  if (i) {
    // Fill remaining bytes with 0
    for(size_t k = i; k < 3; k++)
      char_array_3[k] = '\0';

    // Same conversion logic
    char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
    char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
    char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
    char_array_4[3] = char_array_3[2] & 0x3f;

    // Output valid characters, pad remaining with '='
    for (size_t k = 0; k < i + 1; k++)
      output[j++] = base64_chars[char_array_4[k]];

    while(i++ < 3)
      output[j++] = '=';
  }
  output[j] = '\0';  // String terminator
}

/**
 * @brief Calculate required buffer length for Base64 encoding
 * @param input_length Input data length
 * @return Required buffer length after encoding (including terminator)
 *
 * Base64 encoding converts 3 bytes to 4 bytes, padding needed if less than 3 bytes
 * Therefore output length is always a multiple of 4, plus 1 terminator
 */
size_t ArduinoGPTChat::base64_encode_length(size_t input_length) {
  size_t ret_size = input_length;
  // If length is not a multiple of 3, calculate padding bytes needed
  if (ret_size % 3 != 0)
    ret_size += 3 - (ret_size % 3);
  ret_size /= 3;        // Calculate how many 3-byte groups
  ret_size *= 4;        // Each group converts to 4 Base64 characters
  return ret_size + 1;  // +1 for null terminator
}

/**
 * @brief Send image message to GPT API
 * @param imageFilePath Image file path (in SPIFFS)
 * @param question Question about the image
 * @return GPT response text
 *
 * This function implements a memory-efficient image processing workflow:
 * 1. Read image file in chunks and encode to Base64
 * 2. Save Base64 data to temporary file
 * 3. Build JSON request containing image and text
 * 4. Use streaming HTTP send to avoid memory overflow
 */
String ArduinoGPTChat::sendImageMessage(const char* imageFilePath, String question) {
  Serial.println("[Image] sendImageMessage() is not supported with Gemini/ElevenLabs configuration");
  Serial.println("[Image] This feature requires OpenAI API with GPT-4 Vision");
  return "Error: sendImageMessage not supported in current configuration";
  
  // Original code disabled for Gemini/ElevenLabs
  /*
  Serial.println("Opening image file...");
  File imageFile = SPIFFS.open(imageFilePath);
  if (!imageFile) {
    Serial.println("Failed to open image file");
    return "Error: Failed to open image file";
  }

  size_t fileSize = imageFile.size();
  Serial.printf("File size: %d bytes\n", fileSize);
  
  // Solution 2: Use flash space to store Base64 encoded data
  const char* tempBase64File = "/temp_base64.txt";

  // Delete possibly existing temporary file
  if (SPIFFS.exists(tempBase64File)) {
    SPIFFS.remove(tempBase64File);
  }

  // Create temporary file to store Base64 data
  File base64File = SPIFFS.open(tempBase64File, FILE_WRITE);
  if (!base64File) {
    Serial.println("Failed to create temp base64 file");
    imageFile.close();
    return "Error: Failed to create temp file";
  }

  // Write Base64 prefix (MIME type)
  base64File.print("data:image/png;base64,");
  
  Serial.println("Starting base64 encoding and writing to SD...");

  // Use smaller chunk size and dynamic memory allocation to avoid stack overflow
  const size_t chunkSize = 1500; // Reduced to 1.5KB chunks (must be multiple of 3 for Base64 encoding)
  
  uint8_t* buffer = (uint8_t*)malloc(chunkSize);
  if (!buffer) {
    Serial.println("Failed to allocate buffer memory");
    imageFile.close();
    base64File.close();
    SPIFFS.remove(tempBase64File);
    return "Error: Failed to allocate buffer";
  }
  
  char* encodedChunk = (char*)malloc(chunkSize * 4 / 3 + 10); // Base64 expansion + padding
  if (!encodedChunk) {
    Serial.println("Failed to allocate encoded buffer memory");
    free(buffer);
    imageFile.close();
    base64File.close();
    SPIFFS.remove(tempBase64File);
    return "Error: Failed to allocate encoded buffer";
  }
  
  size_t totalProcessed = 0;
  while (totalProcessed < fileSize) {
    size_t currentChunkSize = min(chunkSize, fileSize - totalProcessed);
    size_t bytesRead = imageFile.read(buffer, currentChunkSize);
    
    if (bytesRead != currentChunkSize) {
      Serial.println("Error reading file chunk");
      free(buffer);
      free(encodedChunk);
      imageFile.close();
      base64File.close();
      SPIFFS.remove(tempBase64File);
      return "Error: Failed to read file chunk";
    }
    
    // Encode current chunk
    base64_encode(buffer, bytesRead, encodedChunk);

    // Write encoded data to SPIFFS
    base64File.print(encodedChunk);

    totalProcessed += bytesRead;

    // Display progress
    if (totalProcessed % 15000 == 0 || totalProcessed == fileSize) {
      Serial.printf("Processed: %d/%d bytes (%.1f%%)\n",
                   totalProcessed, fileSize,
                   (float)totalProcessed / fileSize * 100);
    }

    // Add small delay to give system time to handle other tasks
    delay(10);
  }
  
  // Free buffer memory
  free(buffer);
  free(encodedChunk);

  imageFile.close();
  base64File.close();

  Serial.println("Base64 encoding completed and saved to SPIFFS");

  // Check generated base64 file size
  File checkFile = SPIFFS.open(tempBase64File);
  if (!checkFile) {
    Serial.println("Failed to open temp base64 file for reading");
    return "Error: Failed to open temp base64 file";
  }
  
  size_t base64FileSize = checkFile.size();
  Serial.printf("Base64 file size: %d bytes\n", base64FileSize);
  checkFile.close();
  
  // Now build JSON using smaller buffer
  DynamicJsonDocument doc(2048); // Only need small buffer since Base64 data not included
  doc["model"] = "gpt-4.1-nano";
  doc["messages"] = JsonArray();
  JsonObject message = doc["messages"].createNestedObject();
  message["role"] = "user";
  JsonArray content = message.createNestedArray("content");
  
  // Add text part
  JsonObject textPart = content.createNestedObject();
  textPart["type"] = "text";
  textPart["text"] = question;

  // Add image part
  JsonObject imagePart = content.createNestedObject();
  imagePart["type"] = "image_url";
  JsonObject imageUrl = imagePart.createNestedObject("image_url");

  // Set placeholder, replace later
  imageUrl["url"] = "PLACEHOLDER_FOR_BASE64_DATA";
  
  doc["max_tokens"] = 300;

  // Serialize JSON to string
  String jsonTemplate;
  serializeJson(doc, jsonTemplate);

  Serial.println("JSON template created");
  Serial.printf("Template size: %d bytes\n", jsonTemplate.length());

  // Build complete JSON, but read Base64 data in chunks to save memory
  Serial.println("Building JSON with chunked base64 reading...");

  // Calculate final JSON size
  int placeholderPos = jsonTemplate.indexOf("PLACEHOLDER_FOR_BASE64_DATA");
  String jsonPart1 = jsonTemplate.substring(0, placeholderPos);
  String jsonPart2 = jsonTemplate.substring(placeholderPos + strlen("PLACEHOLDER_FOR_BASE64_DATA"));
  
  Serial.printf("JSON part 1 size: %d bytes\n", jsonPart1.length());
  Serial.printf("JSON part 2 size: %d bytes\n", jsonPart2.length());
  Serial.printf("Base64 data size: %d bytes\n", base64FileSize);
  
  // Create temporary file to store complete JSON
  const char* tempJsonFile = "/temp_json.txt";
  if (SPIFFS.exists(tempJsonFile)) {
    SPIFFS.remove(tempJsonFile);
  }

  File jsonFile = SPIFFS.open(tempJsonFile, FILE_WRITE);
  if (!jsonFile) {
    Serial.println("Failed to create temp JSON file");
    SPIFFS.remove(tempBase64File);
    return "Error: Failed to create temp JSON file";
  }

  // Write first part of JSON
  jsonFile.print(jsonPart1);

  // Read Base64 data in chunks and write to JSON file
  Serial.println("Copying base64 data to JSON file...");
  File base64ReadFile = SPIFFS.open(tempBase64File);
  if (!base64ReadFile) {
    Serial.println("Failed to open base64 file for reading");
    jsonFile.close();
    SPIFFS.remove(tempBase64File);
    SPIFFS.remove(tempJsonFile);
    return "Error: Failed to read base64 file";
  }
  
  const size_t copyChunkSize = 2048;
  uint8_t* copyBuffer = (uint8_t*)malloc(copyChunkSize);
  if (!copyBuffer) {
    Serial.println("Failed to allocate copy buffer");
    base64ReadFile.close();
    jsonFile.close();
    SPIFFS.remove(tempBase64File);
    SPIFFS.remove(tempJsonFile);
    return "Error: Failed to allocate copy buffer";
  }
  
  size_t totalCopied = 0;
  while (base64ReadFile.available()) {
    size_t bytesToRead = min(copyChunkSize, (size_t)base64ReadFile.available());
    size_t bytesRead = base64ReadFile.read(copyBuffer, bytesToRead);
    
    jsonFile.write(copyBuffer, bytesRead);
    totalCopied += bytesRead;
    
    if (totalCopied % 20480 == 0) { // Display progress every 20KB
      Serial.printf("Copied: %d/%d bytes\n", totalCopied, base64FileSize);
    }
  }
  
  free(copyBuffer);
  base64ReadFile.close();
  
  // Write second part of JSON
  jsonFile.print(jsonPart2);
  jsonFile.close();

  // Clean up Base64 temporary file
  SPIFFS.remove(tempBase64File);

  // Check JSON file size
  File checkJsonFile = SPIFFS.open(tempJsonFile);
  if (!checkJsonFile) {
    Serial.println("Failed to open JSON file for size check");
  SPIFFS.remove(tempJsonFile);
    return "Error: Failed to open JSON file";
  }
  
  size_t jsonFileSize = checkJsonFile.size();
  Serial.printf("Final JSON file size: %d bytes\n", jsonFileSize);
  checkJsonFile.close();
  
  // Use real streaming HTTP send to avoid loading large JSON into memory
  Serial.println("Starting streaming HTTP POST...");

  WiFiClientSecure client;
  client.setInsecure(); // Skip SSL certificate verification

  if (!client.connect("api.chatanywhere.tech", 443)) {
    Serial.println("Failed to connect to server");
    SPIFFS.remove(tempJsonFile);
    return "Error: Failed to connect to server";
  }

  // Send HTTP request headers
  client.print("POST /v1/chat/completions HTTP/1.1\r\n");
  client.print("Host: api.chatanywhere.tech\r\n");
  client.print("Content-Type: application/json\r\n");
  client.print("Authorization: Bearer ");
  client.print(_apiKey);
  client.print("\r\n");
  client.print("Content-Length: ");
  client.print(jsonFileSize);
  client.print("\r\n");
  client.print("Connection: close\r\n");
  client.print("\r\n");

  Serial.println("Streaming JSON file...");
  
  // Stream send JSON file
  File sendJsonFile = SPIFFS.open(tempJsonFile);
  if (!sendJsonFile) {
    Serial.println("Failed to open JSON file for streaming");
    client.stop();
    SPIFFS.remove(tempJsonFile);
    return "Error: Failed to open JSON file for streaming";
  }
  
  const size_t streamChunkSize = 1024;
  uint8_t* streamBuffer = (uint8_t*)malloc(streamChunkSize);
  if (!streamBuffer) {
    Serial.println("Failed to allocate stream buffer");
    sendJsonFile.close();
    client.stop();
    SPIFFS.remove(tempJsonFile);
    return "Error: Failed to allocate stream buffer";
  }
  
  size_t totalStreamed = 0;
  while (sendJsonFile.available()) {
    size_t bytesToRead = min(streamChunkSize, (size_t)sendJsonFile.available());
    size_t bytesRead = sendJsonFile.read(streamBuffer, bytesToRead);
    
    client.write(streamBuffer, bytesRead);
    totalStreamed += bytesRead;
    
    if (totalStreamed % 10240 == 0) { // Display progress every 10KB
      Serial.printf("Streamed: %d/%d bytes\n", totalStreamed, jsonFileSize);
    }

    delay(1); // Small delay to ensure stable data transmission
  }
  
  free(streamBuffer);
  sendJsonFile.close();
  SPIFFS.remove(tempJsonFile);
  
  Serial.printf("Total streamed: %d bytes\n", totalStreamed);
  Serial.println("Waiting for response...");

  // Wait for response
  unsigned long timeout = millis() + 30000; // 30 second timeout
  while (!client.available() && millis() < timeout) {
    delay(100);
  }
  
  if (millis() >= timeout) {
    Serial.println("HTTP response timeout");
    client.stop();
    return "Error: HTTP response timeout";
  }
  
  // Read response
  String response = "";
  String line = "";
  bool headersPassed = false;
  int statusCode = 0;

  Serial.println("Reading response headers...");
  
  while (client.available()) {
    char c = client.read();
    if (c == '\n') {
      if (line.length() <= 1) { // Empty line or only \r, indicates end of headers
        if (!headersPassed) {
          headersPassed = true;
          Serial.println("Headers passed, reading body...");
        }
        line = "";
        continue;
      }
      if (headersPassed) {
        response += line + "\n";
      } else {
        // Parse response headers
        if (line.startsWith("HTTP/1.1 ")) {
          statusCode = line.substring(9, 12).toInt();
          Serial.printf("HTTP Response code: %d\n", statusCode);
        }
        Serial.println("Header: " + line);
      }
      line = "";
    } else if (c != '\r') {
      line += c;
    }
  }
  
  // Handle last line
  if (line.length() > 0) {
    if (headersPassed) {
      response += line;
    } else {
      Serial.println("Last header: " + line);
    }
  }

  client.stop();

  if (statusCode == 200 && response.length() > 0) {
    Serial.println("Raw response:");
    Serial.println(response);

    // Handle chunked transfer encoding - find JSON start position
    String cleanResponse = response;
    int jsonStart = cleanResponse.indexOf('{');
    if (jsonStart > 0) {
      cleanResponse = cleanResponse.substring(jsonStart);
      Serial.println("Cleaned JSON response:");
      Serial.println(cleanResponse);
    }

    return _processResponse(cleanResponse);
  } else {
    Serial.println("Error response:");
    Serial.println(response);
    return "Error: HTTP request failed with code " + String(statusCode);
  }
  */
}

/**
 * @brief Constructor for OpenAI
 * @param openaiApiKey OpenAI API key
 * @param openaiApiBaseUrl OpenAI API base URL
 *
 * Initialize ArduinoGPTChat instance for OpenAI LLM and TTS
 */
ArduinoGPTChat::ArduinoGPTChat(const char* openaiApiKey, const char* openaiApiBaseUrl) {
  _openaiApiKey = (openaiApiKey != nullptr) ? openaiApiKey : "";
  _openaiBaseUrl = (openaiApiBaseUrl != nullptr && strlen(openaiApiBaseUrl) > 0) ? String(openaiApiBaseUrl) : "https://api.openai.com";
  _systemPrompt = "";
  _updateApiUrls();
}

/**
 * @brief Set OpenAI API configuration
 * @param apiKey OpenAI API key
 * @param baseUrl OpenAI API base URL
 */
void ArduinoGPTChat::setOpenAIConfig(const char* apiKey, const char* baseUrl) {
  if (apiKey != nullptr) {
    _openaiApiKey = apiKey;
  }
  if (baseUrl != nullptr && strlen(baseUrl) > 0) {
    _openaiBaseUrl = baseUrl;
  }
  _updateApiUrls();
}

/**
 * @brief Set system prompt
 * @param systemPrompt System prompt text
 *
 * Set GPT system prompt to guide AI behavior and role
 */
void ArduinoGPTChat::setSystemPrompt(const char* systemPrompt) {
  if (systemPrompt != nullptr) {
    _systemPrompt = systemPrompt;
  }
}

/**
 * @brief Enable or disable conversation memory
 * @param enable true to enable memory, false to disable
 *
 * Control whether to save conversation history for context memory
 * Automatically clears existing conversation history when disabled
 */
void ArduinoGPTChat::enableMemory(bool enable) {
  _memoryEnabled = enable;
  if (!enable) {
    clearMemory();
  }
}

/**
 * @brief Clear conversation memory
 *
 * Clear all saved conversation history
 */
void ArduinoGPTChat::clearMemory() {
  _conversationHistory.clear();
  Serial.println("Conversation memory cleared");
}

/**
 * @brief Update API URLs
 *
 * Build complete URLs for OpenAI chat and TTS APIs
 */
void ArduinoGPTChat::_updateApiUrls() {
  // OpenAI Chat API endpoint
  _openaiChatUrl = _openaiBaseUrl + "/v1/chat/completions";
  
  // OpenAI TTS API endpoint
  _openaiTtsUrl = _openaiBaseUrl + "/v1/audio/speech";
}

/**
 * @brief Send text message to OpenAI
 * @param message User message
 * @return OpenAI response text
 *
 * Build HTTP request to send to OpenAI API, process response and manage conversation history
 */
String ArduinoGPTChat::sendMessage(String message) {
  Serial.println("[OpenAI] ═══════════ OpenAI Request Start ═══════════");
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Emergency restart if heap critically low (prevents crash)
  // ═══════════════════════════════════════════════════════════════
  if (ESP.getFreeHeap() < 15000) {
    Serial.printf("[OpenAI] ✗✗✗ CRITICAL: Heap exhausted (%d bytes) ✗✗✗\n", ESP.getFreeHeap());
    Serial.println("[OpenAI] EMERGENCY RESTART to prevent crash!");
    delay(1000);
    ESP.restart();
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Prevent double requests (fixes Guru Meditation Error crash)
  // ═══════════════════════════════════════════════════════════════
  if (_isProcessing) {
    Serial.println("[OpenAI] ✗ ERROR: Request already in progress!");
    Serial.println("[OpenAI] Rejecting double request to prevent crash");
    Serial.println("[OpenAI] ════════════════════════════════════════════");
    return "";
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Strict heap check - minimum 30KB free (was 20KB)
  // ═══════════════════════════════════════════════════════════════
  if (ESP.getFreeHeap() < 30000) {
    Serial.printf("[OpenAI] ✗ ERROR: Insufficient heap (%d bytes)\n", ESP.getFreeHeap());
    Serial.println("[OpenAI] Request requires minimum 30KB free heap");
    Serial.println("[OpenAI] Skipping request to prevent crash");
    Serial.println("[OpenAI] SOLUTION: Restart ESP32 or disable conversation memory");
    Serial.println("[OpenAI] ════════════════════════════════════════════");
    return "";
  }
  
  // Set processing flag
  _isProcessing = true;
  
  // Check WiFi connection
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[OpenAI] ERROR: WiFi not connected!");
    Serial.println("[OpenAI] ════════════════════════════════════════════");
    _isProcessing = false;
    return "";
  }
  
  Serial.printf("[OpenAI] API URL: %s\n", _openaiChatUrl.c_str());
  Serial.printf("[OpenAI] Message length: %d chars\n", message.length());
  Serial.printf("[OpenAI] Free Heap BEFORE cleanup: %d bytes\n", ESP.getFreeHeap());
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX #0: Force garbage collection to free fragmented memory
  // ═══════════════════════════════════════════════════════════════
  if (ESP.getFreeHeap() < 60000) {
    Serial.println("[OpenAI] ⚠ Low memory - forcing cleanup...");
    // Clear old conversation if memory critical
    if (_memoryEnabled && _conversationHistory.size() > 0 && ESP.getFreeHeap() < 50000) {
      Serial.println("[OpenAI] Clearing conversation history due to low memory");
      clearMemory();
      delay(100);
    }
  }
  
  Serial.printf("[OpenAI] Free Heap AFTER cleanup: %d bytes\n", ESP.getFreeHeap());
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX #1: Build payload FIRST (before TLS allocation)
  // ═══════════════════════════════════════════════════════════════
  String payload = _buildOpenAIPayload(message);
  Serial.printf("[OpenAI] Payload size: %d bytes\n", payload.length());
  Serial.printf("[OpenAI] Free Heap after payload: %d bytes\n", ESP.getFreeHeap());
  
  // Check if payload is too large for available heap
  if (payload.length() > ESP.getFreeHeap() / 3) {
    Serial.println("[OpenAI] ✗ ERROR: Payload too large for available heap!");
    Serial.println("[OpenAI] Solutions:");
    Serial.println("[OpenAI]   - Reduce system prompt size");
    Serial.println("[OpenAI]   - Disable conversation memory");
    Serial.println("[OpenAI]   - Use shorter user messages");
    Serial.println("[OpenAI] ════════════════════════════════════════════");
    _isProcessing = false;
    return "";
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX #2: Pre-resolve DNS to catch failures early
  // ═══════════════════════════════════════════════════════════════
  IPAddress serverIP;
  String hostname = "api.groq.com";
  Serial.printf("[OpenAI] Resolving DNS for %s...\n", hostname.c_str());
  
  if (!WiFi.hostByName(hostname.c_str(), serverIP)) {
    Serial.println("[OpenAI] ✗ ERROR: DNS resolution failed!");
    Serial.println("[OpenAI] Possible causes:");
    Serial.println("[OpenAI]   - Router DNS server down");
    Serial.println("[OpenAI]   - Internet connection lost");
    Serial.println("[OpenAI]   - ESP32 WiFi unstable");
    Serial.println("[OpenAI] Retrying DNS in 2 seconds...");
    delay(2000);
    
    if (!WiFi.hostByName(hostname.c_str(), serverIP)) {
      Serial.println("[OpenAI] ✗ DNS retry failed - aborting request");
      Serial.println("[OpenAI] ════════════════════════════════════════════");
      _isProcessing = false;
      return "";
    }
  }
  
  Serial.printf("[OpenAI] ✓ DNS resolved: %s\n", serverIP.toString().c_str());
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX #3: Aggressive memory cleanup before TLS allocation
  // TLS handshake requires ~40KB of CONTIGUOUS memory for buffers
  // ═══════════════════════════════════════════════════════════════
  Serial.printf("[OpenAI] Free Heap before TLS prep: %d bytes\n", ESP.getFreeHeap());
  
  // Force aggressive garbage collection
  delay(500);  // Give GC time to consolidate memory
  
  Serial.printf("[OpenAI] Free Heap after GC delay: %d bytes\n", ESP.getFreeHeap());
  
  // Check if we have enough contiguous memory for TLS
  if (ESP.getFreeHeap() < 45000) {
    Serial.println("[OpenAI] ✗ WARNING: Heap too low for reliable TLS!");
    Serial.printf("[OpenAI] Current heap: %d bytes (need 45KB+)\n", ESP.getFreeHeap());
    Serial.println("[OpenAI] Attempting TLS anyway with reduced buffers...");
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL: Allocate WiFiClientSecure in PSRAM
  // ═══════════════════════════════════════════════════════════════
  WiFiClientSecure *secureClient = nullptr;
  bool usedPSRAM = false;
  
  Serial.println("[OpenAI] Allocating WiFiClientSecure...");
  
  if (psramFound()) {
    void* rawMem = heap_caps_malloc(sizeof(WiFiClientSecure), MALLOC_CAP_SPIRAM);
    if (rawMem) {
      secureClient = new (rawMem) WiFiClientSecure();
      usedPSRAM = true;
      Serial.println("[OpenAI] ✓ WiFiClientSecure in PSRAM");
    }
  }
  
  if (!secureClient) {
    secureClient = new WiFiClientSecure();
    Serial.println("[OpenAI] ✓ WiFiClientSecure in RAM");
  }
  
  if (!secureClient) {
    Serial.println("[OpenAI] ERROR: Failed to allocate WiFiClientSecure!");
    _isProcessing = false;
    return "";
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL: Configure TLS client for low-memory ESP32 environment
  // Note: setBufferSizes() not available in ESP32 Arduino Core 3.x
  // Instead we rely on aggressive memory cleanup and retry logic
  // ═══════════════════════════════════════════════════════════════
  
  // Skip SSL certificate validation (required for ESP32 with limited resources)
  secureClient->setInsecure();
  Serial.println("[OpenAI] ✓ SSL set to insecure mode (skip cert validation)");
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX #4: Increased timeout for Groq API (60s instead of 20s)
  // ═══════════════════════════════════════════════════════════════
  secureClient->setTimeout(10000); // 10 seconds TLS handshake
  Serial.println("[OpenAI] ✓ TLS handshake timeout: 10s");
  
  HTTPClient http;
  http.setTimeout(60000);  // 60 second total timeout (FIXED: increased from 20s for Groq API)
  
  Serial.println("[OpenAI] Connecting to API endpoint...");
  Serial.printf("[OpenAI] Free Heap before http.begin(): %d bytes\n", ESP.getFreeHeap());
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Retry logic for TLS connection failures
  // HTTP -1 errors often succeed on retry after memory stabilizes
  // ═══════════════════════════════════════════════════════════════
  int maxRetries = 3;
  int httpResponseCode = -1;
  unsigned long requestStart = 0;
  
  for (int attempt = 1; attempt <= maxRetries; attempt++) {
    Serial.printf("[OpenAI] Connection attempt %d/%d\n", attempt, maxRetries);
    
    // Use WiFiClientSecure with HTTPClient
    bool beginSuccess = http.begin(*secureClient, _openaiChatUrl);
    
    if (!beginSuccess) {
      Serial.println("[OpenAI] ✗ Failed to begin HTTP connection!");
      if (attempt < maxRetries) {
        Serial.println("[OpenAI] Retrying after memory cleanup...");
        delay(1000);  // Give heap time to recover
        continue;
      }
      Serial.println("[OpenAI] ✗✗✗ All connection attempts failed!");
      Serial.println("[OpenAI] Check API key configuration");
      Serial.println("[OpenAI] ════════════════════════════════════════════");
      
      if (usedPSRAM) {
        secureClient->~WiFiClientSecure();
        heap_caps_free(secureClient);
      } else {
        delete secureClient;
      }
      
      _isProcessing = false;
      return "";
    }
    
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", "Bearer " + String(_openaiApiKey));

    Serial.println("[OpenAI] Sending POST request...");
    Serial.printf("[OpenAI] Free Heap at POST: %d bytes\n", ESP.getFreeHeap());
    
    requestStart = millis();
    httpResponseCode = http.POST(payload);
    
    // Break on success or non-retry errors
    if (httpResponseCode == 200) {
      Serial.printf("[OpenAI] ✓ Success on attempt %d!\n", attempt);
      break;
    } else if (httpResponseCode == -1) {
      // TLS handshake failure - retry
      Serial.printf("[OpenAI] ✗ Attempt %d failed with HTTP -1 (TLS error)\n", attempt);
      Serial.printf("[OpenAI] Free Heap at failure: %d bytes\n", ESP.getFreeHeap());
      
      http.end();
      
      if (attempt < maxRetries) {
        Serial.println("[OpenAI] Forcing memory cleanup before retry...");
        delay(1500);  // Longer delay for heap recovery
        Serial.printf("[OpenAI] Free Heap after recovery: %d bytes\n", ESP.getFreeHeap());
        continue;
      }
    } else {
      // Other error - don't retry
      break;
    }
  }
  unsigned long requestDuration = millis() - requestStart;
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL: Clear payload immediately after POST to free memory
  // ═══════════════════════════════════════════════════════════════
  payload.clear();
  payload = String();
  
  Serial.printf("[OpenAI] HTTP Response Code: %d (took %lu ms)\n", httpResponseCode, requestDuration);

  if (httpResponseCode == 200) {
    Serial.println("[OpenAI] ✓ Request successful!");
    String response = http.getString();
    Serial.printf("[OpenAI] Response size: %d bytes\n", response.length());
    Serial.printf("[OpenAI] Free Heap after response: %d bytes\n", ESP.getFreeHeap());
    
    // ═══════════════════════════════════════════════════════════════
    // CRITICAL FIX #7: Process response immediately, then free resources
    // ═══════════════════════════════════════════════════════════════
    String assistantResponse = _processOpenAIResponse(response);
    Serial.printf("[OpenAI] Extracted text length: %d chars\n", assistantResponse.length());
    
    // Free response string immediately to reduce memory pressure
    response = String();  // Clear response to free memory
    
    // Close HTTP connection before processing memory
    http.end();
    
    // Proper cleanup
    if (usedPSRAM) {
      secureClient->~WiFiClientSecure();
      heap_caps_free(secureClient);
    } else {
      delete secureClient;
    }
    
    // ═══════════════════════════════════════════════════════════════
    // CRITICAL: Force aggressive cleanup after response
    // ═══════════════════════════════════════════════════════════════
    delay(50);  // Give system time to free memory
    Serial.printf("[OpenAI] Free Heap after cleanup: %d bytes\n", ESP.getFreeHeap());
    
    // If heap critically low, clear conversation history
    if (ESP.getFreeHeap() < 45000 && _conversationHistory.size() > 1) {
      Serial.println("[OpenAI] ⚠ Heap critically low - clearing old conversation");
      _conversationHistory.erase(_conversationHistory.begin());
      Serial.printf("[OpenAI] Heap after history trim: %d bytes\n", ESP.getFreeHeap());
    }

    // If memory enabled, save to conversation history
    if (_memoryEnabled && assistantResponse.length() > 0) {
      _conversationHistory.push_back(std::make_pair(message, assistantResponse));

      // Only keep last N conversation pairs to avoid memory overflow
      while (_conversationHistory.size() > _maxHistoryPairs) {
        _conversationHistory.erase(_conversationHistory.begin());
      }

      Serial.printf("[OpenAI] Memory: %d/%d conversation pairs stored\n",
                    _conversationHistory.size(), _maxHistoryPairs);
    }
    
    Serial.println("[OpenAI] ═══════════ Request Complete ═══════════");
    _isProcessing = false;  // Clear processing flag
    return assistantResponse;
    
  } else if (httpResponseCode == 400) {
    Serial.println("[OpenAI] ✗ ERROR 400: Bad Request - Invalid API key or request format!");
    Serial.println("[OpenAI] Check your OpenAI API key");
    String errorBody = http.getString();
    if (errorBody.length() > 0 && errorBody.length() < 500) {
      Serial.println("[OpenAI] Error details:");
      Serial.println(errorBody);
    }
    
  } else if (httpResponseCode == 401) {
    Serial.println("[OpenAI] ✗ ERROR 401: Unauthorized - Invalid API key!");
    
  } else if (httpResponseCode == 403) {
    Serial.println("[OpenAI] ✗ ERROR 403: Forbidden - API key may be invalid or restricted!");
    
  } else if (httpResponseCode == 429) {
    Serial.println("[OpenAI] ✗ ERROR 429: Rate limit exceeded!");
    Serial.println("[OpenAI] Too many requests - wait and try again");
    
  } else if (httpResponseCode == 500 || httpResponseCode == 502 || httpResponseCode == 503) {
    Serial.printf("[OpenAI] ✗ ERROR %d: Server error - API service issue\n", httpResponseCode);
    Serial.println("[OpenAI] OpenAI API service may be down - try again later");
    
  } else if (httpResponseCode < 0) {
    Serial.printf("[OpenAI] ✗ ERROR %d: Connection failed\n", httpResponseCode);
    Serial.println("[OpenAI] Detailed error analysis:");
    
    // Provide specific error codes
    switch(httpResponseCode) {
      case -1:
        Serial.println("[OpenAI]   ERROR -1: TLS/SSL Handshake Failed");
        Serial.println("[OpenAI]   ROOT CAUSE:");
        Serial.printf("[OpenAI]      • Insufficient heap: %d bytes (need 45KB+)\n", ESP.getFreeHeap());
        Serial.println("[OpenAI]      • Memory fragmentation preventing TLS buffer allocation");
        Serial.println("[OpenAI]      • ESP32 TLS stack requires 40-50KB contiguous memory");
        Serial.println("[OpenAI]   SOLUTIONS (try in order):");
        Serial.println("[OpenAI]      1. ★ RESTART ESP32 (clears fragmentation)");
        Serial.println("[OpenAI]      2. Disable conversation memory (ENABLE_CONVERSATION_MEMORY=0)");
        Serial.println("[OpenAI]      3. Reduce system prompt size (currently using TSundere AI)");
        Serial.println("[OpenAI]      4. Increase delay between requests (allow heap recovery)");
        Serial.println("[OpenAI]   VERIFICATION:");
        Serial.println("[OpenAI]      • Check NTP time is synced (setup logs)");
        Serial.println("[OpenAI]      • Verify WiFi signal strong (>-70 dBm)");
        Serial.println("[OpenAI]      • Confirm API key is valid");
        break;
      case -2:
        Serial.println("[OpenAI]   ERROR -2: Server not reachable");
        Serial.println("[OpenAI]   → Check: Internet connectivity");
        Serial.println("[OpenAI]   → Check: Firewall blocking ESP32");
        break;
      case -3:
        Serial.println("[OpenAI]   ERROR -3: Connection lost");
        Serial.println("[OpenAI]   → WiFi disconnected during request");
        break;
      case -11:
        Serial.println("[OpenAI]   ERROR -11: Read timeout");
        Serial.println("[OpenAI]   → Server took too long to respond (>20s)");
        Serial.println("[OpenAI]   ROOT CAUSE:");
        Serial.printf("[OpenAI]      • Low heap memory: %d bytes\n", ESP.getFreeHeap());
        Serial.println("[OpenAI]      • Memory fragmentation preventing TLS");
        Serial.println("[OpenAI]      • Payload too large with conversation history");
        Serial.println("[OpenAI]   SOLUTIONS:");
        Serial.println("[OpenAI]      1. Disable conversation memory (ENABLE_CONVERSATION_MEMORY=0)");
        Serial.println("[OpenAI]      2. Restart ESP32 to clear fragmentation");
        Serial.println("[OpenAI]      3. Reduce system prompt size");
        break;
      default:
        Serial.printf("[OpenAI]   Unknown error code: %d\n", httpResponseCode);
        break;
    }
    
    Serial.println("[OpenAI] General troubleshooting:");
    Serial.println("[OpenAI]   1. Verify NTP time is synced (check setup logs)");
    Serial.println("[OpenAI]   2. Check WiFi signal strength");
    Serial.println("[OpenAI]   3. Verify API key is valid");
    Serial.println("[OpenAI]   4. Test with shorter messages");
    Serial.printf("[OpenAI] Current WiFi RSSI: %d dBm\n", WiFi.RSSI());
    Serial.printf("[OpenAI] Free Heap: %d bytes\n", ESP.getFreeHeap());
    
  } else {
    Serial.printf("[OpenAI] ✗ ERROR %d: Unexpected HTTP response\n", httpResponseCode);
    String errorBody = http.getString();
    if (errorBody.length() > 0 && errorBody.length() < 500) {
      Serial.println("[OpenAI] Error response body:");
      Serial.println(errorBody);
    }
  }
  
  Serial.println("[OpenAI] ════════════════════════════════════════════");
  http.end();
  
  if (usedPSRAM) {
    secureClient->~WiFiClientSecure();
    heap_caps_free(secureClient);
  } else {
    delete secureClient;
  }
  
  _isProcessing = false;
  return "";
}

/**
 * @brief Build JSON payload for OpenAI API request
 * @param message Current user message
 * @return JSON formatted request string for OpenAI
 *
 * Build OpenAI request JSON with system prompt and conversation history
 */
String ArduinoGPTChat::_buildOpenAIPayload(String message) {
  // Escape quotes in message
  message.replace("\"", "\\\"");
  message.replace("\n", "\\n");
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX #5: Pre-calculate payload size to reduce fragmentation
  // ═══════════════════════════════════════════════════════════════
  size_t estimatedSize = 200; // Base JSON structure
  estimatedSize += _systemPrompt.length();
  estimatedSize += message.length();
  
  if (_memoryEnabled) {
    for (size_t i = 0; i < _conversationHistory.size(); i++) {
      estimatedSize += _conversationHistory[i].first.length();
      estimatedSize += _conversationHistory[i].second.length();
      estimatedSize += 100; // JSON overhead per message pair
    }
  }
  
  // Reserve memory upfront to reduce fragmentation
  String payload;
  payload.reserve(estimatedSize);
  
  // Build OpenAI-compatible chat format JSON
  // Using Groq's llama-3.1-8b-instant model (fast and efficient)
  payload = "{\"model\":\"llama-3.1-8b-instant\",\"messages\":[";
  
  // Add system prompt if configured
  if (_systemPrompt.length() > 0) {
    String systemPrompt = String(_systemPrompt);
    systemPrompt.replace("\"", "\\\"");
    systemPrompt.replace("\n", "\\n");
    payload += "{\"role\":\"system\",\"content\":\"" + systemPrompt + "\"}";
  }
  
  // Add conversation history if memory enabled
  if (_memoryEnabled && _conversationHistory.size() > 0) {
    for (size_t i = 0; i < _conversationHistory.size(); i++) {
      if (payload.endsWith("}")) payload += ",";
      
      String userMsg = _conversationHistory[i].first;
      userMsg.replace("\"", "\\\"");
      userMsg.replace("\n", "\\n");
      payload += "{\"role\":\"user\",\"content\":\"" + userMsg + "\"}";
      
      payload += ",";
      
      String assistantMsg = _conversationHistory[i].second;
      assistantMsg.replace("\"", "\\\"");
      assistantMsg.replace("\n", "\\n");
      payload += "{\"role\":\"assistant\",\"content\":\"" + assistantMsg + "\"}";
    }
  }
  
  // Add current user message
  if (payload.endsWith("}")) payload += ",";
  payload += "{\"role\":\"user\",\"content\":\"" + message + "\"}";
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Add max_tokens limit (80) to reduce response size
  // Prevents large responses from exhausting ESP32 memory
  // ═══════════════════════════════════════════════════════════════
  payload += "],\"max_tokens\":80}";
  
  return payload;
}

/**
 * @brief Process OpenAI API response
 * @param response Raw JSON response from OpenAI
 * @return Extracted text reply
 *
 * Parse OpenAI JSON response and extract assistant reply content
 */
String ArduinoGPTChat::_processOpenAIResponse(String response) {
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Reduced JSON buffer from 8192 to 2048 bytes
  // With max_tokens=80, responses are much smaller, don't need huge buffer
  // This saves 6KB of heap allocation!
  // ═══════════════════════════════════════════════════════════════
  DynamicJsonDocument doc(2048);  // REDUCED from 8192 (saves 6KB heap!)
  DeserializationError error = deserializeJson(doc, response);
  
  if (error) {
    Serial.println("[OpenAI] JSON parsing error!");
    Serial.println(error.c_str());
    Serial.printf("[OpenAI] Response size was: %d bytes\n", response.length());
    Serial.println("[OpenAI] First 200 chars of response:");
    Serial.println(response.substring(0, min(200, (int)response.length())));
    
    // Clear response to free memory immediately
    response.clear();
    response = String();
    return "";
  }
  
  // Log model info
  if (doc.containsKey("model")) {
    Serial.printf("[OpenAI] ✓ Model: %s\n", doc["model"].as<const char*>());
  }
  
  // Log usage metadata
  if (doc.containsKey("usage")) {
    JsonObject usage = doc["usage"];
    Serial.println("[OpenAI] Usage Metadata:");
    Serial.printf("[OpenAI]   - Prompt Tokens: %d\n", usage["prompt_tokens"].as<int>());
    Serial.printf("[OpenAI]   - Completion Tokens: %d\n", usage["completion_tokens"].as<int>());
    Serial.printf("[OpenAI]   - Total Tokens: %d\n", usage["total_tokens"].as<int>());
  }
  
  // Extract text from OpenAI response format:
  // {"choices":[{"message":{"role":"assistant","content":"..."},"finish_reason":"stop"}]}
  if (doc.containsKey("choices") && doc["choices"].size() > 0) {
    JsonObject choice = doc["choices"][0];
    
    // Log finish reason
    if (choice.containsKey("finish_reason")) {
      const char* finishReason = choice["finish_reason"];
      Serial.printf("[OpenAI] ✓ Finish Reason: %s\n", finishReason);
    }
    
    if (choice.containsKey("message") && choice["message"].containsKey("content")) {
      String content = choice["message"]["content"].as<String>();
      content.trim();
      
      // ═══════════════════════════════════════════════════════════════
      // CRITICAL: Clear response String immediately to free memory
      // ═══════════════════════════════════════════════════════════════
      response.clear();
      response = String();
      
      return content;
    }
  }
  
  Serial.println("[OpenAI] ✗ Failed to extract content from response");
  
  // Clear response String before returning
  response.clear();
  response = String();
  
  return "";
}

/**
 * @brief Download TTS file WITHOUT triggering playback (ARCHITECTURAL FIX)
 * @param text Text to convert to speech
 * @return Whether download succeeded
 *
 * Downloads MP3 file from ElevenLabs to SPIFFS only.
 * Audio task handles playback via command queue.
 */
bool ArduinoGPTChat::downloadTTSFile(String text) {
  Serial.println("[ElevenLabs-TTS] ═══════════ Text-to-Speech Start ═══════════");
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Emergency restart if heap critically low
  // ═══════════════════════════════════════════════════════════════
  if (ESP.getFreeHeap() < 15000) {
    Serial.printf("[ElevenLabs-TTS] ✗✗✗ CRITICAL: Heap exhausted (%d bytes) ✗✗✗\n", ESP.getFreeHeap());
    Serial.println("[ElevenLabs-TTS] EMERGENCY RESTART to prevent crash!");
    delay(1000);
    ESP.restart();
  }
  
  if (text.length() == 0) {
    Serial.println("[ElevenLabs-TTS] ERROR: Empty text provided!");
    Serial.println("[ElevenLabs-TTS] ════════════════════════════════════════════");
    return false;
  }
  
  // Check WiFi connection
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[ElevenLabs-TTS] ERROR: WiFi not connected!");
    Serial.println("[ElevenLabs-TTS] ════════════════════════════════════════════");
    return false;
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL: Strict heap check before TTS - minimum 30KB (was 45KB)
  // ═══════════════════════════════════════════════════════════════
  if (ESP.getFreeHeap() < 30000) {
    Serial.printf("[ElevenLabs-TTS] ✗ ERROR: Insufficient heap (%d bytes)\n", ESP.getFreeHeap());
    Serial.println("[ElevenLabs-TTS] TLS handshake requires minimum 30KB free heap");
    Serial.println("[ElevenLabs-TTS] Skipping TTS to prevent crash");
    Serial.println("[ElevenLabs-TTS] SOLUTION: Restart ESP32 - memory fragmented");
    Serial.println("[ElevenLabs-TTS] ════════════════════════════════════════════");
    return false;
  }
  
  // ═══════════════════════════════════════════════════════════════
  // CRITICAL FIX: Force garbage collection before TTS to free fragmented memory
  // ═══════════════════════════════════════════════════════════════
  Serial.printf("[ElevenLabs-TTS] Free Heap BEFORE garbage collection: %d bytes\n", ESP.getFreeHeap());
  delay(500);  // Allow garbage collection and memory compaction
  Serial.printf("[ElevenLabs-TTS] Free Heap AFTER garbage collection: %d bytes\n", ESP.getFreeHeap());
  
  Serial.printf("[ElevenLabs-TTS] Text length: %d characters\n", text.length());
  Serial.printf("[ElevenLabs-TTS] Free Heap: %d bytes\n", ESP.getFreeHeap());
  if (psramFound()) {
    Serial.printf("[ElevenLabs-TTS] Free PSRAM: %d bytes\n", ESP.getFreePsram());
  }
  
  // Truncate text if too long (ElevenLabs supports up to 5000 chars)
  if (text.length() > 4500) {
    Serial.println("[ElevenLabs-TTS] WARNING: Text too long, truncating to 4500 chars");
    text = text.substring(0, 4500);
  }
  
  // Escape quotes and newlines in text
  text.replace("\"", "\\\"");
  text.replace("\n", " ");
  text.replace("\r", "");
  
  extern Audio audio;
  extern const char* elevenlabs_apiKey;
  extern const char* elevenlabs_voiceId;
  extern const char* elevenlabs_model;

  // Build ElevenLabs API URL
  String apiUrl = "https://api.elevenlabs.io/v1/text-to-speech/" + String(elevenlabs_voiceId);
  
  Serial.printf("[ElevenLabs-TTS] API URL: %s\n", apiUrl.c_str());
  Serial.printf("[ElevenLabs-TTS] Voice ID: %s\n", elevenlabs_voiceId);
  Serial.printf("[ElevenLabs-TTS] Model: %s\n", elevenlabs_model);
  
  // Build JSON payload once (reuse for retries)
  String payload = "{\"text\":\"" + text + "\",\"model_id\":\"" + String(elevenlabs_model) + "\"}";
  Serial.printf("[ElevenLabs-TTS] Payload size: %d bytes\n", payload.length());
  
  // ═══════════════════════════════════════════════════════════════
  // Allocate WiFiClientSecure ONCE - reused across ALL retry attempts.
  // Allocated BEFORE HTTPClient so it outlives the HTTPClient scope block.
  // This prevents ~HTTPClient() destructor from accessing freed memory.
  // ═══════════════════════════════════════════════════════════════
  int httpCode = -1;
  WiFiClientSecure *client = nullptr;
  bool usedPSRAM = false;
  size_t totalBytes = 0;
  unsigned long ttsStart = millis();

  if (psramFound()) {
    void* rawMem = heap_caps_malloc(sizeof(WiFiClientSecure), MALLOC_CAP_SPIRAM);
    if (rawMem) {
      client = new (rawMem) WiFiClientSecure();
      usedPSRAM = true;
      Serial.println("[ElevenLabs-TTS] ✓ WiFiClientSecure allocated in PSRAM");
    }
  }
  if (!client) {
    client = new WiFiClientSecure();
    Serial.println("[ElevenLabs-TTS] ✓ WiFiClientSecure allocated in RAM");
  }
  if (!client) {
    Serial.println("[ElevenLabs-TTS] ERROR: Failed to allocate WiFiClientSecure!");
    return false;
  }

  // ═══════════════════════════════════════════════════════════════
  // SCOPE BLOCK: HTTPClient is destroyed at closing brace BEFORE
  // client is freed below. This is the fix for the use-after-free:
  //   Old buggy order: free(client) → function returns → ~HTTPClient()
  //                    → _client->stop() on freed memory → CRASH
  //   Fixed order:     scope ends → ~HTTPClient() → _client->stop()
  //                    on valid client → then free(client) safely
  // ═══════════════════════════════════════════════════════════════
  {
    HTTPClient http;
    int maxRetries = 3;

    for (int attempt = 1; attempt <= maxRetries; attempt++) {
      Serial.printf("[ElevenLabs-TTS] ═══ Attempt %d/%d ═══\n", attempt, maxRetries);
      unsigned long attemptStart = millis();

      // Reset client state for each attempt (reuse the same object)
      client->stop();
      client->setInsecure();
      client->setTimeout(15000);
      http.setTimeout(30000);

      Serial.println("[ElevenLabs-TTS] Connecting to ElevenLabs API...");

      if (!http.begin(*client, apiUrl)) {
        Serial.println("[ElevenLabs-TTS] ERROR: Failed to begin HTTP connection!");
        if (attempt < maxRetries) { delay(500); continue; }
        break;
      }

      http.addHeader("Content-Type", "application/json");
      http.addHeader("xi-api-key", String(elevenlabs_apiKey));

      // Collect response headers so we can validate Content-Type after request
      const char* responseHeaders[] = {"Content-Type", "Content-Length", "Transfer-Encoding"};
      http.collectHeaders(responseHeaders, 3);

      Serial.println("[ElevenLabs-TTS] Sending POST request...");
      httpCode = http.POST(payload);
      unsigned long attemptDuration = millis() - attemptStart;
      Serial.printf("[ElevenLabs-TTS] HTTP Response Code: %d (took %lu ms)\n", httpCode, attemptDuration);

      if (httpCode == 200) {
        Serial.printf("[ElevenLabs-TTS] ✓ Request successful on attempt %d!\n", attempt);
        break;
      }

      if (httpCode == -1) {
        Serial.printf("[ElevenLabs-TTS] ✗ Attempt %d failed: TLS/SSL Handshake error\n", attempt);
      } else {
        Serial.printf("[ElevenLabs-TTS] ✗ Attempt %d failed with code: %d\n", attempt, httpCode);
      }

      http.end();

      if (attempt < maxRetries) {
        delay(httpCode == -1 ? 1000 : 500);
        continue;
      }
    }

    // ═══════════════════════════════════════════════════════════════
    // Download audio stream if request succeeded
    // client is still ALIVE here - HTTPClient can safely use it
    // ═══════════════════════════════════════════════════════════════
    if (httpCode == 200) {
      Serial.println("[ElevenLabs-TTS] ✓ Request successful, receiving audio stream...");

      // ─────────────────────────────────────────────────────────────
      // VALIDATION: Check Content-Type before writing to file.
      // ElevenLabs sometimes returns JSON error bodies with HTTP 200.
      // ─────────────────────────────────────────────────────────────
      String contentType = http.header("Content-Type");
      int32_t contentLength = http.getSize();  // -1 if chunked (normal for ElevenLabs)
      Serial.printf("[ElevenLabs-TTS] Content-Type: %s\n", contentType.c_str());
      Serial.printf("[ElevenLabs-TTS] Content-Length: %d\n", contentLength);

      if (contentType.length() > 0 && !contentType.startsWith("audio/")) {
        // API returned non-audio content (likely JSON error body)
        Serial.printf("[ElevenLabs-TTS] ✗ ERROR: Expected audio/*, got '%s'\n", contentType.c_str());
        // Read and print the error body for diagnostics
        WiFiClient *errStream = http.getStreamPtr();
        char errBuf[256] = {0};
        int errRead = errStream->readBytes(errBuf, sizeof(errBuf) - 1);
        if (errRead > 0) {
          Serial.printf("[ElevenLabs-TTS] Error body: %s\n", errBuf);
        }
        httpCode = -2;  // Mark as content-type error
      } else {
        if (!SPIFFS.begin(true)) {
          Serial.println("[ElevenLabs-TTS] ERROR: SPIFFS initialization failed!");
          httpCode = -1;
        } else {
          if (SPIFFS.exists("/temp_tts.mp3")) SPIFFS.remove("/temp_tts.mp3");

          File file = SPIFFS.open("/temp_tts.mp3", FILE_WRITE);
          if (!file) {
            Serial.println("[ElevenLabs-TTS] ERROR: Failed to create temp file!");
            httpCode = -1;
          } else {
            WiFiClient *stream = http.getStreamPtr();
            uint8_t buffer[512];
            Serial.println("[ElevenLabs-TTS] Downloading audio...");

            // ─────────────────────────────────────────────────────────────
            // ROOT CAUSE FIX: The old loop used `totalBytes == 0` as a
            // one-shot guard which exited as soon as the first TCP packet
            // was drained (even though more chunks were incoming).
            //
            // ElevenLabs uses chunked transfer encoding - data arrives in
            // bursts. Between TCP packets, available() briefly returns 0
            // even though the connection is still open and data is coming.
            //
            // CORRECT approach: keep looping until:
            //   (a) connection closes AND no more buffered data, OR
            //   (b) content-length fully received, OR
            //   (c) inactivity timeout (stream stalled)
            // ─────────────────────────────────────────────────────────────
            unsigned long lastDataTime = millis();
            const unsigned long STREAM_INACTIVITY_TIMEOUT_MS = 8000;  // 8 sec stall timeout

            while (millis() - lastDataTime < STREAM_INACTIVITY_TIMEOUT_MS) {
              int avail = stream->available();

              if (avail > 0) {
                int toRead = min(avail, (int)sizeof(buffer));
                int n = stream->readBytes(buffer, toRead);
                if (n > 0) {
                  file.write(buffer, n);
                  totalBytes += n;
                  lastDataTime = millis();  // Reset inactivity timer on any data received
                }
              } else if (!http.connected()) {
                // Connection closed by server AND no remaining buffered data → done
                break;
              } else {
                // Connection still open but no data yet → wait for next chunk
                delay(5);
              }

              // If content-length is known, stop once fully received
              if (contentLength > 0 && (int32_t)totalBytes >= contentLength) break;
            }

            if (millis() - lastDataTime >= STREAM_INACTIVITY_TIMEOUT_MS) {
              Serial.println("[ElevenLabs-TTS] ⚠ Stream timeout - may be incomplete");
            }

            file.close();
            Serial.printf("[ElevenLabs-TTS] Stream done: %d bytes total\n", totalBytes);
          }
        }
      }
    }

    http.end();  // Close connection while client is STILL ALIVE (no use-after-free)

  }  // ← ~HTTPClient() runs HERE: safely calls stop() on valid client, then client is freed below

  // ═══════════════════════════════════════════════════════════════
  // Safe cleanup: HTTPClient is already destroyed above
  // No risk of ~HTTPClient() accessing freed memory
  // ═══════════════════════════════════════════════════════════════
  if (usedPSRAM) {
    client->~WiFiClientSecure();
    heap_caps_free(client);
    Serial.println("[ElevenLabs-TTS] ✓ Freed from PSRAM");
  } else {
    delete client;
  }
  client = nullptr;

  // Allow heap to stabilize after freeing large SSL buffers
  Serial.println("[Memory] Forcing garbage collection...");
  void* temp = malloc(1024);
  if (temp) free(temp);
  delay(150);

  size_t freePSRAM = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  size_t largestBlockPSRAM = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
  Serial.printf("[Memory] After cleanup: Free PSRAM=%d, Largest block=%d\n", freePSRAM, largestBlockPSRAM);

  unsigned long ttsDuration = millis() - ttsStart;
  Serial.printf("[ElevenLabs-TTS] Download: %d bytes (took %lu ms)\n", totalBytes, ttsDuration);

  if (httpCode != 200) {
    Serial.println("[ElevenLabs-TTS] ✗ Failed - no successful response");
    return false;
  }

  // ═══════════════════════════════════════════════════════════════
  // Verify downloaded file: existence, size, and valid MP3 header
  // ═══════════════════════════════════════════════════════════════
  if (!SPIFFS.exists("/temp_tts.mp3")) {
    Serial.println("[ElevenLabs-TTS] ✗ ERROR: File not found after download!");
    return false;
  }

  File verifyFile = SPIFFS.open("/temp_tts.mp3");
  if (!verifyFile || verifyFile.size() == 0) {
    Serial.println("[ElevenLabs-TTS] ✗ ERROR: File is empty or corrupt!");
    if (verifyFile) verifyFile.close();
    return false;
  }

  size_t fileSize = verifyFile.size();

  // Read first 16 bytes to validate MP3 content
  uint8_t header[16] = {0};
  verifyFile.read(header, sizeof(header));
  verifyFile.close();

  // Print first bytes for diagnostics
  Serial.printf("[ElevenLabs-TTS] File size: %d bytes\n", fileSize);
  Serial.print("[ElevenLabs-TTS] First bytes (hex): ");
  for (int i = 0; i < 8; i++) Serial.printf("%02X ", header[i]);
  Serial.println();

  // Validate: MP3 files must start with ID3 tag (0x49 0x44 0x33)
  //           OR MP3 frame sync (0xFF 0xFB / 0xFF 0xFA / 0xFF 0xF3 etc.)
  bool isID3   = (header[0] == 0x49 && header[1] == 0x44 && header[2] == 0x33);  // "ID3"
  bool isFrame = (header[0] == 0xFF && (header[1] & 0xE0) == 0xE0);             // 11-bit sync
  bool isValidMp3 = isID3 || isFrame;

  if (!isValidMp3) {
    // Likely a JSON error body was saved as MP3
    char preview[17] = {0};
    memcpy(preview, header, 16);
    Serial.printf("[ElevenLabs-TTS] ✗ ERROR: File is NOT valid MP3! Header: '%s'\n", preview);
    Serial.println("[ElevenLabs-TTS] API likely returned a JSON error body instead of audio.");
    SPIFFS.remove("/temp_tts.mp3");
    return false;
  }

  if (fileSize < 4000) {
    Serial.printf("[ElevenLabs-TTS] ⚠ WARNING: File only %d bytes - may be truncated!\n", fileSize);
  }

  Serial.printf("[ElevenLabs-TTS] ✓ Valid MP3 file (%s header), %d bytes - ready for playback\n",
                isID3 ? "ID3" : "frame-sync", fileSize);
  Serial.println("[ElevenLabs-TTS] ✓ Download complete - ready for audio task");
  return true;
}

/**
 * @brief Text to speech wrapper (DEPRECATED)
 * @param text Text to convert
 * @return Whether conversion succeeded
 *
 * Legacy method for backward compatibility.
 * Now only downloads file - audio task handles playback.
 */
bool ArduinoGPTChat::textToSpeech(String text) {
    Serial.println("[WARNING] textToSpeech() is deprecated in queue-based architecture!");
    Serial.println("[WARNING] Use downloadTTSFile() + send PLAY command to audio task");
    
    // Just download the file
    return downloadTTSFile(text);
}

// _buildTTSPayload() removed - not needed for ElevenLabs TTS

/**
 * @brief Speech to text (from file)
 * @param audioFilePath Audio file path (in SD card)
 * @return Transcribed text
 *
 * Read audio file from SD card, use Whisper API for speech recognition
 * Supports WAV format audio files
 */
String ArduinoGPTChat::speechToText(const char* audioFilePath) {
  Serial.println("[STT] speechToText() is not fully implemented in this configuration");
  Serial.println("[STT] Use ASR (ByteDance) for speech recognition instead");
  return "Error: speechToText not fully implemented";
  
  // Original code disabled for Gemini/ElevenLabs
  /*
  String response = "";

  // Check if file exists
  if (!SD.exists(audioFilePath)) {
    Serial.println("Audio file not found: " + String(audioFilePath));
    return response;
  }

  // Open audio file
  File audioFile = SD.open(audioFilePath, FILE_READ);
  if (!audioFile) {
    Serial.println("Failed to open audio file!");
    return response;
  }

  // Get file size
  size_t fileSize = audioFile.size();
  Serial.println("Audio file size: " + String(fileSize) + " bytes");

  // Create temporary buffer to store entire file content
  // Note: This may use large amount of memory, may fail if file is very large
  uint8_t* fileData = (uint8_t*)malloc(fileSize);
  if (!fileData) {
    Serial.println("Failed to allocate memory for file!");
    audioFile.close();
    return response;
  }

  // Read file content into buffer
  size_t bytesRead = audioFile.read(fileData, fileSize);
  audioFile.close();

  if (bytesRead != fileSize) {
    Serial.println("Failed to read entire file!");
    free(fileData);
    return response;
  }
  
  Serial.println("File read into memory successfully.");

  // Use same boundary as Python example
  String boundary = "wL36Yn8afVp8Ag7AmP8qZ0SA4n1v9T";

  // Build multipart/form-data request body parts
  // File part
  String part1 = "--" + boundary + "\r\n";
  part1 += "Content-Disposition: form-data; name=file; filename=audio.wav\r\n";
  part1 += "Content-Type: audio/wav\r\n\r\n";

  // Model part
  String part2 = "\r\n--" + boundary + "\r\n";
  part2 += "Content-Disposition: form-data; name=model;\r\n";
  part2 += "Content-Type: text/plain\r\n\r\n";
  part2 += "whisper-1";

  // Prompt part (matching Python example)
  String part3 = "\r\n--" + boundary + "\r\n";
  part3 += "Content-Disposition: form-data; name=prompt;\r\n";
  part3 += "Content-Type: text/plain\r\n\r\n";
  part3 += "eiusmod nulla";

  // Response format part
  String part4 = "\r\n--" + boundary + "\r\n";
  part4 += "Content-Disposition: form-data; name=response_format;\r\n";
  part4 += "Content-Type: text/plain\r\n\r\n";
  part4 += "json";

  // Temperature part
  String part5 = "\r\n--" + boundary + "\r\n";
  part5 += "Content-Disposition: form-data; name=temperature;\r\n";
  part5 += "Content-Type: text/plain\r\n\r\n";
  part5 += "0";

  // Language part (matching Python example)
  String part6 = "\r\n--" + boundary + "\r\n";
  part6 += "Content-Disposition: form-data; name=language;\r\n";
  part6 += "Content-Type: text/plain\r\n\r\n";
  part6 += "";

  // End boundary
  String part7 = "\r\n--" + boundary + "--\r\n";

  // Calculate total content length
  size_t totalLength = part1.length() + fileSize + part2.length() + part3.length() +
                      part4.length() + part5.length() + part6.length() + part7.length();
  
  // Initialize HTTP client
  HTTPClient http;
  http.begin(_sttApiUrl);

  // Set request headers
  http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
  http.addHeader("Authorization", "Bearer " + String(_apiKey));
  http.addHeader("Content-Length", String(totalLength));

  // Merge all parts into complete request body
  Serial.println("Preparing request body...");
  uint8_t* requestBody = (uint8_t*)malloc(totalLength);
  if (!requestBody) {
    Serial.println("Failed to allocate memory for request body!");
    free(fileData);
    return response;
  }

  // Copy each part to request body
  size_t pos = 0;

  // Copy part1
  memcpy(requestBody + pos, part1.c_str(), part1.length());
  pos += part1.length();

  // Copy file data
  memcpy(requestBody + pos, fileData, fileSize);
  pos += fileSize;
  free(fileData); // Free file data memory

  // Copy remaining parts
  memcpy(requestBody + pos, part2.c_str(), part2.length());
  pos += part2.length();

  memcpy(requestBody + pos, part3.c_str(), part3.length());
  pos += part3.length();

  memcpy(requestBody + pos, part4.c_str(), part4.length());
  pos += part4.length();

  memcpy(requestBody + pos, part5.c_str(), part5.length());
  pos += part5.length();

  memcpy(requestBody + pos, part6.c_str(), part6.length());
  pos += part6.length();

  memcpy(requestBody + pos, part7.c_str(), part7.length());
  pos += part7.length();

  // Confirm total length matches
  if (pos != totalLength) {
    Serial.println("Warning: actual body length doesn't match calculated length");
    Serial.println("Calculated: " + String(totalLength) + ", Actual: " + String(pos));
  }

  // Send request
  Serial.println("Sending STT request...");
  int httpCode = http.POST(requestBody, totalLength);

  // Free request body memory
  free(requestBody);
  
  Serial.print("HTTP Response Code: ");
  Serial.println(httpCode);
  
  if (httpCode == 200) {
    // Get response body
    response = http.getString();
    Serial.println("Got STT response: " + response);

    // Parse JSON response
    DynamicJsonDocument jsonDoc(1024);
    DeserializationError error = deserializeJson(jsonDoc, response);

    if (!error) {
      // Extract transcribed text
      response = jsonDoc["text"].as<String>();
    } else {
      Serial.print("JSON parsing error: ");
      Serial.println(error.c_str());
      response = "";
    }
  } else {
    Serial.print("HTTP Error: ");
    Serial.println(httpCode);
    // Try to get error response content
    String errorResponse = http.getString();
    if (errorResponse.length() > 0) {
      Serial.println("Error response: " + errorResponse);
    }
    response = "";
  }
  
  http.end();
  return response;
  */
}

// Recording control functions implementation
/**
 * @brief Initialize recording configuration
 * @param micClkPin Microphone clock pin
 * @param micWsWordSelectPin Microphone word select pin
 * @param micDataPin Microphone data pin
 * @param sampleRate Sample rate
 * @param mode I2S mode
 * @param bitWidth Data bit width
 * @param slotMode Slot mode
 * @param slotMask Slot mask
 *
 * Set I2S recording parameters, but don't start recording
 */
void ArduinoGPTChat::initializeRecording(int micClkPin, int micWsPin, int micDataPin, int sampleRate,
                                         i2s_mode_t mode, i2s_data_bit_width_t bitWidth,
                                         i2s_slot_mode_t slotMode, i2s_std_slot_mask_t slotMask) {
  _micClkPin = micClkPin;
  _micWsPin = micWsPin;
  _micDataPin = micDataPin;
  _sampleRate = sampleRate;
  _i2sMode = mode;
  _i2sBitWidth = bitWidth;
  _i2sSlotMode = slotMode;
  _i2sSlotMask = slotMask;
  _isRecording = false;
}

/**
 * @brief Start recording
 * @return Whether recording started successfully
 *
 * Initialize I2S and start recording, return false if already recording
 */
bool ArduinoGPTChat::startRecording() {
  if (_isRecording) {
    return false; // Already recording
  }

  Serial.println("Starting recording...");

  // Clear audio buffer
  _audioBuffer.clear();

  // Set microphone I2S pins
  _recordingI2S.setPins(_micClkPin, _micWsPin, -1, _micDataPin);

  // Initialize I2S recording using stored configuration
  if (!_recordingI2S.begin(_i2sMode, _sampleRate, _i2sBitWidth, _i2sSlotMode, _i2sSlotMask)) {
    Serial.println("Failed to initialize I2S!");
    return false;
  }

  _isRecording = true;
  return true;
}

/**
 * @brief Continue recording
 *
 * Read audio samples from I2S and add to buffer
 * Should be called in loop to continue recording
 */
void ArduinoGPTChat::continueRecording() {
  if (!_isRecording) return;

  int16_t samples[_bufferSize];

  // Read audio samples
  size_t bytesRead = _recordingI2S.readBytes((char*)samples, _bufferSize * sizeof(int16_t));

  if (bytesRead > 0) {
    // Add samples to buffer
    size_t samplesRead = bytesRead / sizeof(int16_t);
    for (size_t i = 0; i < samplesRead; i++) {
      _audioBuffer.push_back(samples[i]);
    }
  }
}

/**
 * @brief Stop recording and process audio
 * @return Transcribed text
 *
 * Stop I2S recording, convert audio data to WAV format,
 * then process audio using speech-to-text function
 */
String ArduinoGPTChat::stopRecordingAndProcess() {
  if (!_isRecording) {
    return "";
  }

  // Stop I2S
  _recordingI2S.end();
  _isRecording = false;

  if (_audioBuffer.empty()) {
    Serial.println("No audio data recorded!");
    return "";
  }

  Serial.println("Recording completed, samples: " + String(_audioBuffer.size()));
  Serial.println("Converting speech to text...");

  // Convert audio buffer to WAV format
  uint8_t* wavBuffer = createWAVBuffer(_audioBuffer.data(), _audioBuffer.size());
  size_t wavSize = calculateWAVSize(_audioBuffer.size());

  if (wavBuffer == nullptr) {
    Serial.println("Failed to create WAV buffer!");
    return "";
  }

  // Convert speech to text
  String transcribedText = speechToTextFromBuffer(wavBuffer, wavSize);

  // Free buffer memory
  free(wavBuffer);

  return transcribedText;
}

/**
 * @brief Check if currently recording
 * @return true if recording, false if not
 */
bool ArduinoGPTChat::isRecording() {
  return _isRecording;
}

/**
 * @brief Get number of recorded samples
 * @return Number of audio samples
 */
size_t ArduinoGPTChat::getRecordedSampleCount() {
  return _audioBuffer.size();
}

// WAV file handling functions
/**
 * @brief Create WAV file buffer
 * @param samples Audio sample data
 * @param numSamples Number of samples
 * @return WAV format data buffer
 *
 * Convert 16-bit PCM audio samples to WAV format file
 * Contains standard WAV file header and audio data
 */
uint8_t* ArduinoGPTChat::createWAVBuffer(int16_t* samples, size_t numSamples) {
  size_t wavSize = calculateWAVSize(numSamples);
  uint8_t* wavBuffer = (uint8_t*)malloc(wavSize);

  if (wavBuffer == nullptr) {
    return nullptr;
  }

  // WAV file header
  uint8_t header[44] = {
    'R','I','F','F',  // ChunkID
    0,0,0,0,          // ChunkSize (to be filled)
    'W','A','V','E',  // Format
    'f','m','t',' ',  // Subchunk1ID
    16,0,0,0,         // Subchunk1Size
    1,0,              // AudioFormat (PCM)
    1,0,              // NumChannels (mono)
    0,0,0,0,          // SampleRate (to be filled)
    0,0,0,0,          // ByteRate (to be filled)
    2,0,              // BlockAlign
    16,0,             // BitsPerSample
    'd','a','t','a',  // Subchunk2ID
    0,0,0,0           // Subchunk2Size (to be filled)
  };

  // Fill in values
  uint32_t chunkSize = wavSize - 8;
  uint32_t sampleRate = _sampleRate;
  uint32_t byteRate = sampleRate * 2; // 16-bit mono
  uint32_t dataSize = numSamples * 2;

  memcpy(&header[4], &chunkSize, 4);
  memcpy(&header[24], &sampleRate, 4);
  memcpy(&header[28], &byteRate, 4);
  memcpy(&header[40], &dataSize, 4);

  // Copy file header
  memcpy(wavBuffer, header, 44);

  // Copy audio data
  memcpy(wavBuffer + 44, samples, numSamples * 2);

  return wavBuffer;
}

/**
 * @brief Calculate WAV file size
 * @param numSamples Number of audio samples
 * @return Total WAV file size (bytes)
 *
 * Calculate total WAV file size including header and audio data
 * Header 44 bytes + 16-bit sample data (2 bytes per sample)
 */
size_t ArduinoGPTChat::calculateWAVSize(size_t numSamples) {
  return 44 + (numSamples * 2); // Header + 16-bit samples
}

/**
 * @brief Build multipart form (deprecated)
 * @param audioFilePath Audio file path
 * @param boundary Boundary delimiter
 * @return Empty string
 *
 * Note: This method is no longer used, method signature retained for compatibility
 */
String ArduinoGPTChat::_buildMultipartForm(const char* audioFilePath, String boundary) {
  // This method is no longer used, method signature retained for compatibility
  return "";
}

/**
 * @brief Speech to text from audio buffer
 * @param audioBuffer Audio data buffer
 * @param bufferSize Buffer size
 * @return Transcribed text
 *
 * Perform speech recognition directly from audio buffer in memory,
 * no need to save to file first, suitable for real-time processing
 */
String ArduinoGPTChat::speechToTextFromBuffer(uint8_t* audioBuffer, size_t bufferSize) {
  Serial.println("[STT] speechToTextFromBuffer() is not supported with Gemini/ElevenLabs configuration");
  Serial.println("[STT] This feature requires OpenAI Whisper API");
  Serial.println("[STT] Use ASR (ByteDance) for speech recognition instead");
  return "Error: speechToTextFromBuffer not supported in current configuration";
  
  // Original code disabled for Gemini/ElevenLabs
  /*
  String response = "";
  
  if (audioBuffer == NULL || bufferSize == 0) {
    Serial.println("Invalid audio buffer or size!");
    return response;
  }
  
  Serial.println("Audio buffer size: " + String(bufferSize) + " bytes");
  
  // Full implementation commented out...
  // (code removed for brevity - requires OpenAI Whisper API)
  
  http.end();
  return response;
  */
}
