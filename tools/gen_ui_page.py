#!/usr/bin/env python3
"""Genera firmware/hart_diy/src/app/ui_page.h desde web/index.html.

La página web es UN solo archivo (HTML + CSS + JS, sin CDNs). El ESP32 la guarda en flash
como un literal de C++ y la placa virtual sirve la misma cabecera.

    python3 tools/gen_ui_page.py            # regenera la cabecera
    python3 tools/gen_ui_page.py --check    # falla si la cabecera no corresponde a web/ (CI)

Reglas que se verifican:
  * menos de 80 KB (docs/PLAN.md, S3);
  * sin recursos externos (http://, https://, //cdn...) ni archivos aparte;
  * UTF-8 válido y sin el delimitador del literal.
"""
import hashlib
import pathlib
import re
import sys

RAIZ = pathlib.Path(__file__).resolve().parent.parent
FUENTE = RAIZ / "web" / "index.html"
DESTINO = RAIZ / "firmware" / "hart_diy" / "src" / "app" / "ui_page.h"
LIMITE = 80 * 1024
DELIM = "HARTUI"


def generar() -> str:
    datos = FUENTE.read_bytes()
    texto = datos.decode("utf-8")              # falla si no es UTF-8
    if len(datos) >= LIMITE:
        sys.exit(f"web/index.html pesa {len(datos)} bytes: el limite es {LIMITE} (80 KB)")
    if f'){DELIM}"' in texto:
        sys.exit(f"web/index.html contiene el delimitador ){DELIM}\" del literal de C++")
    externos = re.findall(r'(?:src|href)\s*=\s*["\'](?!#|/api/|data:)([^"\']+)["\']', texto)
    externos += re.findall(r'url\(\s*["\']?(https?:)?//', texto)
    externos += re.findall(r'https?://', texto)
    if externos:
        sys.exit(f"web/index.html usa recursos externos: {externos[:5]}")
    sha = hashlib.sha256(datos).hexdigest()[:16]
    return (
        "// ui_page.h — GENERADO por tools/gen_ui_page.py desde web/index.html. NO EDITAR A MANO:\n"
        "// edita web/index.html y corre:  python3 tools/gen_ui_page.py\n"
        f"// {len(datos)} bytes (limite 80 KB), sha256 {sha}\n"
        "#pragma once\n"
        f'static const char UI_PAGE_HTML[] = R"{DELIM}({texto}){DELIM}";\n'
    )


def main() -> int:
    nuevo = generar()
    if "--check" in sys.argv[1:]:
        actual = DESTINO.read_text(encoding="utf-8") if DESTINO.exists() else ""
        if actual != nuevo:
            print("ui_page.h no corresponde a web/index.html: corre python3 tools/gen_ui_page.py")
            return 1
        print(f"ui_page.h al dia ({len(FUENTE.read_bytes())} bytes de pagina)")
        return 0
    DESTINO.write_text(nuevo, encoding="utf-8", newline="\n")
    print(f"{DESTINO.relative_to(RAIZ)}: {len(FUENTE.read_bytes())} bytes de pagina")
    return 0


if __name__ == "__main__":
    sys.exit(main())
