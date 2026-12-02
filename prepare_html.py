import gzip
import os
from pathlib import Path

try:
    import minify_html
except ImportError:
    Import("env")
    env.Execute("$PYTHONEXE -m pip install minify-html")
    import minify_html


def minify_page(html_content: str, common_css: str) -> str:
    """Inject shared CSS and minify HTML, CSS, and inline JS."""
    raw = html_content.replace("{{common_css}}", common_css)
    minified = minify_html.minify(
        code=raw,
        minify_js=True,
        minify_css=True,
        remove_processing_instructions=True,
    )
    return minified.strip()


def to_c_byte_array(data: bytes) -> str:
    return ", ".join(f"0x{b:02x}" for b in data)


def build_html_header(root_dir: Path | str = ".") -> Path:
    root = Path(root_dir)
    html_dir = root / "html"
    template_path = html_dir / "html.h.template"
    output_path = root / "src" / "webserver" / "html" / "html.h"

    common_css = (html_dir / "common.css").read_text(encoding="utf8")
    template = template_path.read_text(encoding="utf8")

    # Plain minified string for index.html (uses runtime placeholder replacement)
    index_raw = (html_dir / "index.html").read_text(encoding="utf8")
    index_min = minify_page(index_raw, common_css)
    print(f"index.html: raw={len(index_raw)}B -> min={len(index_min)}B")
    template = template.replace("__index.html__", index_min)

    # Pre-gzipped PROGMEM byte arrays for static SPA pages
    for name in ("wifi.html", "params.html"):
        raw_html = (html_dir / name).read_text(encoding="utf8")
        min_html = minify_page(raw_html, common_css)
        gz_bytes = gzip.compress(min_html.encode("utf8"), compresslevel=9, mtime=0)
        print(f"{name}: raw={len(raw_html)}B -> min={len(min_html)}B -> gz={len(gz_bytes)}B")
        template = template.replace(f"__{name}.gz__", to_c_byte_array(gz_bytes))

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(template, encoding="utf8")
    return output_path


if __name__ == "__main__" or "SCons" in str(globals().get("__name__", "")) or "env" in globals():
    build_html_header(os.getcwd())
