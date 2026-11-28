// capturas_web.js — Capturas de la página (S3) con Chromium sin pantalla, en tamaño de teléfono.
//
//   cd sim && ./placa_virtual --escenario banco_hart7 --web 18080 &
//   node tools/capturas_web.js http://127.0.0.1:18080 docs/img banco
//   cd sim && ./placa_virtual --escenario lazo_vivo --web 18081 &
//   node tools/capturas_web.js http://127.0.0.1:18081 docs/img lazo
//   cd sim && ./placa_virtual --escenario banco_analogico --web 18082 &
//   node tools/capturas_web.js http://127.0.0.1:18082 docs/img ajustes
//   cd sim && (echo "sim dip escritura on"; sleep 300) | ./placa_virtual --escenario banco_hart7 --web 18083 &
//   node tools/capturas_web.js http://127.0.0.1:18083 docs/img escritura
//   cd sim && (echo "sim dip escritura on"; sleep 300) | ./placa_virtual --escenario banco_hart7 --web 18084 &
//   node tools/capturas_web.js http://127.0.0.1:18084 docs/img salida
//   cd sim && (echo "sim dip escritura on"; sleep 300) | ./placa_virtual --escenario lazo_vivo --web 18085 &
//   node tools/capturas_web.js http://127.0.0.1:18085 docs/img multimetro
//
// Requiere Playwright (npm i playwright; o el que ya traiga el entorno). No corre en el CI:
// las capturas se guardan en docs/img/ y se muestran en el PR.
const { chromium, devices } = require("playwright");

const base = process.argv[2] || "http://127.0.0.1:18080";
const dir = process.argv[3] || ".";
const sleep = ms => new Promise(r => setTimeout(r, ms));

(async () => {
  const modo = process.argv[4] || "banco";
  const browser = await chromium.launch();
  const ctx = await browser.newContext({ ...devices["iPhone 13"], acceptDownloads: true });
  const page = await ctx.newPage();
  const errores = [];
  page.on("pageerror", e => errores.push(String(e)));
  // los 4xx que la prueba provoca a propósito (409 al alimentar un lazo vivo, 400 de un ajuste
  // fuera de rango) el navegador los anota como "Failed to load resource": no son errores de la página
  page.on("console", m => { if (m.type() === "error" && !/Failed to load resource/.test(m.text())) errores.push(m.text()); });
  page.on("dialog", d => d.accept());           // confirma "¿Alimentar el lazo...?"
  await page.goto(base);
  await sleep(1500);
  const out = { modo, errores };

  if (modo === "banco") {
    // banco_hart7: inicio, ALIMENTAR, escanear, equipo en vivo, exportar CSV
    await page.screenshot({ path: `${dir}/s3_1_inicio.png` });
    await page.click("#b-alim");
    await sleep(1500);
    await page.click("#b-scan");
    await page.waitForSelector("#lista button", { timeout: 20000 });
    await sleep(15000);                          // info + varios segundos en vivo (gráfica)
    await page.evaluate(() => document.getElementById("eq").scrollIntoView());
    await page.screenshot({ path: `${dir}/s3_2_equipo.png` });
    await page.evaluate(() => window.scrollTo(0, 0));
    await page.screenshot({ path: `${dir}/s3_3_completa.png`, fullPage: true });
    const [dl] = await Promise.all([page.waitForEvent("download", { timeout: 60000 }), page.click("#b-csv")]);
    await dl.saveAs(`${dir}/inventario_hart.csv`);
    out.descarga = dl.suggestedFilename();
    out.pv = await page.textContent("#e-pv");
    out.vivo = await page.textContent("#e-live");
  } else if (modo === "ajustes") {
    // banco_analogico (S4): equipo en vivo, nivel medido, calibración esperando el punto 2,
    // y un ajuste fuera de rango rechazado con el porqué
    await page.click("#b-alim");
    await sleep(1500);
    await page.click("#b-scan");
    await page.waitForSelector("#lista button", { timeout: 20000 });
    await sleep(6000);
    await page.evaluate(() => { document.getElementById("aj").open = true; });
    await sleep(1500);
    await page.click("#b-nivel");
    await sleep(3500);
    out.nivel = await page.textContent("#nivel");
    await page.fill("#cal-r1", "12.000");
    await page.fill("#cal-r2", "20.000");
    await page.click("#b-cal");
    await sleep(2500);
    out.cal = await page.textContent("#cal-msg");
    await page.evaluate(() => document.querySelector(".aj h3").scrollIntoView());
    await page.screenshot({ path: `${dir}/s4_1_calibracion.png` });
    await page.click("#b-cal-x");
    await page.fill("#s-tx_amp", "99");
    await page.click("#b-set-modem");
    await sleep(800);
    out.error = await page.textContent("#set-msg");
    await page.evaluate(() => document.getElementById("s-cd_off").scrollIntoView({ block: "start" }));
    await page.screenshot({ path: `${dir}/s4_2_ajustes.png` });
    await page.fill("#s-tx_amp", "46");
  } else if (modo === "escritura") {
    // banco_hart7 con el DIP ESCRITURA en ON (S5a): candados, confirmación con antes ->
    // después y cuenta regresiva, y el resultado releído
    await page.click("#b-alim");
    await sleep(1500);
    await page.click("#b-scan");
    await page.waitForSelector("#lista button", { timeout: 20000 });
    await sleep(6000);
    await page.evaluate(() => { document.getElementById("wr").open = true; });
    await sleep(1000);
    out.candado = await page.textContent("#wr-lock");
    await page.evaluate(() => { document.getElementById("wr").scrollIntoView(); window.scrollBy(0, -70); });
    await page.screenshot({ path: `${dir}/s5_1_escritura.png` });
    await page.fill("#w-lrv", "0");
    await page.fill("#w-urv", "600");
    await page.click('button[data-wr="rango"]');
    await page.waitForSelector("#ov:not([hidden])", { timeout: 5000 });
    await sleep(1200);
    out.antes = await page.textContent("#ov-a");
    out.despues = await page.textContent("#ov-d");
    await page.screenshot({ path: `${dir}/s5_2_confirmar.png` });
    await page.click("#ov-ok");
    await page.waitForFunction(() => /coincide|NO se escribio|AVISO/.test(document.getElementById("wr-msg").textContent),
                               null, { timeout: 20000 });
    out.resultado = await page.textContent("#wr-msg");
    await page.evaluate(() => document.getElementById("wr-msg").scrollIntoView({ block: "center" }));
    await sleep(500);
    await page.screenshot({ path: `${dir}/s5_3_resultado.png` });
  } else if (modo === "salida") {
    // banco_hart7 con el DIP en ON (S5b): prueba de lazo con la placa y corriente fija con la
    // barra de abajo para salir
    await page.click("#b-alim");
    await sleep(1500);
    await page.click("#b-scan");
    await page.waitForSelector("#lista button", { timeout: 20000 });
    await sleep(6000);
    await page.evaluate(() => { document.getElementById("sal").open = true; });
    await sleep(800);
    await page.fill("#s-esp", "3");
    await page.click('button[data-wr="prueba_lazo"]');
    await page.waitForSelector("#ov:not([hidden])", { timeout: 5000 });
    await page.click("#ov-ok");
    await page.waitForSelector("#op:not([hidden])", { timeout: 10000 });
    await sleep(1500);
    await page.evaluate(() => { document.getElementById("op").scrollIntoView({ block: "center" }); });
    await page.screenshot({ path: `${dir}/s5b_1_prueba_en_curso.png` });
    await page.waitForFunction(() => document.querySelector("#op-res table"), null, { timeout: 60000 });
    out.prueba = await page.textContent("#s-msg");
    await page.evaluate(() => { document.getElementById("op-res").scrollIntoView({ block: "center" }); });
    await sleep(500);
    await page.screenshot({ path: `${dir}/s5b_2_prueba_resultado.png` });
    await page.fill("#s-ma", "12");
    await page.click('button[data-wr="corriente"]');
    await page.waitForSelector("#ov:not([hidden])", { timeout: 5000 });
    await page.click("#ov-ok");
    await page.waitForSelector("#fija:not([hidden])", { timeout: 10000 });
    await sleep(2500);
    out.fija = await page.textContent("#fija-t");
    await page.evaluate(() => window.scrollTo(0, 0));
    await sleep(300);
    await page.screenshot({ path: `${dir}/s5b_3_corriente_fija.png` });
    await page.click("#b-fija-x");
    await page.waitForSelector("#fija", { state: "hidden", timeout: 10000 });
    out.salio = true;
  } else if (modo === "multimetro") {
    // lazo_vivo con el DIP en ON (S5b): ajuste 4-20 mA en un lazo del DCS, con bypass y el
    // multímetro del técnico (la placa pide cada lectura)
    await page.click("#b-scan");
    await page.waitForSelector("#lista button", { timeout: 20000 });
    await sleep(6000);
    await page.evaluate(() => { document.getElementById("sal").open = true; });
    await page.check("#wr-bp");
    await sleep(800);
    out.medicion = await page.textContent("#s-medt");
    await page.click('button[data-wr="ajuste_ma"]');
    await page.waitForSelector("#ov:not([hidden])", { timeout: 5000 });
    out.confirmar = await page.textContent("#ov-r");
    await page.click("#ov-ok");
    await page.waitForSelector("#op-in:not([hidden])", { timeout: 15000 });
    await page.fill("#op-ma", "4.007");
    await page.evaluate(() => { document.getElementById("op").scrollIntoView({ block: "center" }); });
    await sleep(500);
    await page.screenshot({ path: `${dir}/s5b_4_multimetro.png` });
    await page.click("#b-op-x");
    await page.waitForFunction(() => /Salio de corriente fija/.test(document.getElementById("s-msg").textContent),
                               null, { timeout: 20000 });
    out.interrumpido = await page.textContent("#s-msg");
  } else {
    // lazo_vivo: ALIMENTAR se niega (enclavamiento) y la escucha muestra al DCS
    await page.click("#b-alim");
    await sleep(1200);
    out.evento = await page.textContent("#ev");
    out.k1 = await page.textContent("#k1");
    await page.screenshot({ path: `${dir}/s3_5_lazo_vivo.png` });
    await page.click("#b-sniff");
    await page.click("#b-sn-on");
    await sleep(4000);
    await page.evaluate(() => document.getElementById("sn").scrollIntoView());
    await page.screenshot({ path: `${dir}/s3_4_escucha.png` });
    await page.click("#b-sn-on");
  }
  // en un teléfono nada debe salirse por la derecha (el navegador achica la página y los
  // diálogos fijos quedan cortados)
  out.desborde_px = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
  if (out.desborde_px > 0) errores.push(`la pagina se sale ${out.desborde_px} px por la derecha`);
  console.log(JSON.stringify(out));
  if (errores.length) process.exitCode = 1;
  await browser.close();
})().catch(e => { console.error(e); process.exit(1); });
