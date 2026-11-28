// prueba_demo.mjs — Prueba de la demo en WebAssembly (S7) con Node, como la usa la página:
// escenarios, la API (las mismas rutas que el ESP32), una escritura con candados y, por la
// fibra de Emscripten, la prueba de lazo y el ajuste 4-20 mA. Mide además cuántas veces
// más rápido que el tiempo real corre cada escenario.
//   node sim/wasm/prueba_demo.mjs sim/build/demo
import { createRequire } from "node:module";
import path from "node:path";

const dir = path.resolve(process.argv[2] || "sim/build/demo");
const require = createRequire(import.meta.url);
const HartDemo = require(path.join(dir, "hart_demo.js"));

let ok = 0, fallas = 0;
function check(c, texto) {
  if (c) { ok++; console.log(`   ok    ${texto}`); } else { fallas++; console.log(`   FALLA ${texto}`); }
}

const M = await HartDemo();
const api = (metodo, objetivo, cuerpo = "") => {
  const st = M.ccall("demo_api", "number", ["string", "string", "string"], [metodo, objetivo, cuerpo]);
  const p = M.ccall("demo_api_cuerpo", "number", [], []);
  const n = M.ccall("demo_api_largo", "number", [], []);
  const texto = new TextDecoder().decode(M.HEAPU8.slice(p, p + n));
  const tipo = M.ccall("demo_api_tipo", "string", [], []);
  let j = null;
  try { j = JSON.parse(texto); } catch (e) {}
  return { st, texto, tipo, j, archivo: M.ccall("demo_api_archivo", "string", [], []) };
};
const avanzar = (ms) => { for (let t = 0; t < ms; t += 50) M.ccall("demo_avanzar", null, ["number"], [50]); };
const cli = (linea) => M.ccall("demo_cli", "string", ["string"], [linea]);

console.log("== escenarios");
const lista = JSON.parse(M.ccall("demo_escenarios", "string", [], []));
const nombres = lista.map((e) => e.nombre);
check(nombres.includes("banco_hart7") && nombres.includes("lazo_vivo") && nombres.includes("multidrop"),
  `${lista.length} escenarios: ${nombres.join(", ")}`);
check(lista.find((e) => e.nombre === "banco_analogico")?.analogico === true &&
  lista.find((e) => e.nombre === "banco_hart7")?.analogico === false, "los analogicos vienen marcados");
check(M.ccall("demo_iniciar", "number", ["string"], ["no_existe"]) === 0, "un escenario que no existe -> 0 (sin_nada)");
check(M.ccall("demo_iniciar", "number", ["string"], ["banco_hart7"]) === 1, "banco_hart7 arranca");

console.log("== la API: las mismas rutas que el ESP32");
let r = api("GET", "/api/state");
check(r.st === 200 && r.j && r.j.lazo && r.j.lazo.modo === "LAZO", "GET /api/state -> LAZO");
r = api("POST", "/api/power", '{"on":true}');
check(r.st === 200 && r.j.aceptado, "POST /api/power on -> ALIMENTAR");
avanzar(600);
r = api("POST", "/api/scan", "{}");
check(r.st === 202, `POST /api/scan -> ${r.st}`);
avanzar(3000);
r = api("GET", "/api/scan");
check(r.j && r.j.hart.equipos.length === 1 && r.j.hart.equipos[0].tag === "PT-101", "encuentra PT-101");
api("GET", "/api/device?addr=0");
avanzar(6000);
r = api("GET", "/api/device?addr=0");
check(r.j && r.j.info && r.j.rango.urv === 1000, "datos del equipo completos");
r = api("GET", "/api/export?fmt=csv");
check(r.st === 200 && r.archivo === "inventario_hart.csv" && r.texto.includes('"PT-101"'), "exportar CSV (descarga)");
check(api("GET", "/api/nada").st === 404, "ruta inexistente -> 404");

console.log("== escritura con candados (WriteSession)");
r = api("POST", "/api/write/prepare", '{"dir":0,"campo":"tag","valor":"PT-102"}');
check(r.st === 409 && r.j.codigo === "SWITCH_OFF", "DIP ESCRITURA en OFF -> 409 SWITCH_OFF");
check(/ESCRITURA en ON/.test(cli("sim dip escritura on")), "el panel mueve el DIP (sim dip escritura on)");
avanzar(200);
r = api("POST", "/api/write/prepare", '{"dir":0,"campo":"tag","valor":"PT-102"}');
const tok = r.j && r.j.pendiente ? r.j.pendiente.token : 0;
check(r.st === 200 && tok > 0, "preparada (token)");
check(api("POST", "/api/write/commit", `{"token":${tok}}`).st === 202, "confirmada -> 202");
avanzar(2000);
r = api("GET", "/api/write");
check(r.j && r.j.resultado && r.j.resultado.ok && r.j.resultado.releido === "TAG 'PT-102'", "escrita y releida");

console.log("== la fibra (ASYNCIFY): prueba de lazo y ajuste 4-20 mA");
r = api("POST", "/api/write/prepare", '{"dir":0,"campo":"prueba_lazo","valor":"4 20 espera 1"}');
let t = r.j && r.j.pendiente ? r.j.pendiente.token : 0;
api("POST", "/api/write/commit", `{"token":${t}}`);
for (let i = 0; i < 200 && api("GET", "/api/write").j.estado === "operando"; i++) avanzar(100);
r = api("GET", "/api/write");
check(r.j.resultado.campo === "prueba_lazo" && r.j.resultado.ok && /Salio de corriente fija/.test(r.j.resultado.texto),
  `prueba de lazo: ${r.j.resultado.texto}`);
r = api("POST", "/api/write/prepare", '{"dir":0,"campo":"ajuste_ma"}');
t = r.j && r.j.pendiente ? r.j.pendiente.token : 0;
api("POST", "/api/write/commit", `{"token":${t}}`);
for (let i = 0; i < 600 && api("GET", "/api/write").j.estado === "operando"; i++) avanzar(100);
r = api("GET", "/api/write");
check(r.j.resultado.campo === "ajuste_ma" && r.j.resultado.ajuste && r.j.resultado.ajuste.ok &&
  r.j.resultado.salio_de_corriente_fija, `ajuste 4-20 mA: ${r.j.resultado.texto}`);
check(!/FIJA/.test(cli("sim equipos")), "el transmisor quedo fuera de corriente fija");

console.log("== velocidad (veces el tiempo real; < 1 = la demo se atrasa)");
for (const esc of ["banco_hart7", "lazo_vivo", "banco_analogico"]) {
  M.ccall("demo_iniciar", "number", ["string"], [esc]);
  api("POST", "/api/power", '{"on":true}');
  const t0 = performance.now();
  avanzar(10000);
  const x = 10000 / (performance.now() - t0);
  console.log(`   ${esc}: ${x.toFixed(1)} x tiempo real`);
  if (esc === "banco_hart7") check(x > 5, `banco_hart7 corre de sobra en tiempo real (${x.toFixed(1)} x)`);
}

console.log(`RESULTADO prueba_demo.mjs: ${ok} verificaciones OK, ${fallas} fallas`);
process.exit(fallas ? 1 : 0);
