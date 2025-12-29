#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define FW_VERSION "0.1.0"

// Display configuration - Try these variants:
// Variant 1: 72x40 (ER-OLED042-1 series)
//#define SCREEN_WIDTH 72
//#define SCREEN_HEIGHT 40

// Variant 2: 64x48 (some 0.42" displays)
//#define SCREEN_WIDTH 64
//#define SCREEN_HEIGHT 48

// Variant 3: 64x32 (common small OLED) - TRY THIS FIRST
#define SCREEN_WIDTH 64
#define SCREEN_HEIGHT 32

// Variant 4: 96x40 (rare)
//#define SCREEN_WIDTH 96
//#define SCREEN_HEIGHT 40

#define OLED_ADDR 0x3C
#define OLED_SDA 5
#define OLED_SCL 6

const char *kUploadSsid = "39C3-open";
const char *kUploadPass = "";
const char *kServerHost = "151.219.194.63";
const uint16_t kServerPort = 8001;
const char *kServerPath = "/measurements";
const char *kAuthId = "zAn9dfme38fsKSretm9m43njd982jm";

const unsigned long kScanIntervalMs = 10000;
const unsigned long kConnectTimeoutMs = 10000;
const int kMaxNetworks = 20;

const size_t kDocCapacity = JSON_OBJECT_SIZE(6)
                            + JSON_ARRAY_SIZE(kMaxNetworks)
                            + (kMaxNetworks * JSON_OBJECT_SIZE(5))
                            + (kMaxNetworks * 64)
                            + 256;

String gDeviceId;
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
int gLastHttpCode = 0;

const char *authModeToString(wifi_auth_mode_t mode) {
  switch (mode) {
    case WIFI_AUTH_OPEN:
      return "OPEN";
    case WIFI_AUTH_WEP:
      return "WEP";
    case WIFI_AUTH_WPA_PSK:
      return "WPA_PSK";
    case WIFI_AUTH_WPA2_PSK:
      return "WPA2_PSK";
    case WIFI_AUTH_WPA_WPA2_PSK:
      return "WPA_WPA2_PSK";
    case WIFI_AUTH_WPA2_ENTERPRISE:
      return "WPA2_ENTERPRISE";
    case WIFI_AUTH_WPA3_PSK:
      return "WPA3_PSK";
    case WIFI_AUTH_WPA2_WPA3_PSK:
      return "WPA2_WPA3_PSK";
    case WIFI_AUTH_WAPI_PSK:
      return "WAPI_PSK";
    default:
      return "UNKNOWN";
  }
}

String getDeviceId() {
  uint64_t mac = ESP.getEfuseMac();
  char id[32];
  snprintf(id, sizeof(id), "esp32c3-%04X%08X",
           (uint16_t)(mac >> 32), (uint32_t)mac);
  return String(id);
}

void scanI2C() {
  Serial.println("\n=== I2C SCANNER START ===");
  Serial.printf("Scanning SDA=%d SCL=%d\n", OLED_SDA, OLED_SCL);

  Wire.begin(OLED_SDA, OLED_SCL);
  delay(100);

  bool found = false;
  for(byte addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if(Wire.endTransmission() == 0) {
      Serial.printf("I2C device found at 0x%02X\n", addr);
      found = true;
    }
  }

  if (!found) {
    Serial.println("WARNING: No I2C devices found!");
    Serial.println("Try different pins: 5/6 or 8/9");
  }
  Serial.println("=== I2C SCANNER END ===\n");
}

bool connectToUploadWifi() {
  WiFi.begin(kUploadSsid, kUploadPass);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < kConnectTimeoutMs) {
    delay(200);
  }
  return WiFi.status() == WL_CONNECTED;
}

bool gDisplayAvailable = false;

void displayClear() {
  if (!gDisplayAvailable) return;
  display.clearDisplay();
  display.setCursor(0, 0);
}

void showScanScreen(int networkCount = -1) {
  Serial.printf("[DISPLAY] showScanScreen(%d)\n", networkCount);
  if (!gDisplayAvailable) {
    Serial.println("[DISPLAY] Display not available, skipping");
    return;
  }

  displayClear();
  display.println("SCAN");
  if (networkCount >= 0) {
    display.print("N:");
    display.println(networkCount);
  } else {
    display.println("...");
  }
  display.display();
  Serial.println("[DISPLAY] Screen updated");
}

void showConnectScreen() {
  Serial.println("[DISPLAY] showConnectScreen()");
  if (!gDisplayAvailable) return;

  displayClear();
  display.println("CONNECT");
  display.println(kUploadSsid);
  display.display();
}

void showUploadScreen(int networkCount, int rssi) {
  Serial.printf("[DISPLAY] showUploadScreen(%d, %d)\n", networkCount, rssi);
  if (!gDisplayAvailable) return;

  displayClear();
  display.println("SEND");
  display.print(networkCount);
  display.println(" APs");
  display.print(rssi);
  display.println("dBm");
  display.display();
}

void showSuccessScreen(int httpCode, int networkCount) {
  Serial.printf("[DISPLAY] showSuccessScreen(%d, %d)\n", httpCode, networkCount);
  if (!gDisplayAvailable) return;

  displayClear();
  display.print("OK ");
  display.println(httpCode);
  display.print(networkCount);
  display.println(" sent");
  display.display();
}

void showErrorScreen(const char *type, int code = 0) {
  Serial.printf("[DISPLAY] showErrorScreen(%s, %d)\n", type, code);
  if (!gDisplayAvailable) return;

  displayClear();
  display.print("ERR");
  if (code != 0) {
    display.print(" ");
    display.println(code);
  } else {
    display.println();
  }
  display.println(type);
  display.display();
}

void showWaitScreen(int secondsLeft) {
  Serial.printf("[DISPLAY] showWaitScreen(%d)\n", secondsLeft);
  if (!gDisplayAvailable) return;

  displayClear();
  display.println("WAIT");
  display.print(secondsLeft);
  display.println("s");
  display.display();
}

void showBootScreen() {
  Serial.println("[DISPLAY] showBootScreen()");
  if (!gDisplayAvailable) return;

  displayClear();
  display.println("ESP32-C3");
  display.println("WiFi Scan");
  display.println(FW_VERSION);
  // Show last 8 chars of device ID
  if (gDeviceId.length() > 8) {
    display.println(gDeviceId.substring(gDeviceId.length() - 8));
  }
  display.display();
  Serial.println("[DISPLAY] Boot screen shown");
}

const char* httpErrorToString(int code) {
  switch(code) {
    case -1: return "CONNECTION_REFUSED";
    case -2: return "SEND_HEADER_FAILED";
    case -3: return "SEND_PAYLOAD_FAILED";
    case -4: return "NOT_CONNECTED";
    case -5: return "CONNECTION_LOST";
    case -6: return "NO_STREAM";
    case -7: return "NO_HTTP_SERVER";
    case -8: return "TOO_LESS_RAM";
    case -9: return "ENCODING";
    case -10: return "STREAM_WRITE";
    case -11: return "READ_TIMEOUT";
    default: return "UNKNOWN";
  }
}

bool postPayload(const String &payload) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("ERROR: WiFi not connected");
    return false;
  }

  int rssi = WiFi.RSSI();
  Serial.printf("WiFi: IP=%s RSSI=%d dBm\n", WiFi.localIP().toString().c_str(), rssi);

  // Weak signal warning
  if (rssi < -75) {
    Serial.printf("WARNING: Weak WiFi signal (%d dBm)\n", rssi);
  }

  HTTPClient http;
  String url = String("http://") + kServerHost + ":" + String(kServerPort) + kServerPath;

  http.begin(url);
  http.setTimeout(20000);  // 20 seconds (39C3 network is slow)
  http.setReuse(false);    // Disable connection reuse (can cause issues)
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Connection", "close");

  Serial.printf("POST %s (%d bytes)\n", url.c_str(), payload.length());

  unsigned long startMs = millis();
  int code = http.POST(payload);
  unsigned long durationMs = millis() - startMs;

  String response = http.getString();
  http.end();

  if (code < 0) {
    Serial.printf("POST FAILED: %d (%s) after %lu ms\n", code, httpErrorToString(code), durationMs);
  } else {
    Serial.printf("POST -> %d (took %lu ms)\n", code, durationMs);
  }

  if (response.length() > 0) {
    Serial.printf("Response: %s\n", response.c_str());
  }

  gLastHttpCode = code;
  return code > 0 && code < 300;
}

void setup() {
  Serial.begin(115200);
  delay(500);  // Give serial time to initialize

  Serial.println("\n\n=== ESP32-C3 WiFi Scanner ===");
  gDeviceId = getDeviceId();
  Serial.printf("Device ID: %s\n", gDeviceId.c_str());
  Serial.printf("Firmware: %s\n", FW_VERSION);

  // === I2C SCANNER FIRST (find display) ===
  scanI2C();
  delay(1000);

  // === Initialize display ===
  Serial.printf("Initializing display %dx%d at 0x%02X (SDA=%d, SCL=%d)...\n",
                SCREEN_WIDTH, SCREEN_HEIGHT, OLED_ADDR, OLED_SDA, OLED_SCL);

  Wire.begin(OLED_SDA, OLED_SCL);
  delay(100);

  // Try to initialize display
  bool initSuccess = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);

  if (!initSuccess) {
    Serial.println("ERROR: SSD1306 init failed!");
    Serial.println("Trying alternative address 0x3D...");
    initSuccess = display.begin(SSD1306_SWITCHCAPVCC, 0x3D);
  }

  if (!initSuccess) {
    Serial.println("ERROR: Display init failed on both 0x3C and 0x3D!");
    Serial.println("Check:");
    Serial.println("  1) Uncomment different SCREEN_WIDTH/HEIGHT above");
    Serial.println("  2) Try pins 5/6 instead of 8/9");
    Serial.println("\nContinuing without display...");
    gDisplayAvailable = false;
  } else {
    Serial.println("Display initialized successfully!");
    gDisplayAvailable = true;

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.cp437(true);

    // Test pattern
    display.setCursor(0, 0);
    display.println("INIT OK");
    display.print(SCREEN_WIDTH);
    display.print("x");
    display.println(SCREEN_HEIGHT);
    display.display();
    delay(1000);

    showBootScreen();
    delay(2000);
  }

  // === WiFi setup ===
  Serial.println("Configuring WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoConnect(false);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(true);
  delay(100);

  Serial.println("Setup complete!\n");
}

void loop() {
  // Show scanning screen
  showScanScreen();
  Serial.println("Scanning for WiFi networks...");
  int networkCount = WiFi.scanNetworks();
  unsigned long scanTs = millis();

  if (networkCount < 0) {
    Serial.println("Scan failed.");
    showErrorScreen("SCAN");
    WiFi.scanDelete();
    delay(kScanIntervalMs);
    return;
  }

  Serial.printf("Found %d network(s).\n", networkCount);
  showScanScreen(networkCount);
  delay(500);

  DynamicJsonDocument doc(kDocCapacity);
  doc["device_id"] = gDeviceId;
  doc["scan_ts"] = (uint64_t)scanTs;
  doc["auth_id"] = kAuthId;
  doc["fw"] = FW_VERSION;
  doc["ap_connected"] = "";

  JsonArray networks = doc.createNestedArray("networks");
  int count = min(networkCount, kMaxNetworks);
  for (int i = 0; i < count; ++i) {
    JsonObject entry = networks.createNestedObject();
    entry["ssid"] = WiFi.SSID(i);
    entry["bssid"] = WiFi.BSSIDstr(i);
    entry["rssi"] = WiFi.RSSI(i);
    entry["channel"] = WiFi.channel(i);
    entry["auth"] = authModeToString(WiFi.encryptionType(i));
  }
  WiFi.scanDelete();

  // Show connecting screen
  showConnectScreen();
  bool connected = connectToUploadWifi();
  if (!connected) {
    Serial.println("Upload WiFi connection failed.");
    showErrorScreen("WiFi");
    WiFi.disconnect(true);
    delay(kScanIntervalMs);
    return;
  }

  doc["ap_connected"] = WiFi.SSID();
  String payload;
  serializeJson(doc, payload);

  // Show upload screen with network count and RSSI
  showUploadScreen(count, WiFi.RSSI());

  // Retry logic: try up to 3 times
  const int maxRetries = 3;
  bool ok = false;
  for (int attempt = 1; attempt <= maxRetries; attempt++) {
    if (attempt > 1) {
      Serial.printf("Retry %d/%d...\n", attempt, maxRetries);
      delay(1000);  // Wait 1s before retry
    }

    ok = postPayload(payload);
    if (ok) {
      break;  // Success!
    }

    // On failure, check if we should retry
    if (gLastHttpCode == -1 || gLastHttpCode == -11) {
      // Connection refused or timeout - worth retrying
      if (attempt < maxRetries) {
        Serial.println("Retrying...");
        continue;
      }
    } else {
      // Other errors - don't retry
      break;
    }
  }

  if (!ok) {
    Serial.printf("Upload failed after %d attempts.\n", maxRetries);
    showErrorScreen("Upload", gLastHttpCode);
    WiFi.disconnect(true);
    delay(kScanIntervalMs);
    return;
  }

  // Show success screen
  showSuccessScreen(gLastHttpCode, count);
  delay(1500);

  WiFi.disconnect(true);

  // Show wait screen with countdown
  for (int i = kScanIntervalMs / 1000; i > 0; i--) {
    showWaitScreen(i);
    delay(1000);
  }
}
