// prueba_navegador.mjs — La demo (S7) YA COMPILADA en un navegador de verdad, del tamaño de un
// iPhone: WebKit (el motor de Safari) y Chromium. La sirve como GitHub Pages, bajo
// /HART-prueba-/, y verifica que la página del ESP32 funcione entera sin red:
//   - el panel de la demo y los escenarios; cambiar de escenario;
//   - alimentar, buscar y leer el equipo (fetch -> demo_api);
//   - escribir el TAG con los candados (DIP desde el panel) y releerlo;
//   - exportar el CSV (la página hace clic en un enlace, no usa fetch) y su contenido;
//   - corriente fija y su salida al ocultar la página (sendBeacon);
//   - la prueba de lazo en la fibra de Emscripten (ASYNCIFY) dentro del navegador;
//   - ninguna petición a /api/ sale a la red; sin errores; sin desbordes a lo ancho.
//   node sim/wasm/prueba_navegador.mjs sim/build/demo [carpeta_capturas] [webkit,chromium]
import { createRequire } from "node:module";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";

const require = createRequire(import.meta.url);
const pw = require("playwright");
const dir = path.resolve(process.argv[2] || "sim/build/demo");
const capturas = process.argv[3] ? path.resolve(process.argv[3]) : null;
const motores = (process.argv[4] || "webkit,chromium").split(",");
const BASE = "/HART-prueba-/";
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

let ok = 0, fallas = 0;
function check(c, texto) {
  if (c) { ok++; console.log(`   ok    ${texto}`); } else { fallas++; console.log(`   FALLA ${texto}`); }
}

// --- servidor estático como GitHub Pages (application/wasm incluido)
const TIPOS = { ".html": "text/html; charset=utf-8", ".js": "text/javascript", ".wasm": "application/wasm" };
const fugas = [];
const servidor = http.createServer((rq, rs) => {
  const u = new URL(rq.url, "http://x");
  if (u.pathname.startsWith("/api/")) fugas.push(`${rq.method} ${u.pathname}`);
  let f = u.pathname.startsWith(BASE) ? u.pathname.slice(BASE.length) : null;
  if (f === "") f = "index.html";
  const ruta = f !== null ? path.join(dir, f) : null;
  if (!ruta || !ruta.startsWith(dir) || !fs.existsSync(ruta) || fs.statSync(ruta).isDirectory()) {
    rs.writeHead(404, { "Content-Type": "text/plain" });
    rs.end("404");
    return;
  }
  rs.writeHead(200, { "Content-Type": TIPOS[path.extname(ruta)] || "application/octet-stream" });
  fs.createReadStream(ruta).pipe(rs);
});
await new Promise((r) => servidor.listen(0, "127.0.0.1", r));
const URL0 = `http://127.0.0.1:${servidor.address().port}${BASE}`;

async function probar(nombre) {
  console.log(`== ${nombre} (iPhone 13)`);
  const b = await pw[nombre].launch();
  const disp = { ...pw.devices["iPhone 13"] };
  if (nombre !== "webkit") delete disp.defaultBrowserType;
  const ctx = await b.newContext({ ...disp, acceptDownloads: true });
  const page = await ctx.newPage();
  const errores = [];
  page.on("pageerror", (e) => errores.push(String(e)));
  page.on("console", (m) => {
    if (m.type() === "error" && !/Failed to load resource|favicon/.test(m.text())) errores.push(m.text());
  });
  page.on("dialog", (d) => d.accept());
  const foto = async (n) => { if (capturas) await page.screenshot({ path: path.join(capturas, `s7_${nombre}_${n}.png`) }); };
  const estado = () => page.evaluate(async () => (await (await fetch("/api/state")).json()));
  // un botón ESCRIBIR de la página: espera el diálogo de confirmación y confirma
  const escribir = async (boton, msgId) => {
    await page.click(boton);
    await page.waitForFunction((id) => !document.getElementById("ov").hidden ||
      /error/.test(document.getElementById(id).className), msgId, { timeout: 10000 });
    if (await page.$eval("#ov", (e) => e.hidden)) return "no se preparó: " + (await page.textContent("#" + msgId));
    await page.click("#ov-ok");
    return "";
  };

  await page.goto(URL0 + "?escenario=banco_hart7");
  await page.waitForFunction(() => document.querySelectorAll("#dm-sel option").length > 0, null, { timeout: 30000 });
  const opciones = await page.$$eval("#dm-sel option", (o) => o.length);
  check(opciones === 13, `el panel de la demo con ${opciones} escenarios`);
  check(/banco_hart7/.test(await page.textContent("#dm-sum")), "arranca con el escenario de la dirección (?escenario=)");
  await foto("1_inicio");

  // alimentar, buscar y leer el equipo con los botones de la página
  await page.click("#b-alim");
  await sleep(1500);
  await page.click("#b-scan");
  await page.waitForSelector("#lista button", { timeout: 20000 });
  for (let i = 0; i < 60; i++) {   // identificado (cmd 0 + cmd 15) y con el rango leído
    const d = await page.evaluate(async () => (await (await fetch("/api/device?addr=0")).json()));
    if (d.info && d.rango) break;
    await sleep(500);
  }
  await page.waitForFunction(() => /\d/.test(document.getElementById("e-pv").textContent), null, { timeout: 20000 });
  check(true, `alimentar + buscar: equipo en la lista, PV ${(await page.textContent("#e-pv")).trim()}`);
  await foto("2_equipo");

  // escritura del TAG con los candados: primero el DIP desde el panel
  await page.evaluate(() => { document.querySelector(".demo details").open = true; });
  await page.click("#dm-dip-on");
  check(/ESCRITURA en ON/.test(await page.textContent("#dm-out")), "el panel pone el DIP ESCRITURA en ON");
  // la placa lo toma tras el antirrebote (WriteSwitch, 50 ms sostenidos): como una persona, se
  // espera a que la página lo vea en /api/state antes de escribir
  let dip = false;
  for (let i = 0; i < 30 && !dip; i++) {
    dip = (await estado()).escritura.dip === true;
    if (!dip) await sleep(100);
  }
  check(dip, "la placa ve el DIP en ON (después del antirrebote)");
  await page.evaluate(() => { document.getElementById("wr").open = true; });
  // la página llena el formulario una vez, con los datos del equipo: hasta entonces dice
  // "Leyendo los datos del equipo…"; como una persona, se escribe cuando dice "Listo"
  await page.waitForFunction(() => /Listo para escribir/.test(document.getElementById("wr-lock").textContent), null,
    { timeout: 20000 });
  await page.fill("#w-tag", "PT-777");
  const noTag = await escribir('button[data-wr="tag"]', "wr-msg");
  check(!noTag, `TAG preparado (WriteSession) ${noTag}`);
  await page.waitForFunction(() => /coincide|NO se escribio/.test(document.getElementById("wr-msg").textContent), null,
    { timeout: 20000 });
  const msg = (await page.textContent("#wr-msg")).trim();
  check(/Releido: TAG 'PT-777' \(coincide\)/.test(msg), `TAG escrito y releído: ${msg.slice(0, 90)}`);

  // exportar CSV: la página hace clic en <a href="/api/export?fmt=csv" download>
  const [dl] = await Promise.all([page.waitForEvent("download", { timeout: 30000 }), page.click("#b-csv")]);
  const csv = fs.readFileSync(await dl.path(), "utf8");
  check(dl.suggestedFilename() === "inventario_hart.csv" && /"PT-777"/.test(csv),
    `exportar CSV: ${dl.suggestedFilename()} con el TAG nuevo (${csv.length} bytes)`);

  // corriente fija y su salida al ocultar la página (navigator.sendBeacon)
  await page.evaluate(() => { document.getElementById("sal").open = true; });
  await page.fill("#s-ma", "12");
  const noFija = await escribir('button[data-wr="corriente"]', "s-msg");
  check(!noFija, `corriente fija preparada ${noFija}`);
  await page.waitForSelector("#fija:not([hidden])", { timeout: 20000 });
  check(true, `corriente fija: ${(await page.textContent("#fija-t")).trim().slice(0, 70)}`);
  await foto("3_fija");
  await page.evaluate(() => {
    Object.defineProperty(document, "visibilityState", { get: () => "hidden", configurable: true });
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await sleep(2500);
  check((await estado()).escritura.fija === null, "al ocultar la página sale de corriente fija (sendBeacon)");
  await page.evaluate(() => {
    Object.defineProperty(document, "visibilityState", { get: () => "visible", configurable: true });
    document.dispatchEvent(new Event("visibilitychange"));
  });

  // la prueba de lazo corre en la fibra (ASYNCIFY) dentro del navegador
  const lazo = await page.evaluate(async () => {
    const post = async (r, c) => (await fetch(r, { method: "POST", body: JSON.stringify(c) })).json();
    const p = await post("/api/write/prepare", { dir: 0, campo: "prueba_lazo", valor: "4 20 espera 1" });
    if (!p.pendiente) return "sin token: " + JSON.stringify(p).slice(0, 120);
    await post("/api/write/commit", { token: p.pendiente.token });
    for (let i = 0; i < 120; i++) {
      await new Promise((r) => setTimeout(r, 250));
      const w = await (await fetch("/api/write")).json();
      if (w.estado !== "operando" && w.resultado && w.resultado.campo === "prueba_lazo") return w.resultado.texto;
    }
    return "no terminó";
  });
  check(/Salio de corriente fija/.test(lazo), `prueba de lazo en la fibra: ${lazo.slice(0, 90)}`);

  const desborde = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
  check(desborde <= 0, `sin desborde a lo ancho (${desborde} px)`);

  // cambiar de escenario desde el panel (recarga con ?escenario=)
  await Promise.all([page.waitForURL(/escenario=lazo_vivo/, { timeout: 15000 }), page.selectOption("#dm-sel", "lazo_vivo")]);
  await page.waitForFunction(() => /lazo_vivo/.test(document.getElementById("dm-sum").textContent), null, { timeout: 30000 });
  await sleep(1500);
  check((await estado()).lazo.modo === "LAZO", "el panel cambia de escenario (lazo_vivo)");
  await foto("4_lazo_vivo");

  check(errores.length === 0, `sin errores en la página${errores.length ? ": " + errores.slice(0, 3).join(" | ") : ""}`);
  await b.close();
}

try {
  if (capturas) fs.mkdirSync(capturas, { recursive: true });
  for (const m of motores) await probar(m);
  check(fugas.length === 0, `ninguna petición a /api/ salió a la red${fugas.length ? ": " + fugas.join(", ") : ""}`);
} catch (e) {
  fallas++;
  console.log(`   FALLA ${e && e.stack ? e.stack.split("\n").slice(0, 4).join(" / ") : e}`);
} finally {
  servidor.close();
}
console.log(`RESULTADO prueba_navegador.mjs: ${ok} verificaciones OK, ${fallas} fallas`);
process.exit(fallas ? 1 : 0);
