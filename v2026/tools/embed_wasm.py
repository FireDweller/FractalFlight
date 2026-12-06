"""Inline the compiled WebAssembly into the page so it is one self-contained file."""
import base64
import sys
from pathlib import Path

template, wasm, out = (Path(p) for p in sys.argv[1:4])
html = template.read_text(encoding="utf-8")
encoded = base64.b64encode(wasm.read_bytes()).decode("ascii")
if "__WASM_BASE64__" not in html:
    sys.exit("placeholder __WASM_BASE64__ not found in template")
out.write_text(html.replace("__WASM_BASE64__", encoded), encoding="utf-8")
print(f"{out}  ({out.stat().st_size // 1024} KB, wasm {wasm.stat().st_size // 1024} KB)")
