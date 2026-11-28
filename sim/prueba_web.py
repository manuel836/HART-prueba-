#!/usr/bin/env python3
"""Prueba HTTP de la placa virtual (S3): arranca placa_virtual --web en TIEMPO REAL y la
recorre como lo haría el teléfono (página, modo, escanear, equipo, PV en vivo, exportar).

    make -C sim web-test          (o: python3 sim/prueba_web.py [puerto])

Solo biblioteca estándar de Python. Complementa a pruebas/s3_api.txt (que corre la MISMA
app::Api en tiempo virtual): aquí se prueba el servidor real (cpp-httplib), las cabeceras,
la descarga y el apagado limpio con Ctrl+C.
"""
import json
import os
import signal
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request

AQUI = os.path.dirname(os.path.abspath(__file__))
PUERTO = int(sys.argv[1]) if len(sys.argv) > 1 else 18765
BASE = f"http://127.0.0.1:{PUERTO}"
ok = fallas = 0


def check(cond, texto):
    global ok, fallas
    if cond:
        ok += 1
        print(f"   ok    {texto}")
    else:
        fallas += 1
        print(f"   FALLA {texto}")


def pedir(metodo, ruta, cuerpo=None):
    datos = None if cuerpo is None else json.dumps(cuerpo).encode()
    rq = urllib.request.Request(BASE + ruta, data=datos, method=metodo)
    if datos is not None:
        rq.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(rq, timeout=5) as r:
            return r.status, dict(r.headers), r.read()
    except urllib.error.HTTPError as e:
        return e.code, dict(e.headers), e.read()


def pedir_json(metodo, ruta, cuerpo=None):
    st, h, b = pedir(metodo, ruta, cuerpo)
    return st, h, json.loads(b.decode("utf-8"))


def esperar(cond, max_s, paso=0.25):
    t0 = time.time()
    while time.time() - t0 < max_s:
        r = cond()
        if r:
            return r
        time.sleep(paso)
    return None


def main():
    exe = os.path.join(AQUI, "placa_virtual.exe" if os.name == "nt" else "placa_virtual")
    proc = subprocess.Popen([exe, "--escenario", "banco_hart7", "--web", str(PUERTO), "--host", "127.0.0.1"],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        def abierto():
            try:
                socket.create_connection(("127.0.0.1", PUERTO), timeout=0.3).close()
                return True
            except OSError:
                return False
        if not esperar(abierto, 10, 0.1):
            print("FALLA: el servidor no abrio el puerto")
            return 1

        print("== pagina y estado")
        st, h, b = pedir("GET", "/")
        check(st == 200 and h.get("Content-Type", "").startswith("text/html"), f"GET / -> {st} {h.get('Content-Type')}")
        check(len(b) < 80 * 1024 and b"<title>HART DIY</title>" in b, f"pagina de {len(b)} bytes (< 80 KB) con titulo")
        check(b"http://" not in b and b"https://" not in b, "sin recursos externos (CDN)")
        check(h.get("Cache-Control") == "no-store", "Cache-Control: no-store")
        st, _, j = pedir_json("GET", "/api/state")
        check(st == 200 and j["lazo"]["modo"] == "LAZO" and j["lazo"]["k1"] is False, "estado inicial: LAZO, K1 abierto")

        print("== ALIMENTAR, escanear y leer el equipo")
        st, _, j = pedir_json("POST", "/api/power", {"on": True})
        check(st == 200 and j["aceptado"], f"POST /api/power on -> {st} aceptado={j.get('aceptado')}")
        r = esperar(lambda: (lambda j: j if j["lazo"]["evento"] and j["lazo"]["evento"]["codigo"] == "POWER_ON" else None)(
            pedir_json("GET", "/api/state")[2]), 5)
        check(r is not None, "evento POWER_ON (lazo alimentado por la placa)")
        st, _, j = pedir_json("POST", "/api/scan", {"max": 0})
        check(st == 202, f"POST /api/scan -> {st}")
        r = esperar(lambda: (lambda j: j if not j["hart"]["scan"]["activo"] and j["hart"]["equipos"] else None)(
            pedir_json("GET", "/api/scan")[2]), 20)
        check(r is not None and r["hart"]["equipos"][0]["tag"] == "PT-101", "scan encuentra PT-101")
        pedir("GET", "/api/device?addr=0")
        r = esperar(lambda: (lambda j: j if j["info"] else None)(pedir_json("GET", "/api/device?addr=0")[2]), 20, 0.5)
        check(r is not None and r["rango"]["urv"] == 1000 and r["tag_largo"] == "PT-101 CALDERA 2 VAPOR",
              "datos del equipo completos (rango y TAG largo)")

        print("== PV en vivo (tiempo real, como la pagina: cada 300 ms)")
        visto, cambios, t_ini, t_fin = None, 0, None, None
        t0 = time.time()
        while time.time() - t0 < 8:
            st, _, j = pedir_json("GET", "/api/pv?addr=0")
            if st == 200 and j.get("pv"):
                tpv = j["t"] - j["pv"]["edad_ms"]
                if tpv != visto:
                    if visto is not None:
                        t_ini = visto if t_ini is None else t_ini
                        cambios += 1
                        t_fin = tpv
                    visto = tpv
            time.sleep(0.3)
        tasa = cambios / ((t_fin - t_ini) / 1000.0) if cambios and t_fin > t_ini else 0
        # en tiempo real (CI compartido) se tolera un poco de retraso; el criterio exacto lo
        # verifica pruebas/s3_api.txt en tiempo virtual
        check(tasa >= 1.8, f"la PV cambio {cambios} veces: {tasa:.2f} por segundo")
        check(j.get("en_vivo") is True and j["pv"]["valor"] == 500, "en vivo, PV = 500 kPa")

        print("== exportar")
        st, h, b = pedir("GET", "/api/export?fmt=csv")
        check(st == 200 and 'filename="inventario_hart.csv"' in h.get("Content-Disposition", ""),
              f"CSV: {st} {h.get('Content-Disposition')}")
        lineas = b.decode("utf-8-sig").strip().split("\r\n")
        check(len(lineas) == 2 and lineas[0].startswith('"direccion","tag"') and lineas[1].startswith('0,"PT-101"'),
              f"CSV con encabezado y 1 equipo ({len(lineas)} lineas)")
        st, h, j = pedir_json("GET", "/api/export?fmt=json")
        check(st == 200 and j["equipos"][0]["tag"] == "PT-101" and j["equipos"][0]["info_completa"], "JSON del inventario")

        print("== ajustes y bitacora (S4)")
        st, _, j = pedir_json("GET", "/api/settings")
        check(st == 200 and j["tx_amp"] == 46 and j["wifi_clave_de_fabrica"] is True, "GET /api/settings (de fabrica)")
        st, _, j = pedir_json("POST", "/api/settings", {"tx_amp": 50, "wifi_clave": "Mantenimiento2026"})
        check(st == 200 and j["guardado"] and j["tx_amp"] == 50 and j["wifi_clave_de_fabrica"] is False,
              "POST /api/settings guarda y aplica")
        _, _, b = pedir("GET", "/api/settings")
        check(b"Mantenimiento2026" not in b, "la clave del WiFi nunca sale de la placa")
        st, _, j = pedir_json("POST", "/api/settings", {"tx_amp": 99})
        check(st == 400 and "30 a 70" in j.get("error", ""), f"tx_amp fuera de rango -> {st}")
        st, _, j = pedir_json("POST", "/api/settings/fabrica", {})
        check(st == 200 and j["tx_amp"] == 46, "ajustes de fabrica")
        st, h, b = pedir("GET", "/api/log?fmt=txt")
        check(st == 200 and 'filename="bitacora_hart.txt"' in h.get("Content-Disposition", "") and
              b.startswith(b"Bitacora HART DIY") and b"[hart] scan: 1 equipo(s)" in b, "bitacora descargable (txt)")

        print("== escritura con candados (S5): DIP, token y releido")
        st, _, j = pedir_json("POST", "/api/write/prepare", {"dir": 0, "campo": "tag", "valor": "PT-102"})
        check(st == 409 and j.get("codigo") == "SWITCH_OFF", f"DIP ESCRITURA en OFF -> {st} {j.get('codigo')}")
        proc.stdin.write(b"sim dip escritura on\n")
        proc.stdin.flush()
        r = esperar(lambda: (lambda j: j if j["escritura"]["dip"] else None)(pedir_json("GET", "/api/state")[2]), 5)
        check(r is not None, "DIP ESCRITURA en ON (desde la consola de la placa virtual)")
        st, _, j = pedir_json("POST", "/api/write/prepare", {"dir": 0, "campo": "tag", "valor": "PT-102"})
        p = j.get("pendiente") or {}
        check(st == 200 and j.get("estado") == "pendiente" and p.get("antes") == "TAG 'PT-101'" and
              p.get("despues") == "TAG 'PT-102'" and p.get("cmd") == 18,
              f"preparar -> {st}: {p.get('antes')} -> {p.get('despues')} (cmd {p.get('cmd')})")
        tok = int(p.get("token", 0))
        st, _, j = pedir_json("POST", "/api/write/commit", {"token": tok ^ 1})
        check(st == 409 and j.get("codigo") == "TOKEN_MISMATCH", f"codigo equivocado -> {st} {j.get('codigo')}")
        st, _, j = pedir_json("POST", "/api/write/commit", {"token": tok})
        check(st == 202, f"confirmar -> {st}")
        r = esperar(lambda: (lambda j: j if j.get("resultado") and j["resultado"]["terminada"] else None)(
            pedir_json("GET", "/api/write")[2]), 10)
        res = (r or {}).get("resultado") or {}
        check(res.get("ok") and res.get("eco_ok") and res.get("verificado") and res.get("releido") == "TAG 'PT-102'",
              f"escrito, eco correcto y releido: {res.get('releido')}")

        print("== corriente fija (S5b): la barra de la pagina y la salida por sendBeacon (text/plain)")
        st, _, j = pedir_json("POST", "/api/write/prepare", {"dir": 0, "campo": "corriente", "valor": "12"})
        tok = int((j.get("pendiente") or {}).get("token", 0))
        st, _, j = pedir_json("POST", "/api/write/commit", {"token": tok})
        check(st == 202, f"corriente 12 mA -> {st}")
        r = esperar(lambda: (lambda j: j if j["escritura"]["fija"] else None)(pedir_json("GET", "/api/state")[2]), 10)
        f = (r or {}).get("escritura", {}).get("fija") or {}
        check(f.get("ma") == 12 and f.get("tag") == "PT-102", f"/api/state: en corriente fija {f.get('ma')} mA")
        rq = urllib.request.Request(BASE + "/api/write/salir", data=b'{"motivo":"se oculto o cerro la pagina"}',
                                    method="POST")
        rq.add_header("Content-Type", "text/plain;charset=UTF-8")   # así lo manda navigator.sendBeacon()
        with urllib.request.urlopen(rq, timeout=5) as resp:
            check(resp.status == 200, f"POST /api/write/salir (text/plain) -> {resp.status}")
        r = esperar(lambda: (lambda j: j if not j["escritura"]["fija"] else None)(pedir_json("GET", "/api/state")[2]), 10)
        check(r is not None, "salio de corriente fija")
        _, _, b = pedir("GET", "/api/log?fmt=txt")
        check(b"fuera de corriente fija (se oculto o cerro la pagina)" in b, "la bitacora dice por que salio")

        print("== errores y vuelta a LAZO")
        st, h, _ = pedir("DELETE", "/api/state")
        check(st == 405 and h.get("Allow") == "GET", f"DELETE /api/state -> {st} Allow: {h.get('Allow')}")
        check(pedir("GET", "/api/nada")[0] == 404, "ruta inexistente -> 404")
        st, _, j = pedir_json("POST", "/api/power", {"on": False})
        check(st == 200 and j["modo"] == "LAZO" and j["k1"] is False, "POST /api/power off -> LAZO")
    finally:
        proc.send_signal(signal.SIGINT if os.name != "nt" else signal.CTRL_C_EVENT)
        try:
            salida, _ = proc.communicate(timeout=8)
            check(proc.returncode == 0, f"Ctrl+C: el servidor termina limpio (codigo {proc.returncode})")
        except subprocess.TimeoutExpired:
            proc.kill()
            salida, _ = proc.communicate()
            check(False, "Ctrl+C: el servidor no termino en 8 s")
        texto = salida.decode("utf-8", "replace")
        check("[web] pagina y API en http://localhost:" in texto, "anuncia la direccion para el navegador")

    print(f"RESULTADO prueba_web.py: {ok} verificaciones OK, {fallas} fallas")
    return 0 if fallas == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
