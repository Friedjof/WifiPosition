# WiFi Position

ESP32-C3-basiertes WiFi-Positionierungssystem, das kontinuierlich WiFi-Netzwerke scannt und die Daten an einen zentralen Server sendet. Entwickelt für Indoor-Positionierung und WiFi-Netzwerkanalyse.

## Features

- **Automatisches WiFi-Scanning**: Scannt alle verfügbaren WiFi-Netzwerke im Umkreis
- **OLED-Display**: Zeigt Status und Scan-Ergebnisse auf einem 64x32 SSD1306 Display
- **WPA2-Enterprise**: Unterstützt sowohl WPA2-Enterprise (PEAP/TTLS) als auch offene/PSK-Netzwerke
- **NTP-Zeitsynchronisation**: Präzise Zeitstempel über NTP
- **HTTP-Upload**: Sendet Scan-Daten im JSON-Format an einen Server
- **Retry-Logik**: Automatische Wiederholungsversuche bei Verbindungsproblemen
- **Python-Backend**: Empfängt und loggt WiFi-Scan-Daten

## Hardware

- **MCU**: ESP32-C3 (esp32-c3-devkitm-1)
- **Display**: SSD1306 OLED (64x32 oder 72x40)
  - I2C-Adresse: 0x3C (oder 0x3D)
  - SDA: GPIO 5
  - SCL: GPIO 6

## Architektur

```
┌─────────────────┐
│   ESP32-C3      │
│                 │
│  - WiFi Scan    │
│  - OLED Display │
│  - HTTP Client  │
└────────┬────────┘
         │ HTTP POST
         │ (JSON)
         ▼
┌─────────────────┐
│  Python Server  │
│                 │
│  - FastAPI/HTTP │
│  - Logging      │
│  - Auth         │
└─────────────────┘
```

## Schnellstart

### 1. ESP32-C3 Firmware

#### Voraussetzungen

- [PlatformIO](https://platformio.org/) installiert
- ESP32-C3 Entwicklungsboard
- SSD1306 OLED-Display (optional)

#### Konfiguration

Passen Sie die Einstellungen in `src/main.cpp` an:

```cpp
// WiFi-Konfiguration (Upload-Netzwerk)
const char *kUploadSsid = "IhrWiFiName";
const char *kUploadUser = "username";  // Für WPA2-Enterprise
const char *kUploadPass = "password";

// Server-Konfiguration
const char *kServerHost = "192.168.1.100";
const uint16_t kServerPort = 8001;
const char *kServerPath = "/measurements";
const char *kAuthId = "IhrAuthToken";

// Scan-Intervall
const unsigned long kScanIntervalMs = 10000;  // 10 Sekunden
```

#### Build & Upload

```bash
# Projekt bauen
pio run

# Auf ESP32-C3 hochladen
pio run --target upload

# Serial Monitor öffnen
pio device monitor
```

Oder mit dem Makefile:

```bash
make build    # Projekt bauen
make upload   # Hochladen
make monitor  # Serial Monitor
make all      # Bauen + Hochladen + Monitor
```

### 2. Python Server

Siehe [server/README.md](server/README.md) für detaillierte Anweisungen.

**Quick Start:**

```bash
cd server

# Server starten
python main.py --auth-id "IhrAuthToken" --host 0.0.0.0 --port 8001
```

## JSON-Datenformat

Der ESP32-C3 sendet folgendes JSON-Format:

```json
{
  "device_id": "esp32c3-12AB34CD5678",
  "scan_ts": 1703856000,
  "auth_id": "zAn9dfme38fsKSretm9m43njd982jm",
  "fw": "0.1.0",
  "ap_connected": "39C3",
  "networks": [
    {
      "ssid": "WiFiName",
      "bssid": "AA:BB:CC:DD:EE:FF",
      "rssi": -45,
      "channel": 6,
      "auth": "WPA2_PSK"
    }
  ]
}
```

### Felder

| Feld | Typ | Beschreibung |
|------|-----|--------------|
| `device_id` | string | Eindeutige Geräte-ID (MAC-basiert) |
| `scan_ts` | integer | Unix-Timestamp des Scans (NTP-synchronisiert) |
| `auth_id` | string | Authentifizierungstoken |
| `fw` | string | Firmware-Version |
| `ap_connected` | string | SSID des Upload-Netzwerks |
| `networks` | array | Liste der gescannten WiFi-Netzwerke |

## Display-Anzeigen

Das OLED-Display zeigt verschiedene Status an:

- **SCAN**: WiFi-Netzwerke werden gescannt
- **CONNECT**: Verbindung zum Upload-Netzwerk
- **SEND**: Daten werden hochgeladen
- **OK**: Upload erfolgreich
- **ERROR**: Fehler aufgetreten
- **WAIT**: Countdown bis zum nächsten Scan

## Anwendungsfälle

- **Indoor-Positionierung**: Triangulation basierend auf RSSI-Werten
- **WiFi-Site-Survey**: Netzwerkabdeckung analysieren
- **IoT-Tracking**: Bewegungsprofile erstellen
- **Konferenz-Analytics**: WiFi-Nutzung auf Events (z.B. CCC)

## Entwicklung

### Projektstruktur

```
WifiPosition/
├── src/
│   └── main.cpp          # ESP32-C3 Firmware
├── server/
│   ├── main.py           # Python HTTP Server
│   └── README.md         # Server-Dokumentation
├── platformio.ini        # PlatformIO-Konfiguration
└── Makefile             # Build-Shortcuts
```

### Display-Konfiguration anpassen

Falls Ihr Display andere Abmessungen hat, ändern Sie in `src/main.cpp`:

```cpp
// Variante 1: 72x40 (ER-OLED042-1)
#define SCREEN_WIDTH 72
#define SCREEN_HEIGHT 40

// Variante 2: 64x48
#define SCREEN_WIDTH 64
#define SCREEN_HEIGHT 48

// Variante 3: 64x32 (Standard)
#define SCREEN_WIDTH 64
#define SCREEN_HEIGHT 32
```

### I2C-Scanner

Bei Display-Problemen führt die Firmware beim Start automatisch einen I2C-Scan durch. Die Ergebnisse werden im Serial Monitor angezeigt.

## Troubleshooting

### Display wird nicht erkannt

1. I2C-Scanner-Ausgabe im Serial Monitor prüfen
2. Alternative I2C-Adressen testen (0x3C oder 0x3D)
3. Alternative GPIO-Pins testen (5/6 oder 8/9)
4. Display-Abmessungen anpassen (siehe oben)

### Upload schlägt fehl

1. WiFi-Verbindung prüfen (SSID, Passwort)
2. Server-Erreichbarkeit testen (`ping` oder `curl`)
3. `auth_id` muss auf ESP32 und Server identisch sein
4. Retry-Logik aktiviert (bis zu 3 Versuche)

### Zeit nicht synchronisiert

- NTP-Server muss erreichbar sein (erfordert Internet)
- Bei fehlender NTP-Sync verwendet das System `millis()` als Fallback

## Lizenz

Dieses Projekt wurde für die 39C3 (Chaos Communication Congress) entwickelt.

## Version

**Firmware**: 0.1.0
**Server**: 0.1

## Credits

Entwickelt für WiFi-Positionierungs-Experimente und Indoor-Navigation.
