from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
SRC_DIR = ROOT / "src"

ARDUINO_GUARD_RE = re.compile(
    r"#ifdef\s+ARDUINO\s*\n\s*#include\s+<Arduino\.h>\s*\n\s*#endif",
    re.MULTILINE,
)


def test_esp_http_server_headers_have_arduino_guard():
    """Prevent INADDR_NONE collisions with IPAddress.h in Arduino+ESP-IDF hybrid builds."""
    missing = []
    for header in sorted(SRC_DIR.rglob("*.h")):
        text = header.read_text(encoding="utf8")
        include_pos = text.find("#include <esp_http_server.h>")
        if include_pos == -1:
            continue
        prefix = text[:include_pos]
        if not ARDUINO_GUARD_RE.search(prefix):
            missing.append(str(header.relative_to(ROOT)))

    assert not missing, (
        "Headers missing '#ifdef ARDUINO\\n#include <Arduino.h>\\n#endif' "
        f"before '#include <esp_http_server.h>': {missing}"
    )
