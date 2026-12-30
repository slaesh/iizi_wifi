#!/usr/bin/env python3
"""Local mock dev server for developing iizi_wifi portal HTML/CSS/JS without an ESP32."""

import html as html_lib
import json
import os
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parent.parent
HTML_DIR = ROOT / "html"

STATE = {
    "hostname": "slaesh-smahoo-308398d1a650",
    "version": "0.2.0-dev.1",
    "wifi": {"connected": True, "ssid": "mywlan", "rssi": -54, "ip": "192.168.178.199"},
    "ap_active": True,
    "info": [
        {"key": "hw", "label": "hw", "value": "rev1"},
        {"key": "mqtt", "label": "mqtt", "value": "connected"},
    ],
    "networks": [
        ["mywlan", -54],
        ["Guest-WiFi", -68],
        ["Weak-Net", -88],
        ["O'Reilly \"Lab\" <5G>", -61],
    ],
    "credentials": [["mywlan", "secret123"]],
    "params": [
        ["mqtt_host", "mqtt.slae.sh", "str", 40, "mqtt server", "mqtt"],
        ["mqtt_port", "3881", "int", 6, "mqtt port", "mqtt"],
        ["use_led", "yes", "enum|yes|no", 4, "use led", "led"],
        ["ota_auto", "true", "bool", 5, "auto ota", "ota"],
    ],
}


def render_page(name: str) -> bytes:
    css = (HTML_DIR / "common.css").read_text(encoding="utf8")
    html = (HTML_DIR / name).read_text(encoding="utf8").replace("{{common_css}}", css)
    if name == "index.html":
        w = STATE["wifi"]
        ssid_esc = html_lib.escape(str(w["ssid"]))
        wifi_str = f"connected to <b>{ssid_esc}</b>" if w["connected"] else "not connected"
        dev_info = "".join(
            [f"<span>version: {html_lib.escape(str(STATE['version']))}</span><br>"]
            + [
                f"<span>{html_lib.escape(str(i['label']))}: {html_lib.escape(str(i['value']))}</span><br>"
                for i in STATE["info"]
            ]
        )
        html = (
            html.replace("{{hostname}}", html_lib.escape(str(STATE["hostname"])))
            .replace("{{wifi}}", wifi_str)
            .replace("{{ip}}", html_lib.escape(str(w["ip"])))
            .replace("{{device_info}}", dev_info)
            .replace("{{close_ap_btn_disabled}}", "" if STATE["ap_active"] else "disabled")
        )
    return html.encode("utf8")


class PortalMockHandler(BaseHTTPRequestHandler):
    def _send(self, code: int, ctype: str, body: bytes) -> None:
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _read_json(self) -> dict:
        length = int(self.headers.get("Content-Length", "0"))
        return json.loads(self.rfile.read(length).decode("utf8")) if length else {}

    def do_GET(self) -> None:
        path = urlparse(self.path).path
        routes = {
            "/": ("text/html", lambda: render_page("index.html")),
            "/wifi": ("text/html", lambda: render_page("wifi.html")),
            "/params": ("text/html", lambda: render_page("params.html")),
            "/info": ("application/json", lambda: json.dumps({
                "hostname": STATE["hostname"],
                "version": STATE["version"],
                "ap_active": STATE["ap_active"],
                "wifi": STATE["wifi"],
                "info": STATE["info"],
            }).encode("utf8")),
            "/wifi-scan-results": ("application/json", lambda: json.dumps({
                "is_scanning": False,
                "n_networks": len(STATE["networks"]),
                "networks": STATE["networks"],
            }).encode("utf8")),
            "/wifi-query": ("application/json", lambda: json.dumps({
                "n_credentials": len(STATE["credentials"]),
                "credentials": STATE["credentials"],
            }).encode("utf8")),
            "/params-query": ("application/json", lambda: json.dumps({
                "n_params": len(STATE["params"]),
                "params": STATE["params"],
            }).encode("utf8")),
        }
        entry = routes.get(path)
        if not entry:
            return self._send(404, "text/plain", b"404")
        self._send(200, entry[0], entry[1]())

    def do_POST(self) -> None:
        path = urlparse(self.path).path
        if path == "/wifi-start-scan":
            return self._send(200, "text/plain", b"ok")
        if path == "/wifi-save":
            data = self._read_json()
            STATE["credentials"] = data.get("creds", [])
            return self._send(200, "text/plain", b"ok")
        if path == "/params-save":
            data = self._read_json()
            updates = dict(data.get("params", []))
            for item in STATE["params"]:
                if item[0] in updates:
                    item[1] = updates[item[0]]
            return self._send(200, "text/plain", b"ok")
        if path == "/close":
            STATE["ap_active"] = False
            return self._send(200, "text/plain", b"ok")
        if path == "/reset":
            return self._send(200, "text/plain", b"ok")
        self._send(404, "text/plain", b"404")


if __name__ == "__main__":
    port = int(os.environ.get("PORT", "8080"))
    print(f"iizi_wifi mock portal running on http://127.0.0.1:{port}")
    HTTPServer(("127.0.0.1", port), PortalMockHandler).serve_forever()
