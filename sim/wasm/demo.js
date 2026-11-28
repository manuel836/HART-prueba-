// demo.js — La demo en el navegador (S7). tools/gen_demo.py lo pone en el <head> de la MISMA
// página que sirve el ESP32 (web/index.html, sin cambios) junto con hart_demo.js (la placa
// virtual en WebAssembly). Hace tres cosas:
//   1. fetch() y navigator.sendBeacon() de /api/... van a app::Api de la placa virtual
//      (demo_api) en vez de a la red: la página cree que habla con el ESP32;
//   2. el reloj virtual avanza con el tiempo real (demo_avanzar);
//   3. un panel para elegir el escenario y mover "lo físico": DIP ESCRITURA, la PV del
//      transmisor y una consola con los mismos comandos que el monitor serie.
(function () {
  "use strict";
  const params = new URLSearchParams(location.search);
  let guardado = null;
  try { guardado = localStorage.getItem("hart_demo_escenario"); } catch (e) {}
  let escenario = params.get("escenario") || guardado || "banco_hart7";
  let M = null;

  const ready = HartDemo().then((m) => {
    M = m;
    if (!M.ccall("demo_iniciar", "number", ["string"], [escenario])) escenario = "sin_nada";
    let ultimo = performance.now();
    setInterval(() => {
      const t = performance.now();
      let dt = t - ultimo;
      ultimo = t;
      if (dt > 250) dt = 250;     // pestaña en segundo plano: no se pone al día de golpe
      M.ccall("demo_avanzar", null, ["number"], [Math.round(dt)]);
    }, 40);
    return m;
  });

  function llamar(metodo, objetivo, cuerpo) {
    const st = M.ccall("demo_api", "number", ["string", "string", "string"], [metodo, objetivo, cuerpo || ""]);
    const tipo = M.ccall("demo_api_tipo", "string", [], []);
    const archivo = M.ccall("demo_api_archivo", "string", [], []);
    const p = M.ccall("demo_api_cuerpo", "number", [], []);
    const n = M.ccall("demo_api_largo", "number", [], []);
    return { st, tipo, archivo, bytes: M.HEAPU8.slice(p, p + n) };
  }

  // /api/... de la página (rutas absolutas, también bajo https://usuario.github.io/repo/)
  function rutaApi(url) {
    try {
      const u = new URL(url, location.href);
      return u.pathname.indexOf("/api/") === 0 ? u.pathname + u.search : null;
    } catch (e) {
      return null;
    }
  }

  const fetchReal = window.fetch ? window.fetch.bind(window) : null;
  window.fetch = async function (entrada, opciones) {
    const url = typeof entrada === "string" ? entrada : entrada && entrada.url;
    const objetivo = rutaApi(url);
    if (!objetivo) return fetchReal(entrada, opciones);
    await ready;
    const metodo = ((opciones && opciones.method) || "GET").toUpperCase();
    let cuerpo = (opciones && opciones.body) || "";
    if (typeof cuerpo !== "string") cuerpo = String(cuerpo);
    const r = llamar(metodo, objetivo, cuerpo);
    const cab = { "Content-Type": r.tipo || "application/json; charset=utf-8" };
    if (r.archivo) cab["Content-Disposition"] = 'attachment; filename="' + r.archivo + '"';
    const sinCuerpo = metodo === "HEAD" || r.st === 204 || r.st === 304;
    return new Response(sinCuerpo ? null : r.bytes, { status: r.st, headers: cab });
  };
  // La salida de corriente fija al cerrar u ocultar la página (CLAUDE.md §2.3)
  try {
    Object.defineProperty(navigator, "sendBeacon", {
      configurable: true,
      value: function (url, datos) {
        const objetivo = rutaApi(url);
        if (!objetivo || !M) return false;
        llamar("POST", objetivo, typeof datos === "string" ? datos : "");
        return true;
      },
    });
  } catch (e) {}

  // Exportar el inventario (JSON/CSV) no usa fetch(): la página hace clic en un
  // <a href="/api/export?..." download>, que en GitHub Pages iría a la red (404). Aquí se arma
  // el archivo con la API de la placa virtual y se descarga desde la memoria (Blob).
  document.addEventListener("click", (ev) => {
    const a = ev.target && ev.target.closest ? ev.target.closest("a[href]") : null;
    const objetivo = a ? rutaApi(a.getAttribute("href")) : null;
    if (!objetivo) return;
    ev.preventDefault();
    const descargar = () => {
      const r = llamar("GET", objetivo, "");
      if (r.st !== 200) return;
      const url = URL.createObjectURL(new Blob([r.bytes], { type: r.tipo || "application/octet-stream" }));
      const b = document.createElement("a");
      b.href = url;
      b.download = a.getAttribute("download") || r.archivo || "descarga";
      document.body.appendChild(b);
      b.click();
      b.remove();
      setTimeout(() => URL.revokeObjectURL(url), 60000);
    };
    if (M) descargar();
    else ready.then(descargar);
  }, true);

  function cli(linea) {
    return M ? M.ccall("demo_cli", "string", ["string"], [linea]) : "";
  }

  // ------------------------------------------------------------------ el panel
  const CSS = `
.demo{max-width:560px;margin:8px auto 0;padding:0 16px}
.demo details{background:#1b1430;border:2px solid #8a6cff;border-radius:var(--r);padding:8px 12px}
.demo summary{font-weight:800;color:#c9b8ff;cursor:pointer}
.demo .fila{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-top:8px}
.demo select,.demo input{font:inherit;font-size:16px;background:var(--bg);color:var(--txt);border:1px solid var(--line);
  border-radius:10px;padding:8px;min-width:0}
.demo select{flex:1}
.demo button{font:inherit;font-size:16px;font-weight:700;background:#2a2147;color:var(--txt);border:1px solid #8a6cff;
  border-radius:10px;padding:8px 12px;min-height:44px}
.demo pre{white-space:pre-wrap;word-break:break-word;font-size:13px;max-height:220px;overflow:auto;background:var(--bg);
  border:1px solid var(--line);border-radius:10px;padding:8px;margin:8px 0 0}
.demo .nota{font-size:14px;color:var(--mut);margin-top:6px}`;

  function panel() {
    const st = document.createElement("style");
    st.textContent = CSS;
    document.head.appendChild(st);
    const d = document.createElement("div");
    d.className = "demo";
    d.innerHTML = `<details>
  <summary id="dm-sum">DEMO en el navegador</summary>
  <div class="nota">Todo es simulado: la misma aplicación y la misma página que el ESP32, con transmisores HART
    simulados. Nada sale de este teléfono.</div>
  <div class="fila"><select id="dm-sel" aria-label="Escenario"></select></div>
  <div id="dm-desc" class="nota"></div>
  <div class="fila"><span>DIP ESCRITURA</span><button id="dm-dip-on" type="button">ON</button>
    <button id="dm-dip-off" type="button">OFF</button></div>
  <div class="fila"><span>PV del equipo 1</span><input id="dm-pv" inputmode="decimal" value="650" style="width:96px">
    <button id="dm-pv-ok" type="button">PONER</button></div>
  <div class="fila"><input id="dm-cmd" placeholder="comando (help, sim help, wr, ...)" autocomplete="off"
    autocapitalize="off" style="flex:1"><button id="dm-run" type="button">EJECUTAR</button></div>
  <pre id="dm-out" hidden></pre>
</details>`;
    const esc = document.getElementById("esc");
    if (esc && esc.parentNode) esc.parentNode.insertBefore(d, esc.nextSibling);
    else document.body.insertBefore(d, document.body.firstChild);
    const $ = (id) => document.getElementById(id);
    $("dm-sum").textContent = "DEMO en el navegador · placa virtual: " + escenario;
    const salida = (t) => { const o = $("dm-out"); o.hidden = false; o.textContent = (t || "(sin salida)").trim(); };
    const correr = (linea) => { salida(cli(linea)); };
    $("dm-dip-on").onclick = () => correr("sim dip escritura on");
    $("dm-dip-off").onclick = () => correr("sim dip escritura off");
    $("dm-pv-ok").onclick = () => correr("sim pv 1 " + $("dm-pv").value.replace(",", "."));
    $("dm-run").onclick = () => { const v = $("dm-cmd").value.trim(); if (v) correr(v); };
    $("dm-cmd").addEventListener("keydown", (e) => { if (e.key === "Enter") $("dm-run").click(); });
    ready.then(() => {
      let lista = [];
      try { lista = JSON.parse(M.ccall("demo_escenarios", "string", [], [])); } catch (e) {}
      const sel = $("dm-sel");
      for (const e of lista) {
        const o = document.createElement("option");
        o.value = e.nombre;
        o.textContent = e.nombre + (e.analogico ? " (canal analógico: pesado en el teléfono)" : "");
        if (e.nombre === escenario) o.selected = true;
        sel.appendChild(o);
      }
      const desc = () => { const e = lista.find((x) => x.nombre === sel.value); $("dm-desc").textContent = e ? e.descripcion : ""; };
      desc();
      sel.onchange = () => {
        try { localStorage.setItem("hart_demo_escenario", sel.value); } catch (e) {}
        location.search = "?escenario=" + encodeURIComponent(sel.value);   // empieza de cero
      };
    });
  }
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", panel);
  else panel();
})();
