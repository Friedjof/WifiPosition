# WiFi Position Backend Server

Simple HTTP server to receive WiFi scan data from ESP32 devices.

## Quick Start

```bash
cd server

# Install dependencies (if needed)
pip install -r requirements.txt  # or use uv/poetry

# Run server
python main.py --auth-id "zAn9dfme38fsKSretm9m43njd982jm" --host 0.0.0.0 --port 8001
```

## Options

```
--host HOST           Bind address (default: 0.0.0.0)
--port PORT           Port number (default: 8080)
--auth-id AUTH_ID     Authentication token (required, or set WIFI_SCAN_AUTH_ID env var)
--log-level LEVEL     Log level: DEBUG, INFO, WARNING, ERROR (default: INFO)
--log-file FILE       Log to file (optional)
--log-payload MODE    Payload logging: none, summary, full (default: summary)
```

## Debugging

For verbose logging:
```bash
python main.py --auth-id "your-token" --log-level DEBUG --log-payload full
```

This will show:
- All incoming requests with path and IP
- Content-Length and received bytes
- JSON keys in payload
- Full validation errors with data preview

## Endpoints

- `POST /devices` - Accept WiFi scan measurements (main endpoint)
- `POST /ingest` - Alternative endpoint (legacy)
- `GET /health` - Health check

## ESP32 Configuration

ESP32 must send to the correct endpoint. In `src/main.cpp`:
```cpp
const char *kServerHost = "YOUR_SERVER_IP";
const uint16_t kServerPort = 8001;
const char *kServerPath = "/devices";
const char *kAuthId = "zAn9dfme38fsKSretm9m43njd982jm";  // Must match server
```
