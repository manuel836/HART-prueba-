#!/usr/bin/env python3
"""gen_demo.py — Arma la carpeta de la demo en el navegador (S7) para GitHub Pages.

La página es LA MISMA que sirve el ESP32 (web/index.html): solo se le agregan, al final
del <head>, hart_demo.js (la placa virtual en WebAssembly, la genera em++) y demo.js (que
cambia fetch() de /api/ por la API de la placa virtual y pone el panel de la demo).

  python3 tools/gen_demo.py web/index.html sim/wasm/demo.js sim/build/demo
"""
import shutil
import sys
from pathlib import Path

MARCA = "<!-- demo en el navegador (tools/gen_demo.py) -->"


def main() -> int:
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    pagina, demo_js, destino = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    html = pagina.read_text(encoding="utf-8")
    if html.count("</head>") != 1:
        print("la pagina debe tener exactamente un </head>")
        return 1
    scripts = f'{MARCA}\n<script src="hart_demo.js"></script>\n<script src="demo.js"></script>\n</head>'
    html = html.replace("</head>", scripts, 1)
    destino.mkdir(parents=True, exist_ok=True)
    (destino / "index.html").write_text(html, encoding="utf-8")
    shutil.copyfile(demo_js, destino / "demo.js")
    (destino / ".nojekyll").write_text("", encoding="utf-8")   # GitHub Pages: servir tal cual
    print(f"{destino}/index.html: la pagina del ESP32 ({len(html)} bytes) + hart_demo.js + demo.js")
    return 0


if __name__ == "__main__":
    sys.exit(main())
