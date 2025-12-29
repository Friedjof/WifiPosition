#!/usr/bin/env python3
import argparse
import itertools
import json
import logging
import os
from http.server import BaseHTTPRequestHandler, HTTPServer
from logging.handlers import RotatingFileHandler

LOG = logging.getLogger("wifiscan")
REQUEST_COUNTER = itertools.count(1)


def configure_logging(level_name, log_file, max_bytes, backups):
    level = getattr(logging, level_name.upper(), None)
    if not isinstance(level, int):
        raise ValueError(f"invalid log level: {level_name}")

    formatter = logging.Formatter(
        "%(asctime)s %(levelname)s %(message)s", "%Y-%m-%d %H:%M:%S"
    )

    handlers = []
    stream_handler = logging.StreamHandler()
    stream_handler.setFormatter(formatter)
    handlers.append(stream_handler)

    if log_file:
        file_handler = RotatingFileHandler(
            log_file, maxBytes=max_bytes, backupCount=backups, encoding="utf-8"
        )
        file_handler.setFormatter(formatter)
        handlers.append(file_handler)

    LOG.handlers = handlers
    LOG.setLevel(level)
    LOG.propagate = False


def mask_token(value):
    if not value:
        return "<empty>"
    if len(value) <= 4:
        return "*" * len(value)
    return f"{value[:2]}***{value[-2:]}(len={len(value)})"


def truncate_text(value, limit):
    if limit <= 0:
        return value
    if len(value) <= limit:
        return value
    return f"{value[:limit]}...(truncated)"


def log_payload(data, mode, max_networks, payload_limit, request_id):
    if mode == "none":
        return

    networks = data.get("networks")
    if not isinstance(networks, list):
        networks = []

    if mode == "full":
        raw = json.dumps(data, separators=(",", ":"), ensure_ascii=False)
        raw = truncate_text(raw, payload_limit)
        LOG.info("[%s] payload full: %s", request_id, raw)
        return

    summary = {
        "device_id": data.get("device_id"),
        "scan_ts": data.get("scan_ts"),
        "auth_id": mask_token(str(data.get("auth_id"))),
        "fw": data.get("fw"),
        "ap_connected": data.get("ap_connected"),
        "network_count": len(networks),
    }
    LOG.info("[%s] payload summary: %s", request_id, summary)

    if max_networks <= 0:
        return

    for index, network in enumerate(networks[:max_networks], start=1):
        LOG.info(
            "[%s] network %d/%d: ssid=%s bssid=%s rssi=%s channel=%s auth=%s",
            request_id,
            index,
            len(networks),
            network.get("ssid", ""),
            network.get("bssid", ""),
            network.get("rssi", ""),
            network.get("channel", ""),
            network.get("auth", ""),
        )


def make_handler(expected_auth_id, log_payload_mode, log_payload_max, log_networks_max):
    expected_token = expected_auth_id
    payload_mode = log_payload_mode
    payload_max = log_payload_max
    networks_max = log_networks_max

    class WifiScanHandler(BaseHTTPRequestHandler):
        server_version = "WifiScanServer/0.1"
        expected_auth_id = expected_token
        log_payload_mode = payload_mode
        log_payload_max = payload_max
        log_networks_max = networks_max

        def _send_json(self, status, payload):
            body = json.dumps(payload).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _unauthorized(self):
            self._send_json(401, {"status": "error", "error": "unauthorized"})

        def do_GET(self):
            request_id = next(REQUEST_COUNTER)
            if self.path in ("/", "/health"):
                LOG.debug("[%s] health check from %s", request_id, self.client_address[0])
                self._send_json(200, {"status": "ok"})
            else:
                LOG.warning("[%s] unknown path: %s", request_id, self.path)
                self._send_json(404, {"status": "error", "error": "not_found"})

        def do_POST(self):
            request_id = next(REQUEST_COUNTER)
            LOG.info("[%s] POST %s from %s", request_id, self.path, self.client_address[0])

            if self.path not in ("/ingest", "/devices"):
                LOG.warning("[%s] unknown path: %s", request_id, self.path)
                self._send_json(404, {"status": "error", "error": "not_found"})
                return

            length = int(self.headers.get("Content-Length", "0"))
            LOG.debug("[%s] Content-Length: %d", request_id, length)
            if length <= 0:
                LOG.warning("[%s] empty body from %s", request_id, self.client_address[0])
                self._send_json(400, {"status": "error", "error": "empty_body"})
                return

            try:
                raw = self.rfile.read(length)
                LOG.debug("[%s] Received %d bytes", request_id, len(raw))
                data = json.loads(raw)
            except Exception as e:
                preview = truncate_text(
                    raw.decode("utf-8", errors="replace"), self.log_payload_max
                )
                LOG.warning("[%s] invalid_json error=%s body=%s", request_id, str(e), preview)
                self._send_json(400, {"status": "error", "error": "invalid_json"})
                return

            # Log what we received
            LOG.info("[%s] Parsed JSON keys: %s", request_id, list(data.keys()) if isinstance(data, dict) else "not a dict")

            errors = []
            if not isinstance(data, dict):
                errors.append("payload must be an object")
            if "device_id" not in data:
                errors.append("device_id is required")
            if "scan_ts" not in data:
                errors.append("scan_ts is required")
            if "auth_id" not in data:
                errors.append("auth_id is required")
            networks = data.get("networks")
            if not isinstance(networks, list):
                errors.append("networks must be a list")

            if errors:
                LOG.warning("[%s] validation errors: %s data_preview=%s", request_id, errors,
                           truncate_text(str(data), 500))
                self._send_json(422, {"status": "error", "errors": errors})
                return

            auth_id = data.get("auth_id")
            if self.expected_auth_id and auth_id != self.expected_auth_id:
                LOG.warning(
                    "[%s] unauthorized from %s (auth_id=%s)",
                    request_id,
                    self.client_address[0],
                    mask_token(str(auth_id)),
                )
                self._unauthorized()
                return

            device_id = data.get("device_id", "unknown")
            log_payload(
                data,
                self.log_payload_mode,
                self.log_networks_max,
                self.log_payload_max,
                request_id,
            )
            LOG.info(
                "[%s] accepted device_id=%s networks=%d",
                request_id,
                device_id,
                len(networks),
            )
            self._send_json(200, {"status": "ok", "received": len(networks)})

        def log_message(self, fmt, *args):
            LOG.debug(fmt, *args)

    return WifiScanHandler


def main():
    default_auth_id = os.environ.get("WIFI_SCAN_AUTH_ID", "")

    parser = argparse.ArgumentParser(description="WiFi scan ingest server")
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", default=8080, type=int)
    parser.add_argument("--auth-id", default=default_auth_id)
    parser.add_argument("--log-level", default="INFO")
    parser.add_argument("--log-file", default="")
    parser.add_argument("--log-max-bytes", default=5_000_000, type=int)
    parser.add_argument("--log-backups", default=3, type=int)
    parser.add_argument("--log-payload", default="summary", choices=["none", "summary", "full"])
    parser.add_argument("--log-payload-max", default=4096, type=int)
    parser.add_argument("--log-networks-max", default=5, type=int)
    args = parser.parse_args()

    if not args.auth_id:
        parser.error("auth-id is required (set --auth-id or WIFI_SCAN_AUTH_ID)")

    configure_logging(args.log_level, args.log_file, args.log_max_bytes, args.log_backups)

    masked_auth = mask_token(args.auth_id)
    LOG.info(
        "listening on http://%s:%d (auth_id: %s)", args.host, args.port, masked_auth
    )

    handler = make_handler(
        args.auth_id, args.log_payload, args.log_payload_max, args.log_networks_max
    )
    httpd = HTTPServer((args.host, args.port), handler)
    httpd.serve_forever()


if __name__ == "__main__":
    main()
