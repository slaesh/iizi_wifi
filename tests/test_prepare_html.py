import gzip
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from prepare_html import build_html_header


def _extract_c_bytes(header_text: str, symbol: str) -> bytes:
    match = re.search(
        rf"const\s+uint8_t\s+{symbol}\[\]\s+PROGMEM\s*=\s*\{{([^}}]+)\}}",
        header_text,
    )
    assert match, f"{symbol} array not found in html.h"
    hex_values = [int(x.strip(), 16) for x in match.group(1).split(",") if x.strip()]
    return bytes(hex_values)


def test_build_html_header_generates_valid_minified_and_gzipped_assets():
    root = Path(__file__).resolve().parent.parent
    out_path = build_html_header(root)
    header = out_path.read_text(encoding="utf8")

    # index.html retains all runtime placeholders
    for placeholder in (
        "{{hostname}}",
        "{{wifi}}",
        "{{ip}}",
        "{{device_info}}",
        "{{close_ap_btn_disabled}}",
    ):
        assert placeholder in header, f"Missing placeholder {placeholder}"

    # wifi.html and params.html decompress cleanly to valid HTML
    wifi_html = gzip.decompress(_extract_c_bytes(header, "WIFI_HTML_GZ")).decode("utf8")
    params_html = gzip.decompress(_extract_c_bytes(header, "PARAMS_HTML_GZ")).decode("utf8")

    assert "/wifi-scan-results" in wifi_html
    assert "/wifi-save" in wifi_html
    assert "/info" in wifi_html
    assert "document.title" in wifi_html
    assert "is_scanning" in wifi_html
    assert "type=password" in wifi_html or 'type="password"' in wifi_html
    assert "console.log" not in wifi_html

    assert "/params-query" in params_html
    assert "/params-save" in params_html
    assert "/info" in params_html
    assert "document.title" in params_html
    assert ".join" in params_html
    assert "console.log" not in params_html

    assert "/close" in header
    assert "/reset" in header
