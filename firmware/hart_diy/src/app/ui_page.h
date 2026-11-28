// ui_page.h — GENERADO por tools/gen_ui_page.py desde web/index.html. NO EDITAR A MANO:
// edita web/index.html y corre:  python3 tools/gen_ui_page.py
// 60801 bytes (limite 80 KB), sha256 197fe86e99c2acda
#pragma once
static const char UI_PAGE_HTML[] = R"HARTUI(<!doctype html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="theme-color" content="#0b0e12">
<meta name="color-scheme" content="dark">
<title>HART DIY</title>
<!-- Comunicador HART DIY v2 — página única (S3). La sirve el ESP32 (src/app/ui_page.h) y la
     placa virtual (placa_virtual --web). Sin CDNs ni archivos externos. Edita este archivo y
     regenera la cabecera con: python3 tools/gen_ui_page.py -->
<style>
:root{
  --bg:#0b0e12; --card:#151a21; --line:#2a323d; --txt:#f2f5f8; --mut:#9aa7b4;
  --acc:#4da3ff; --ok:#2ecc71; --warn:#ffb020; --err:#ff5c5c; --is:#ffd400;
  --r:14px;
}
*{box-sizing:border-box}
html,body{margin:0;background:var(--bg);color:var(--txt);
  font:18px/1.35 system-ui,-apple-system,"Segoe UI",Roboto,Arial,sans-serif;-webkit-text-size-adjust:100%}
body{padding-bottom:env(safe-area-inset-bottom)}
button{font:inherit;color:inherit}
.is{position:sticky;top:0;z-index:5;background:var(--is);color:#000;font-weight:800;text-align:center;
  padding:8px 12px;font-size:15px;letter-spacing:.2px;padding-top:calc(8px + env(safe-area-inset-top))}
.off{background:var(--err);color:#000;font-weight:800;text-align:center;padding:8px 12px;position:sticky;top:44px;z-index:4}
header{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:12px 16px 4px;max-width:560px;margin:0 auto}
header h1{font-size:22px;margin:0;letter-spacing:.5px}
.dot{display:inline-flex;align-items:center;gap:6px;color:var(--mut);font-size:15px;font-weight:700}
.dot i{width:14px;height:14px;border-radius:50%;background:#2a323d;display:inline-block;border:2px solid #3a4654}
.dot.on i{background:var(--acc);border-color:var(--acc);box-shadow:0 0 10px var(--acc)}
.dot.on{color:var(--acc)}
.esc{max-width:560px;margin:4px auto 0;padding:0 16px;font-weight:700;font-size:15px;color:var(--mut)}
.esc.on{color:var(--warn)}
main{max-width:560px;margin:0 auto;padding:8px 12px 24px}
.card{background:var(--card);border:1px solid var(--line);border-radius:var(--r);padding:14px;margin:10px 0;scroll-margin-top:84px}
.seg{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.btn{min-height:60px;border-radius:12px;border:2px solid var(--line);background:#1c232c;font-weight:800;
  font-size:20px;letter-spacing:.5px;cursor:pointer;padding:8px 10px;touch-action:manipulation}
.btn:active{transform:scale(.98)}
.btn:disabled{opacity:.45;cursor:default}
.btn.sel{background:var(--acc);border-color:var(--acc);color:#000}
.btn.sel.alim{background:var(--warn);border-color:var(--warn)}
.btn.wide{width:100%}
.k1{margin-top:12px;font-size:20px;font-weight:800}
.k1.cl{color:var(--warn)}
.ev{margin-top:6px;font-size:17px;color:var(--mut);min-height:1.3em}
.ev.ok{color:var(--ok)} .ev.aviso{color:var(--warn)} .ev.error{color:var(--err);font-weight:700}
.small{font-size:15px;color:var(--mut)}
.meas{display:grid;grid-template-columns:1fr 1fr;gap:10px;text-align:center}
.meas>div{white-space:nowrap}
.big{font-size:clamp(28px,9vw,40px);font-weight:800;font-variant-numeric:tabular-nums;letter-spacing:-.5px}
.u{font-size:20px;color:var(--mut);font-weight:700}
.lbl{font-size:14px;color:var(--mut)}
.stale .val{color:#5c6773!important}
.row{display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}
select{font:inherit;font-size:17px;background:#1c232c;color:var(--txt);border:2px solid var(--line);border-radius:10px;
  min-height:48px;padding:6px 10px}
.lista{list-style:none;margin:10px 0 0;padding:0;display:grid;gap:8px}
.lista button{width:100%;text-align:left;min-height:56px;border-radius:12px;border:2px solid var(--line);
  background:#1c232c;padding:8px 12px;font-size:18px;cursor:pointer}
.lista button.sel{border-color:var(--acc);background:#14263a}
.lista b{font-size:20px}
.msg{margin-top:8px;font-size:15px;color:var(--mut)}
.msg.error{color:var(--err)}
.tags{font-size:18px;color:var(--mut);word-break:break-word}
.tags b{color:var(--txt);font-size:24px}
.pv{text-align:center;margin:10px 0 4px;font-variant-numeric:tabular-nums;line-height:1.05}
.pv .n{font-size:clamp(54px,17vw,104px);font-weight:800;letter-spacing:-1px}
.pv .pu{font-size:26px;color:var(--mut);font-weight:700;margin-left:6px}
.pv.old .n{color:#7d8894}
.bar{position:relative;height:30px;border-radius:9px;background:#0f1318;border:2px solid var(--line);overflow:hidden;margin-top:6px}
.bar .f{position:absolute;left:0;top:0;bottom:0;background:var(--acc);width:0;transition:width .25s}
.bar .f.out{background:var(--err)}
.bar .tk{position:absolute;top:0;bottom:0;width:1px;background:#3a4654}
.bar .pc{position:absolute;right:8px;top:2px;font-weight:800;font-size:18px;text-shadow:0 0 4px #000}
.rng{display:flex;justify-content:space-between;font-size:14px;color:var(--mut);margin-top:4px}
.cmp{margin-top:10px;font-size:18px;font-variant-numeric:tabular-nums}
.cmp .d.bad{color:var(--warn);font-weight:800}
.vars{margin-top:6px;font-size:18px;color:var(--txt);font-variant-numeric:tabular-nums}
.st{margin-top:8px;font-size:19px;font-weight:800}
.st.ok{color:var(--ok)} .st.aviso{color:var(--warn)} .st.error{color:var(--err)}
details summary{cursor:pointer;font-weight:700;min-height:44px;display:flex;align-items:center}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 12px;margin:6px 0 0;font-size:16px}
dt{color:var(--mut)} dd{margin:0;word-break:break-word}
canvas{width:100%;height:170px;display:block;margin-top:8px;background:#0f1318;border-radius:10px}
.leg{font-size:14px;color:var(--mut)}
.leg .a{color:var(--acc);font-weight:800} .leg .b{color:var(--warn);font-weight:800}
.acc3{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px}
.tramas,.log{list-style:none;margin:8px 0 0;padding:0;max-height:420px;overflow:auto;
  font:13px/1.35 ui-monospace,Menlo,Consolas,monospace}
.tramas li,.log li{padding:6px 4px;border-bottom:1px solid var(--line);white-space:pre-wrap;word-break:break-word}
.tramas li.eco{color:#8fa0b2}
.tramas .tm,.log .tm{color:var(--mut)}
footer{max-width:560px;margin:0 auto;padding:0 16px 24px;font-size:13px;color:var(--mut)}
.aj h3{font-size:18px;margin:18px 0 8px;color:var(--txt);border-top:1px solid var(--line);padding-top:14px}
.aj h3:first-of-type{border-top:0;padding-top:0}
.fld{display:grid;grid-template-columns:1fr auto;gap:6px 10px;align-items:center;margin:8px 0}
.fld label{font-size:16px}
.fld .hint{grid-column:1/-1;font-size:14px;color:var(--mut);margin-top:-4px}
input{font:inherit;font-size:18px;background:#1c232c;color:var(--txt);border:2px solid var(--line);border-radius:10px;
  min-height:48px;padding:6px 10px;width:9.5em;max-width:100%}
input.wide{width:100%}
.btn.sec{min-height:52px;font-size:17px}
.two{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.msg.ok{color:var(--ok)} .msg.aviso{color:var(--warn)}
.wr .fld input,.wr .fld select{width:11em}
.wr .lock{font-size:15px;margin:6px 0 4px;color:var(--mut)}
.wr .lock.no{color:var(--err);font-weight:700}
.btn.wr-b{min-height:48px;font-size:16px;padding:6px 12px}
.chk{display:flex;gap:10px;align-items:flex-start;margin:10px 0;font-size:16px;color:var(--warn);font-weight:700}
.chk input{width:28px;height:28px;min-height:0;flex:none;margin-top:2px}
.ov{position:fixed;inset:0;background:rgba(0,0,0,.72);z-index:9;display:flex;align-items:flex-end;justify-content:center;
  padding:12px}
.ov .box{background:var(--card);border:2px solid var(--warn);border-radius:16px;max-width:540px;width:100%;padding:16px;
  margin-bottom:env(safe-area-inset-bottom)}
.ov h2{margin:0 0 8px;font-size:21px;color:var(--warn)}
.ov .ab{font-size:18px;margin:6px 0;word-break:break-word}
.ov .ab b{color:var(--mut);font-weight:600}
.ov .cd{font-size:15px;color:var(--mut);margin:6px 0 10px}
.fija{position:fixed;left:0;right:0;bottom:0;z-index:8;background:#4a1500;border-top:3px solid var(--err);
  padding:10px 16px calc(10px + env(safe-area-inset-bottom));text-align:center}
.fija b{display:block;font-size:19px;color:#fff}
.fija .btn{margin:8px auto 0;width:100%;max-width:540px;display:block}
body.fijo{padding-bottom:150px}
.wr h3{font-size:17px;margin:14px 0 4px}
.op{border:2px solid var(--warn);border-radius:12px;padding:10px;margin-top:10px}
table.pts{width:100%;border-collapse:collapse;margin-top:8px;font-size:16px}
table.pts th,table.pts td{padding:6px 4px;border-bottom:1px solid var(--line);text-align:right}
table.pts th:first-child,table.pts td:first-child{text-align:left}
[hidden]{display:none!important}
</style>
</head>
<body>
<div class="is" role="note">⚠ NO USAR EN ÁREAS CLASIFICADAS NI DEL LADO DE CAMPO DE BARRERAS IS</div>
<div id="off" class="off" hidden>SIN CONEXIÓN CON LA PLACA · reintentando…</div>
<header>
  <h1>HART DIY</h1>
  <span id="car" class="dot" title="Portadora HART en el lazo (el LED azul)"><i></i><span id="car-t">PORTADORA</span></span>
</header>
<div id="esc" class="esc">ESCRITURA: …</div>
<div id="fija" class="fija" hidden role="alert">
  <b id="fija-t">EN CORRIENTE FIJA</b>
  <span id="fija-s" class="small"></span>
  <button id="b-fija-x" class="btn sel alim" type="button">SALIR DE CORRIENTE FIJA</button>
</div>
<noscript><main><div class="card">Esta página necesita JavaScript.</div></main></noscript>
<main id="app">

<section class="card" aria-label="Modo de conexión">
  <div class="seg">
    <button id="b-lazo" class="btn" type="button">LAZO</button>
    <button id="b-alim" class="btn" type="button">ALIMENTAR</button>
  </div>
  <div id="k1" class="k1">K1 …</div>
  <div id="ev" class="ev"></div>
  <div id="auto" class="small"></div>
</section>

<section class="card meas" aria-label="Medición de la placa">
  <div><span id="m-ma" class="big val">--.---</span> <span class="u">mA</span><div class="lbl">lazo (shunt)</div></div>
  <div><span id="m-v" class="big val">--.-</span> <span class="u">V</span><div class="lbl">bornes</div></div>
</section>

<section class="card" aria-label="Equipos HART">
  <div class="row">
    <button id="b-scan" class="btn" type="button" style="flex:1">ESCANEAR</button>
    <select id="rango" aria-label="Direcciones a buscar">
      <option value="0">solo dir 0</option>
      <option value="15">0..15 (~10 s)</option>
      <option value="63">0..63 (~40 s)</option>
    </select>
  </div>
  <div id="scan-st" class="small" style="margin-top:6px"></div>
  <ul id="lista" class="lista"></ul>
  <div id="hmsg" class="msg"></div>
</section>

<section id="eq" class="card" aria-label="Equipo elegido" hidden>
  <div class="tags"><b id="e-tag">—</b> <span id="e-tagl"></span></div>
  <div id="e-pvbox" class="pv"><span id="e-pv" class="n val">—</span><span id="e-pvu" class="pu"></span></div>
  <div class="bar" aria-label="Salida 4-20 mA">
    <div id="e-bar" class="f"></div>
    <i class="tk" style="left:25%"></i><i class="tk" style="left:50%"></i><i class="tk" style="left:75%"></i>
    <span id="e-pct" class="pc"></span>
  </div>
  <div class="rng"><span id="e-lrv">4 mA</span><span id="e-urv">20 mA</span></div>
  <div id="e-ma" class="cmp"></div>
  <div id="e-vars" class="vars"></div>
  <div id="e-st" class="st"></div>
  <div id="e-id" class="small" style="margin-top:6px"></div>
  <div id="e-live" class="small"></div>
  <details id="e-more" style="margin-top:6px">
    <summary>Más datos del equipo</summary>
    <dl id="e-det"></dl>
  </details>
  <label id="wr-bp-box" class="chk" hidden><input id="wr-bp" type="checkbox">
    <span>Modo LAZO (lazo vivo): confirmo que el lazo está en MANUAL o que el bypass está autorizado</span></label>
  <details id="wr" class="wr" style="margin-top:6px">
    <summary>Escribir en el equipo</summary>
    <div id="wr-lock" class="lock"></div>
    <h3 style="font-size:17px;margin:12px 0 4px">Identificación</h3>
    <div class="fld"><label for="w-tag">TAG (8)</label><input id="w-tag" maxlength="8" autocomplete="off"></div>
    <div class="fld"><label for="w-descriptor">Descriptor (16)</label><input id="w-descriptor" maxlength="16" autocomplete="off"></div>
    <div class="fld"><label for="w-fecha">Fecha</label><input id="w-fecha" placeholder="dd/mm/aaaa" inputmode="numeric"></div>
    <div class="fld"><label for="w-mensaje">Mensaje (32)</label><input id="w-mensaje" maxlength="32" autocomplete="off"></div>
    <div class="fld" id="w-tagl-row"><label for="w-tag_largo">TAG largo (32)</label><input id="w-tag_largo" maxlength="32" autocomplete="off"></div>
    <div class="fld"><label for="w-ensamble">N.º de ensamble</label><input id="w-ensamble" inputmode="numeric"></div>
    <div class="small">Cada campo se escribe solo; toca ESCRIBIR junto al que cambiaste.</div>
    <div class="two" id="w-id-btns" style="margin-top:6px"></div>
    <h3 style="font-size:17px;margin:14px 0 4px">Rango y salida (cambian lo que ve el DCS)</h3>
    <div class="fld"><label for="w-lrv">LRV (4 mA)</label><input id="w-lrv" inputmode="decimal"></div>
    <div class="fld"><label for="w-urv">URV (20 mA)</label><input id="w-urv" inputmode="decimal"></div>
    <div class="fld"><label for="w-unid">Unidades</label><input id="w-unid" autocomplete="off" placeholder="kPa, bar, psi..."></div>
    <button class="btn wr-b" type="button" data-wr="rango" style="width:100%">ESCRIBIR RANGO</button>
    <div class="fld" style="margin-top:10px"><label for="w-amort">Amortiguamiento (s)</label><input id="w-amort" inputmode="decimal"></div>
    <div class="fld"><label for="w-func">Función</label><select id="w-func"><option value="lineal">lineal</option><option value="raiz">raíz cuadrada</option></select></div>
    <div class="two" style="margin-top:6px">
      <button class="btn wr-b" type="button" data-wr="amortiguamiento">ESCRIBIR AMORT.</button>
      <button class="btn wr-b" type="button" data-wr="funcion">ESCRIBIR FUNCIÓN</button>
      <button class="btn wr-b" type="button" data-wr="unidades">SOLO UNIDADES</button>
      <button class="btn wr-b" type="button" data-wr="cero">AJUSTE DE CERO</button>
      <button class="btn wr-b" type="button" data-wr="lrv_actual">LRV = PROCESO</button>
      <button class="btn wr-b" type="button" data-wr="urv_actual">URV = PROCESO</button>
    </div>
    <div id="wr-msg" class="msg"></div>
  </details>
  <details id="sal" class="wr" style="margin-top:6px">
    <summary>Salida 4-20 mA: corriente fija, prueba de lazo, ajuste</summary>
    <div id="s-lock" class="lock"></div>
    <div class="small">Mientras el equipo esté en corriente fija, el DCS ve ese valor. La placa lo saca sola si cierras
      u ocultas esta página (no bloquees el teléfono), si se pierde la conexión o tras 5 min sin uso.</div>
    <div class="fld" style="margin-top:8px"><label for="s-med">Corriente real medida con</label>
      <select id="s-med"><option value="auto">automático</option><option value="placa">la placa (shunt)</option>
        <option value="multimetro">mi multímetro</option></select></div>
    <div id="s-medt" class="small"></div>
    <h3>Corriente fija (cmd 40)</h3>
    <div class="fld"><label for="s-ma">mA (3.5 a 23; 0 = salir)</label><input id="s-ma" inputmode="decimal" value="12"></div>
    <button class="btn wr-b" type="button" data-wr="corriente" style="width:100%">FIJAR CORRIENTE</button>
    <h3>Prueba de lazo</h3>
    <div class="fld"><label for="s-pts">Puntos en mA</label><input id="s-pts" value="4 8 12 16 20" autocomplete="off"></div>
    <div class="fld"><label for="s-esp">Espera en cada punto (s)</label><input id="s-esp" inputmode="numeric" value="5"></div>
    <button class="btn wr-b" type="button" data-wr="prueba_lazo" style="width:100%">PROBAR EL LAZO</button>
    <h3>Ajuste 4-20 mA (cmd 45/46)</h3>
    <div class="small">Fija 4 y 20 mA y corrige el cero y la ganancia de la salida con la corriente real.</div>
    <button class="btn wr-b" type="button" data-wr="ajuste_ma" style="width:100%;margin-top:6px">AJUSTAR 4-20 mA</button>
    <div id="op" class="op" hidden>
      <div id="op-t"></div>
      <div id="op-in" hidden>
        <div class="fld" style="margin-top:8px"><label for="op-ma">Tu multímetro marca (mA)</label>
          <input id="op-ma" inputmode="decimal" autocomplete="off"></div>
        <button id="b-op-ma" class="btn sel" type="button" style="width:100%">ENVIAR LECTURA</button>
      </div>
      <button id="b-op-x" class="btn" type="button" style="width:100%;margin-top:8px">INTERRUMPIR (sale de corriente fija)</button>
    </div>
    <div id="op-res"></div>
    <div id="s-msg" class="msg"></div>
  </details>
  <details id="exp" class="wr" style="margin-top:6px">
    <summary>Modo experto</summary>
    <div id="x-lock" class="lock"></div>
    <label class="chk"><input id="x-on" type="checkbox">
      <span>Activo el modo experto: sé lo que hace cada comando (dirección de sondeo, reinicio y comandos del fabricante)</span></label>
    <div class="fld"><label for="x-dir">Dirección de sondeo (0 a 63)</label><input id="x-dir" inputmode="numeric"></div>
    <div class="small">Distinta de 0 = multidrop: la salida queda fija en 4 mA y el DCS deja de ver la medición.</div>
    <div class="two" style="margin-top:6px">
      <button class="btn wr-b" type="button" data-wr="direccion">ESCRIBIR DIRECCIÓN</button>
      <button class="btn wr-b" type="button" data-wr="reset">REINICIAR EQUIPO</button>
    </div>
    <h3>Comando del fabricante</h3>
    <div class="fld"><label for="x-cmd">Comando (128 a 253)</label><input id="x-cmd" inputmode="numeric"></div>
    <div class="fld"><label for="x-hex">Datos en hex</label><input id="x-hex" placeholder="01 0A FF" autocomplete="off"></div>
    <button class="btn wr-b" type="button" data-wr="crudo" style="width:100%">ENVIAR COMANDO</button>
    <div id="x-msg" class="msg"></div>
  </details>
</section>

<section id="graf-box" class="card" hidden>
  <div class="row"><b>Últimos 2 min</b><span class="leg"><span class="a">━ PV</span> &nbsp; <span class="b">┅ mA</span></span></div>
  <canvas id="graf" aria-label="Gráfica de PV y mA"></canvas>
</section>

<section class="card acc3">
  <button id="b-sniff" class="btn" type="button">ESCUCHA</button>
  <button id="b-json" class="btn" type="button">JSON</button>
  <button id="b-csv" class="btn" type="button">CSV</button>
</section>
<div id="exp-st" class="small" style="padding:0 4px"></div>

<section id="sn" class="card" hidden>
  <div class="row"><b>Escucha del lazo</b>
    <button id="b-sn-on" class="btn" type="button" style="min-height:48px;font-size:17px">ACTIVAR</button></div>
  <div id="sn-st" class="small">En modo escucha la placa NO transmite: solo muestra lo que pasa por el lazo.</div>
  <ol id="tramas" class="tramas"></ol>
</section>

<section class="card">
  <details id="log-box"><summary>Mensajes de la placa</summary>
    <button id="b-bitacora" class="btn sec wide" type="button" style="width:100%;margin-top:6px">DESCARGAR BITÁCORA (.txt)</button>
    <ol id="log" class="log"></ol></details>
</section>

<section class="card aj">
  <details id="aj"><summary>Ajustes y calibración</summary>

  <h3>Calibración de 2 puntos</h3>
  <div class="small" id="cal-act">…</div>
  <div class="fld"><label for="cal-tipo">Qué se calibra</label>
    <select id="cal-tipo"><option value="ma">mA (patrón en serie)</option><option value="v">V (voltímetro en bornes)</option></select></div>
  <div class="fld"><label for="cal-r1">Patrón en el punto 1</label><input id="cal-r1" inputmode="decimal" value="4.000"></div>
  <div class="fld"><label for="cal-r2">Patrón en el punto 2</label><input id="cal-r2" inputmode="decimal" value="20.000"></div>
  <div class="small" id="cal-med"></div>
  <div class="two" style="margin-top:8px;grid-template-columns:3fr 2fr">
    <button id="b-cal" class="btn sec" type="button">MEDIR PUNTO 1</button>
    <button id="b-cal-x" class="btn sec" type="button">CANCELAR</button>
  </div>
  <div id="cal-msg" class="msg"></div>
  <button id="b-cal-borrar" class="btn sec" type="button" style="width:100%;margin-top:8px">CALIBRACIÓN DE FÁBRICA</button>

  <h3>Nivel de la señal HART</h3>
  <button id="b-nivel" class="btn sec" type="button" style="width:100%">MEDIR NIVEL (2 s)</button>
  <div id="nivel" class="msg"></div>

  <h3>Módem y maestro</h3>
  <div class="fld"><label for="s-tx_amp">Amplitud de TX</label><input id="s-tx_amp" type="number" inputmode="numeric">
    <div class="hint" id="h-tx_amp"></div></div>
  <div class="fld"><label for="s-dac_centro">Centro del DAC</label><input id="s-dac_centro" type="number" inputmode="numeric">
    <div class="hint" id="h-dac_centro"></div></div>
  <div class="fld"><label for="s-cd_on">Portadora ON</label><input id="s-cd_on" type="number" inputmode="numeric">
    <div class="hint" id="h-cd_on"></div></div>
  <div class="fld"><label for="s-cd_off">Portadora OFF</label><input id="s-cd_off" type="number" inputmode="numeric">
    <div class="hint" id="h-cd_off"></div></div>
  <div class="fld"><label for="s-maestro">Maestro</label>
    <select id="s-maestro"><option value="secundario">secundario (recomendado)</option><option value="primario">primario</option></select></div>
  <button id="b-set-modem" class="btn sec" type="button" style="width:100%">GUARDAR MÓDEM Y MAESTRO</button>

  <h3>WiFi de la placa</h3>
  <div class="fld"><label for="s-wifi_ssid">Nombre (SSID)</label><input id="s-wifi_ssid" maxlength="32" autocomplete="off"></div>
  <div class="fld"><label for="s-wifi_clave">Clave nueva</label>
    <input id="s-wifi_clave" type="password" maxlength="63" autocomplete="new-password" placeholder="8 a 63">
    <div class="hint" id="h-wifi"></div></div>
  <button id="b-set-wifi" class="btn sec" type="button" style="width:100%">GUARDAR WIFI</button>

  <div id="set-msg" class="msg"></div>
  <button id="b-fabrica" class="btn sec" type="button" style="width:100%;margin-top:14px">AJUSTES DE FÁBRICA</button>
  </details>
</section>
</main>
<footer>
  <div id="ver"></div>
  Placa casera sin certificación: no se usa en áreas clasificadas ni del lado de campo de barreras de
  seguridad intrínseca. Antes de alimentar o tocar un lazo de planta, coordina con operación.
</footer>

<div id="ov" class="ov" hidden role="dialog" aria-modal="true" aria-labelledby="ov-h">
  <div class="box">
    <h2 id="ov-h">¿Escribir en el equipo?</h2>
    <div id="ov-eq" class="small"></div>
    <div class="ab"><b>Antes:</b> <span id="ov-a"></span></div>
    <div class="ab"><b>Después:</b> <span id="ov-d"></span></div>
    <div id="ov-r" class="small"></div>
    <div id="ov-cd" class="cd"></div>
    <div class="two"><button id="ov-ok" class="btn sel alim" type="button">CONFIRMAR ESCRITURA</button>
      <button id="ov-x" class="btn" type="button">CANCELAR</button></div>
  </div>
</div>

<script>
"use strict";
const $ = id => document.getElementById(id);
const S = {               // estado de la página
  st: null, sel: null, dev: null, pv: null, fails: 0, logSeq: 0, trSeq: 0,
  busyPower: false, hist: [], devTry: 0, lastPvT: -1, lastMaT: -1, exporting: false
};
try { const v = localStorage.getItem("hart.sel"); if (v !== null && v !== "") S.sel = +v; } catch (e) {}
try { const v = localStorage.getItem("hart.rango"); if (v) $("rango").value = v; } catch (e) {}

// ------------------------------------------------------------------ red
async function api(path, body) {
  const ctl = new AbortController();
  const t = setTimeout(() => ctl.abort(), 3000);
  try {
    const opt = { signal: ctl.signal, cache: "no-store" };
    if (body !== undefined) {
      opt.method = "POST";
      opt.headers = { "Content-Type": "application/json" };
      opt.body = JSON.stringify(body);
    }
    const r = await fetch(path, opt);
    let j = null;
    try { j = await r.json(); } catch (e) {}
    online(true);
    return { status: r.status, ok: r.ok, j: j || {} };
  } catch (e) {
    online(false);
    return { status: 0, ok: false, j: {} };
  } finally { clearTimeout(t); }
}
function online(ok) {
  S.fails = ok ? 0 : S.fails + 1;
  const off = S.fails >= 2;
  $("off").hidden = !off;
  document.body.classList.toggle("stale", off);
}
const sleep = ms => new Promise(r => setTimeout(r, ms));

// ------------------------------------------------------------ formato
const UNITS = { degC: "°C", degF: "°F", degR: "°R", "inH2O@68F": "inH2O", "ftH2O@68F": "ftH2O",
  "mmH2O@68F": "mmH2O", umho: "µmho", "uS/cm": "µS/cm", ohm: "Ω", m3: "m³", "m3/h": "m³/h",
  "m3/s": "m³/s", "m3/d": "m³/d", ft3: "ft³", "ft3/min": "ft³/min", "g/cm2": "g/cm²", "kg/cm2": "kg/cm²" };
const un = u => (u && UNITS[u]) || u || "";
function fmt(v, dec) {
  if (v === null || v === undefined || !isFinite(v)) return "—";
  if (dec === undefined) {
    const a = Math.abs(v);
    dec = a >= 10000 ? 0 : a >= 1000 ? 1 : a >= 100 ? 2 : a >= 10 ? 3 : 4;
  }
  return v.toFixed(dec);
}
// para rangos y ejes: sin ceros de sobra (0, 1000, 0.25)
const fmtR = v => (v === null || v === undefined || !isFinite(v)) ? "—" : String(Number(v.toPrecision(6)));
const esc = s => String(s == null ? "" : s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
function ago(ms) {
  if (ms == null) return "";
  const s = Math.round(ms / 1000);
  return s < 2 ? "ahora" : s < 120 ? `hace ${s} s` : `hace ${Math.round(s / 60)} min`;
}

// ------------------------------------------------------------ estado general
function renderState(st) {
  S.st = st;
  const L = st.lazo || {}, M = st.meas || {}, H = st.hart || {}, W = st.escritura || {};
  // escritura
  const e = $("esc");
  e.classList.toggle("on", !!W.dip);
  e.textContent = W.dip ? "DIP ESCRITURA EN ON · cada escritura pide confirmación"
                        : "ESCRITURA BLOQUEADA · DIP ESCRITURA apagado";
  renderFixed(W);
  // portadora
  $("car").classList.toggle("on", !!H.portadora);
  $("car-t").textContent = H.portadora && H.nivel_mvpp ? `PORTADORA ${H.nivel_mvpp} mVpp` : "PORTADORA";
  // modo
  const alim = L.modo === "ALIMENTAR";
  $("b-lazo").classList.toggle("sel", !alim);
  $("b-alim").classList.toggle("sel", alim);
  $("b-alim").classList.add("alim");
  if (!S.busyPower) { $("b-lazo").disabled = false; $("b-alim").disabled = false; $("b-alim").textContent = "ALIMENTAR"; }
  const k = $("k1");
  k.classList.toggle("cl", !!L.k1);
  k.textContent = L.k1 ? (L.verificando ? "K1 CERRADO · verificando el lazo…" : "K1 CERRADO · 24 V en bornes")
                       : "K1 ABIERTO";
  if (!alim && M.ok && Math.abs(M.ma) >= 1) k.textContent += " · circula corriente por el shunt (4 HILOS con JP2)";
  const ev = L.evento;
  const evd = $("ev");
  if (ev && !S.powerMsg) {
    evd.className = "ev " + ev.nivel;
    evd.textContent = `[lazo] ${ev.texto} · ${ago(st.t - ev.t)}`;
  } else if (!ev && !S.powerMsg) { evd.className = "ev"; evd.textContent = ""; }
  $("auto").textContent = alim && L.apagado_auto_s > 0 ? `Se apaga solo en ${Math.ceil(L.apagado_auto_s / 60)} min sin uso.` : "";
  // medición
  $("m-ma").textContent = M.ok ? fmt(M.ma, 3) : "sin med.";
  $("m-v").textContent = M.ok ? fmt(M.v, 1) : "—";
  // HART
  renderHart(H);
  renderWriteLock();
  $("ver").textContent = `Aplicación ${st.version || "?"} · núcleo ${st.nucleo || "?"}`;
}

function renderHart(H) {
  const sc = H.scan || {};
  const b = $("b-scan");
  if (sc.activo) {
    b.textContent = "DETENER"; b.dataset.stop = "1";
    $("scan-st").textContent = `Buscando… dirección ${sc.dir} de ${sc.hasta}`;
  } else {
    b.textContent = "ESCANEAR"; b.dataset.stop = "";
    $("scan-st").textContent = H.escucha ? "Modo escucha activo: la placa no transmite." : "";
  }
  b.disabled = !!H.escucha && !sc.activo;
  // lista de equipos
  const eqs = H.equipos || [];
  if (S.sel !== null && !eqs.some(d => d.dir === S.sel) && !sc.activo) setSel(null);
  if (S.sel === null && eqs.length && !sc.activo) setSel(eqs[0].dir);
  const html = eqs.map(d => `<li><button type="button" data-dir="${d.dir}" class="${d.dir === S.sel ? "sel" : ""}">` +
    `<b>${esc(d.tag || "(sin TAG)")}</b> · dir ${d.dir}<br><span class="small">${esc(d.fabricante)} · HART ${d.hart} · ID ${esc(d.id)}</span></button></li>`).join("");
  if ($("lista").dataset.h !== html) { $("lista").innerHTML = html; $("lista").dataset.h = html; }
  const m = H.mensaje && H.mensaje.texto;
  const hm = $("hmsg");
  hm.textContent = m ? "[hart] " + m : "";
  hm.className = "msg" + (m && /ningun|sin respuesta|errores|ocupado|no se/.test(m) ? " error" : "");
}

function setSel(dir) {
  if (S.sel === dir) return;
  S.sel = dir; S.dev = null; S.pv = null; S.hist = []; S.devTry = 0; S.lastPvT = -1; S.lastMaT = -1;
  try { localStorage.setItem("hart.sel", dir === null ? "" : String(dir)); } catch (e) {}
  $("eq").hidden = dir === null; $("graf-box").hidden = dir === null;
  if (dir === null) return;
  $("e-tag").textContent = "…"; $("e-tagl").textContent = ""; $("e-pv").textContent = "—"; $("e-pvu").textContent = "";
  $("e-det").innerHTML = ""; $("e-ma").textContent = ""; $("e-vars").textContent = ""; $("e-st").textContent = "";
  $("e-live").textContent = "";
  document.querySelectorAll("#lista button").forEach(x => x.classList.toggle("sel", +x.dataset.dir === dir));
}

// ------------------------------------------------------------ equipo
function renderDevice(d) {
  S.dev = d;
  if (d.info) fillWrite(d);
  renderWriteLock();
  $("e-tag").textContent = d.tag || "(sin TAG)";
  $("e-tagl").textContent = d.tag_largo && d.tag_largo !== d.tag ? "· " + d.tag_largo : "";
  const I = d.identidad || {}, R = d.rango, Z = d.sensor;
  $("e-id").textContent = `HART ${I.hart} · ${I.fabricante} · tipo ${I.tipo} · ID ${I.id} · dir ${d.dir}` +
    (d.leyendo ? " · leyendo datos…" : "");
  const rows = [
    ["Descriptor", d.descriptor], ["Mensaje", d.mensaje], ["Fecha", d.fecha],
    ["Rango", R ? `${fmtR(R.lrv)} … ${fmtR(R.urv)} ${un(R.unidades)}` : null],
    ["Amortiguamiento", R ? `${R.amortiguamiento_s} s` : null], ["Función", R && R.funcion],
    ["Alarma", R && R.alarma], ["Protección", R && R.proteccion],
    ["Sensor S/N", Z ? Z.serie : null],
    ["Límites sensor", Z ? `${fmtR(Z.inferior)} … ${fmtR(Z.superior)} ${un(Z.unidades)}` : null],
    ["Span mínimo", Z ? `${fmtR(Z.span_min)} ${un(Z.unidades)}` : null],
    ["Revisiones", `equipo ${I.rev_equipo} · software ${I.rev_sw} · hardware ${I.rev_hw}`],
    ["Preámbulos", I.preambulos], ["Contador config.", I.contador_config],
    ["Estado adicional", d.estado_adicional]
  ];
  $("e-det").innerHTML = rows.filter(r => r[1] !== null && r[1] !== undefined && r[1] !== "")
    .map(r => `<dt>${esc(r[0])}</dt><dd>${esc(r[1])}</dd>`).join("") ||
    "<dt>…</dt><dd>leyendo los datos del equipo</dd>";
}

function renderPv(p) {
  S.pv = p;
  const box = $("e-pvbox");
  if (p.pv) {
    $("e-pv").textContent = fmt(p.pv.valor);
    $("e-pvu").textContent = un(p.pv.unidades);
    box.classList.toggle("old", p.pv.edad_ms > 3000);
  }
  // barra 4-20 mA: la corriente más fresca (la medida por la placa si es comparable: se
  // actualiza 2 veces/s; si no, la que reporta el equipo, que llega cada ~4 s)
  const ma = p.ma ? p.ma.valor : null;
  const md0 = p.medido || {};
  const barMa = md0.comparable && isFinite(md0.ma) ? md0.ma : ma;
  const f = $("e-bar");
  if (barMa !== null && isFinite(barMa)) {
    const x = Math.max(0, Math.min(1, (barMa - 4) / 16));
    f.style.width = (x * 100).toFixed(1) + "%";
    f.classList.toggle("out", barMa < 3.8 || barMa > 20.5);
  }
  const pct = p.porcentaje ? p.porcentaje.valor : (barMa !== null ? (barMa - 4) / 16 * 100 : null);
  $("e-pct").textContent = pct !== null && isFinite(pct) ? fmt(pct, 1) + " %" : "";
  if (p.rango) {
    $("e-lrv").textContent = `4 mA = ${fmtR(p.rango.lrv)}`;
    $("e-urv").textContent = `20 mA = ${fmtR(p.rango.urv)} ${un(p.rango.unidades)}`;
  }
  // corriente del equipo contra la medida por la placa
  const md = p.medido || {};
  let t = `equipo ${ma !== null ? fmt(ma, 3) : "—"} mA`;
  if (md.comparable && ma !== null) {
    const dlt = md.ma - ma;
    t += ` · medido ${fmt(md.ma, 3)} mA <span class="d${Math.abs(dlt) > 0.05 ? " bad" : ""}">(Δ ${dlt >= 0 ? "+" : ""}${fmt(dlt, 3)})</span>`;
  } else if (md.nota) {
    t += ` <span class="small">· medido: ${esc(md.nota)}</span>`;
  }
  $("e-ma").innerHTML = t;
  $("e-vars").textContent = (p.vars || []).map(v => `${v.nombre} ${fmt(v.valor)} ${un(v.unidades)}`).join(" · ");
  const st = p.estado || { byte: 0, texto: "" };
  const e = $("e-st");
  e.textContent = "Estado: " + (st.texto || "—");
  e.className = "st " + (st.byte === 0 ? "ok" : (st.byte & 0x80 ? "error" : "aviso"));
  let lv;
  if (p.en_vivo) {
    lv = p.fallas_seguidas > 0 ? `sin respuesta: ${p.error}` : `en vivo · ${fmt(p.lecturas_por_s, 1)} lecturas de PV por segundo`;
  } else {
    lv = p.ocupado === "escucha" ? "en pausa: modo escucha activo" : p.ocupado ? `en pausa: ${p.ocupado} en curso` : "en pausa";
  }
  const el = $("e-live");
  el.textContent = lv;
  el.style.color = p.en_vivo && p.fallas_seguidas > 0 ? "var(--err)" : "";
  // historial para la gráfica (solo datos nuevos)
  const now = Date.now();
  if (p.pv && p.t - p.pv.edad_ms !== S.lastPvT) { S.lastPvT = p.t - p.pv.edad_ms; S.hist.push({ t: now - p.pv.edad_ms, pv: p.pv.valor }); }
  if (p.ma && p.t - p.ma.edad_ms !== S.lastMaT) { S.lastMaT = p.t - p.ma.edad_ms; S.hist.push({ t: now - p.ma.edad_ms, ma: p.ma.valor }); }
  while (S.hist.length && S.hist[0].t < now - 120000) S.hist.shift();
  draw();
}

// ------------------------------------------------------------ gráfica
function draw() {
  const c = $("graf");
  if ($("graf-box").hidden) return;
  const dpr = window.devicePixelRatio || 1, w = c.clientWidth, h = c.clientHeight;
  if (!w) return;
  if (c.width !== Math.round(w * dpr)) { c.width = Math.round(w * dpr); c.height = Math.round(h * dpr); }
  const g = c.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, w, h);
  const now = Date.now(), t0 = now - 120000, pad = 6;
  const X = t => pad + (t - t0) / 120000 * (w - 2 * pad);
  g.strokeStyle = "#232b35"; g.lineWidth = 1;
  for (let i = 1; i < 4; i++) { const y = h * i / 4; g.beginPath(); g.moveTo(0, y); g.lineTo(w, y); g.stroke(); }
  for (let s = 30; s < 120; s += 30) { const x = X(now - s * 1000); g.beginPath(); g.moveTo(x, 0); g.lineTo(x, h); g.stroke(); }
  // PV: escala del rango del equipo si se conoce; si no, la de los datos
  const pvs = S.hist.filter(p => p.pv !== undefined), mas = S.hist.filter(p => p.ma !== undefined);
  let lo, hi;
  const R = S.pv && S.pv.rango;
  if (R && isFinite(R.lrv) && isFinite(R.urv) && R.urv !== R.lrv) { lo = Math.min(R.lrv, R.urv); hi = Math.max(R.lrv, R.urv); }
  if (pvs.length) {
    const mn = Math.min(...pvs.map(p => p.pv)), mx = Math.max(...pvs.map(p => p.pv));
    if (lo === undefined) { lo = mn; hi = mx; }
    lo = Math.min(lo, mn); hi = Math.max(hi, mx);
    if (hi - lo < 1e-9) { lo -= 1; hi += 1; }
  }
  const line = (pts, key, Y, color, dash) => {
    if (pts.length < 1) return;
    g.strokeStyle = color; g.lineWidth = 2.5; g.setLineDash(dash || []);
    g.beginPath();
    pts.forEach((p, i) => { const x = X(p.t), y = Y(p[key]); i ? g.lineTo(x, y) : g.moveTo(x, y); });
    g.stroke(); g.setLineDash([]);
  };
  const Ypv = v => h - pad - (v - lo) / (hi - lo) * (h - 2 * pad);
  const Yma = v => h - pad - (Math.max(3.5, Math.min(21, v)) - 4) / 16 * (h - 2 * pad);
  line(mas, "ma", Yma, "#ffb020", [6, 5]);
  if (pvs.length) line(pvs, "pv", Ypv, "#4da3ff");
  g.fillStyle = "#9aa7b4"; g.font = "12px system-ui";
  if (pvs.length) { g.fillText(fmtR(hi), 8, 14); g.fillText(fmtR(lo), 8, h - 8); }
  g.fillText("−2 min", w - 50, h - 8);
}
window.addEventListener("resize", draw);

// ------------------------------------------------------------ escucha y mensajes
function addLines(ol, items, isFrames) {
  const frag = document.createDocumentFragment();
  for (const it of items) {
    const li = document.createElement("li");
    if (isFrames && it.eco) li.className = "eco";
    li.innerHTML = `<span class="tm">${(it.t / 1000).toFixed(3)} s${isFrames && it.eco ? " (eco propio)" : ""}</span>  ${esc(it.texto)}`;
    frag.prepend(li);
  }
  ol.prepend(frag);
  while (ol.children.length > 80) ol.lastChild.remove();
}

async function pullLog() {
  const st = S.st;
  if (!st || st.log_seq === S.logSeq) return;
  if (st.log_seq < S.logSeq) { S.logSeq = 0; $("log").innerHTML = ""; }   // la placa se reinició
  const r = await api(`/api/log?since=${S.logSeq}`);
  if (r.ok && r.j.lineas) { addLines($("log"), r.j.lineas, false); S.logSeq = r.j.seq; }
}

async function pullFrames() {
  const st = S.st;
  if ($("sn").hidden || !st || st.tramas_seq === S.trSeq) return;
  if (st.tramas_seq < S.trSeq) { S.trSeq = 0; $("tramas").innerHTML = ""; }
  const r = await api(`/api/sniff?since=${S.trSeq}`);
  if (r.ok && r.j.tramas) { addLines($("tramas"), r.j.tramas, true); S.trSeq = r.j.seq; }
}

function renderSniff() {
  const on = !!(S.st && S.st.hart && S.st.hart.escucha);
  const b = $("b-sn-on");
  b.textContent = on ? "DESACTIVAR" : "ACTIVAR";
  b.classList.toggle("sel", on);
  $("sn-st").textContent = on ? "Escucha ACTIVA: la placa no transmite; se muestran las tramas del lazo."
                              : "Se muestran las tramas que pasan por el lazo (también las nuestras). Con la escucha ACTIVA la placa no transmite.";
}

// ------------------------------------------------------------ acciones
$("b-alim").onclick = async () => {
  if (S.st && S.st.lazo && S.st.lazo.modo === "ALIMENTAR") return;
  if (!confirm("¿Alimentar el lazo desde la placa (24 V por K1 y 250 Ω)?\n\nSolo en BANCO, con el transmisor conectado. La placa se niega si detecta un lazo vivo.")) return;
  await setPower(true);
};
$("b-lazo").onclick = async () => {
  if (S.st && S.st.lazo && S.st.lazo.modo === "LAZO") return;
  await setPower(false);
};
async function setPower(on) {
  S.busyPower = true;
  $("b-lazo").disabled = true; $("b-alim").disabled = true;
  if (on) $("b-alim").textContent = "pidiendo…";
  const r = await api("/api/power", { on });
  S.busyPower = false;
  const ev = $("ev");
  if (r.status === 0) { ev.className = "ev error"; ev.textContent = "Sin conexión con la placa"; }
  else {
    ev.className = "ev " + (r.j.nivel || (r.ok ? "ok" : "error"));
    ev.textContent = "[lazo] " + (r.j.texto || r.j.error || "");
    S.powerMsg = true;
    setTimeout(() => { S.powerMsg = false; }, r.ok ? 1500 : 6000);
  }
  await tickState();
}

$("rango").onchange = () => { try { localStorage.setItem("hart.rango", $("rango").value); } catch (e) {} };
$("b-scan").onclick = async () => {
  if ($("b-scan").dataset.stop) { await api("/api/stop", {}); await tickState(); return; }
  const r = await api("/api/scan", { max: +$("rango").value });
  if (!r.ok) { $("hmsg").className = "msg error"; $("hmsg").textContent = r.j.error || "no se pudo escanear"; }
  setSel(null);
  await tickState();
};
$("lista").onclick = ev => {
  const b = ev.target.closest("button[data-dir]");
  if (b) setSel(+b.dataset.dir);
};
$("b-sniff").onclick = () => { $("sn").hidden = !$("sn").hidden; $("b-sniff").classList.toggle("sel", !$("sn").hidden); renderSniff(); };
$("b-sn-on").onclick = async () => {
  const on = !(S.st && S.st.hart && S.st.hart.escucha);
  await api("/api/sniff", { on });
  await tickState();
  renderSniff();
};

async function exportar(fmtx) {
  if (S.exporting) return;
  const eqs = (S.st && S.st.hart && S.st.hart.equipos) || [];
  const st = $("exp-st");
  if (!eqs.length) { st.textContent = "No hay equipos: escanea primero."; return; }
  S.exporting = true;
  // completa los datos de cada equipo (TAG largo, rango, sensor...) antes de descargar
  const t0 = Date.now();
  for (;;) {
    const faltan = ((S.st.hart || {}).equipos || []).filter(d => !d.info);
    if (!faltan.length) break;
    if (Date.now() - t0 > 45000) { st.textContent = "Algunos equipos no completaron sus datos: se exporta lo que hay."; break; }
    st.textContent = `Leyendo los datos de ${faltan.length} equipo(s) antes de exportar…`;
    await api(`/api/device?addr=${faltan[0].dir}`);
    await sleep(800);
    await tickState();
  }
  st.textContent = "";
  S.exporting = false;
  const a = document.createElement("a");
  a.href = `/api/export?fmt=${fmtx}`;
  a.download = `inventario_hart.${fmtx}`;
  document.body.appendChild(a); a.click(); a.remove();
}
$("b-json").onclick = () => exportar("json");
$("b-csv").onclick = () => exportar("csv");

// ------------------------------------------------------------ ciclo
async function tickState() {
  const r = await api("/api/state");
  if (r.ok) { renderState(r.j); renderSniff(); }
}
async function tickDevice() {
  if (S.sel === null) return;
  if (S.dev && S.dev.dir === S.sel && S.dev.info && Date.now() - S.devTry < 30000) return;
  if (Date.now() - S.devTry < 1500) return;
  S.devTry = Date.now();
  const r = await api(`/api/device?addr=${S.sel}`);
  if (r.ok && r.j.dir === S.sel) renderDevice(r.j);
}
async function tickPv() {
  if (S.sel === null || S.exporting) return;
  const H = S.st && S.st.hart;
  if (H && (H.scan || {}).activo) return;
  const r = await api(`/api/pv?addr=${S.sel}`);
  if (r.ok && r.j.dir === S.sel) renderPv(r.j);
}
// ------------------------------------------------------------ escritura (S5)
const WR_ID = [["tag", "w-tag", "TAG"], ["descriptor", "w-descriptor", "DESCRIPTOR"], ["fecha", "w-fecha", "FECHA"],
  ["mensaje", "w-mensaje", "MENSAJE"], ["tag_largo", "w-tag_largo", "TAG LARGO"], ["ensamble", "w-ensamble", "ENSAMBLE"]];
$("w-id-btns").innerHTML = WR_ID.map(x => `<button class="btn wr-b" type="button" data-wr="${x[0]}">${x[2]}</button>`).join("");
const RIESGO = { informativo: "informativo (no mueve los 4-20 mA)", configuracion: "CAMBIA LA MEDICIÓN que ve el DCS",
  fuerza_salida: "FUERZA LA SALIDA o reinicia el equipo" };
function fillWrite(d) {
  if (!d || $("wr").dataset.dir === String(d.dir)) return;
  $("wr").dataset.dir = String(d.dir);
  const R = d.rango || {};
  $("w-tag").value = d.tag || ""; $("w-descriptor").value = d.descriptor || ""; $("w-fecha").value = d.fecha || "";
  $("w-mensaje").value = d.mensaje || ""; $("w-tag_largo").value = d.tag_largo || "";
  $("w-ensamble").value = d.ensamble !== undefined && d.ensamble !== null ? d.ensamble : "";
  $("w-lrv").value = R.lrv !== undefined ? R.lrv : ""; $("w-urv").value = R.urv !== undefined ? R.urv : "";
  $("w-unid").value = R.unidades || ""; $("w-amort").value = R.amortiguamiento_s !== undefined ? R.amortiguamiento_s : "";
  $("w-func").value = R.funcion && /ra/.test(R.funcion) ? "raiz" : "lineal";
  $("w-tagl-row").hidden = (d.identidad || {}).hart < 6;
}
function renderWriteLock() {
  const st = S.st || {}, W = st.escritura || {}, L = st.lazo || {}, d = S.dev;
  const lazo = L.modo !== "ALIMENTAR";
  $("wr-bp-box").hidden = !lazo;
  const why = !W.disponible ? "Esta placa no tiene la escritura habilitada." :
    !W.dip ? "DIP ESCRITURA apagado: no sale ninguna escritura (enciéndelo solo cuando vayas a escribir)." :
    !d || !d.info ? "Leyendo los datos del equipo…" :
    d.rango && d.rango.protegido ? "El equipo está protegido contra escritura (puente o interruptor del transmisor)." : "";
  for (const id of ["wr-lock", "s-lock", "x-lock"]) {
    const k = $(id);
    k.className = "lock" + (why ? " no" : "");
    k.textContent = why || `Listo para escribir en ${d.tag || "el equipo"} (dir ${d.dir}). Cada escritura pide confirmación.`;
  }
  // de dónde saldría la corriente real en modo automático
  const M = st.meas || {};
  const viaPlaca = L.modo === "ALIMENTAR" || (M.ok && Math.abs(M.ma) >= 3);
  const sel = $("s-med").value;
  const placa = sel === "placa" || (sel === "auto" && viaPlaca);
  $("s-medt").textContent = placa
    ? "Con la placa" + ((st.cal || {}).ma_de_fabrica ? ": SIN CALIBRAR, calibra primero la medición de mA en Ajustes." : " (calibrada).")
    : "Con tu multímetro en serie: la placa te pide cada lectura.";
}
function wrValue(campo) {
  const v = id => $(id).value.trim();
  switch (campo) {
    case "rango": return `${v("w-lrv").replace(",", ".")} ${v("w-urv").replace(",", ".")} ${v("w-unid")}`.trim();
    case "unidades": return v("w-unid");
    case "amortiguamiento": return v("w-amort").replace(",", ".");
    case "funcion": return $("w-func").value;
    case "cero": case "lrv_actual": case "urv_actual": case "ajuste_ma": case "reset": return "";
    case "corriente": return v("s-ma").replace(",", ".");
    case "prueba_lazo": return `${v("s-pts")} espera ${v("s-esp") || 5}`;
    case "direccion": return v("x-dir");
    case "crudo": return `${v("x-cmd")} ${v("x-hex")}`.trim();
  }
  const f = WR_ID.find(x => x[0] === campo);
  return f ? v(f[1]) : "";
}
const OUT_SAL = ["corriente", "prueba_lazo", "ajuste_ma"], OUT_EXP = ["direccion", "reset", "crudo"];
function wrMsg(cls, t, id) { const m = $(id || S.wrOut || "wr-msg"); m.className = "msg " + cls; m.textContent = t; }
let ovTimer = null;
function closeOv() { $("ov").hidden = true; if (ovTimer) { clearInterval(ovTimer); ovTimer = null; } }
async function wrPrepare(campo) {
  if (S.sel === null) return;
  S.wrOut = OUT_SAL.includes(campo) ? "s-msg" : OUT_EXP.includes(campo) ? "x-msg" : "wr-msg";
  S.wrOp = campo === "prueba_lazo" || campo === "ajuste_ma";
  const r = await api("/api/write/prepare", { dir: S.sel, campo, valor: wrValue(campo), bypass: $("wr-bp").checked,
    experto: $("x-on").checked, medicion: $("s-med").value });
  if (!r.ok) { wrMsg("error", r.j.error || "no se pudo preparar"); return; }
  const p = r.j.pendiente;
  if (!p) { wrMsg("error", "no quedó nada pendiente"); return; }
  $("ov-eq").textContent = `Equipo ${p.tag} (dir ${p.dir}) · cmd ${p.cmd}: ${p.comando}`;
  $("ov-a").textContent = p.antes; $("ov-d").textContent = p.despues;
  $("ov-r").textContent = "Riesgo: " + (RIESGO[p.riesgo] || p.riesgo) + (p.bypass ? " · bypass confirmado" : "");
  $("ov").hidden = false;
  S.wrToken = p.token;
  const t0 = Date.now(), left = p.vence_ms;
  const tick = () => {
    const s = Math.max(0, Math.ceil((left - (Date.now() - t0)) / 1000));
    $("ov-cd").textContent = s > 0 ? `Vence en ${s} s` : "Venció: vuelve a empezar";
    $("ov-ok").disabled = s <= 0;
  };
  tick();
  ovTimer = setInterval(tick, 500);
}
for (const id of ["wr", "sal", "exp"]) $(id).addEventListener("click", ev => {
  const b = ev.target.closest("button[data-wr]");
  if (b) wrPrepare(b.dataset.wr);
});
$("ov-x").onclick = async () => { closeOv(); await api("/api/write/cancel", {}); wrMsg("", "Cancelada: no se envió nada."); };
$("ov-ok").onclick = async () => {
  closeOv();
  const out = S.wrOut;
  const r = await api("/api/write/commit", { token: S.wrToken });
  if (!r.ok) { wrMsg("error", r.j.error || "no se envió", out); return; }
  wrMsg("", S.wrOp ? "En curso: sigue los pasos aquí arriba…" : "Enviando y releyendo…", out);
  $("op-res").innerHTML = "";
  const seq = r.j.resultado ? r.j.resultado.seq : 0;
  const t0 = Date.now();
  S.opLoop = true;
  try { await waitWrite(seq, t0, out); } finally { S.opLoop = false; }
};
async function waitWrite(seq, t0, out) {
  // una prueba de lazo o un ajuste tarda (y con el multímetro espera cada lectura): se sigue
  // preguntando mientras la placa diga que está ocupada
  while (Date.now() - t0 < 15 * 60000) {
    await sleep(400);
    const g = await api("/api/write");
    if (!g.ok) continue;
    renderOp(g.j);
    const R = g.j.resultado;
    if (R && R.seq === seq && R.terminada) {
      wrMsg(R.ok ? (R.clase === "aviso" ? "aviso" : "ok") : "error", R.texto, out);
      renderOpResult(R);
      $("op").hidden = true;
      S.devTry = 0; S.dev = null; $("wr").dataset.dir = "";    // releer los datos del equipo
      return;
    }
    if (!["operando", "enviando", "releyendo"].includes(g.j.estado) && Date.now() - t0 > 20000) break;
  }
  wrMsg("error", "No llegó el resultado: revisa 'Mensajes de la placa'.", out);
}

// ------------------------------------------------ corriente fija, prueba de lazo, ajuste (S5b)
function renderFixed(W) {
  const F = W.fija, op = !!W.operando;
  // si la página se recargó a mitad de una prueba o un ajuste, el panel se sigue llenando aquí
  if (op && !S.opLoop) api("/api/write").then(g => { if (g.ok) renderOp(g.j); });
  if (!op && !S.opLoop) $("op").hidden = true;
  $("fija").hidden = !F && !op;
  document.body.classList.toggle("fijo", !!F || op);
  if (F) {
    $("fija-t").textContent = `${F.tag || "dir " + F.dir} EN CORRIENTE FIJA ${fmt(F.ma, 3)} mA`;
    $("fija-s").textContent = F.saliendo ? "saliendo de corriente fija…" : "El DCS ve este valor.";
  } else if (op) {
    $("fija-t").textContent = "PRUEBA DE LAZO / AJUSTE EN CURSO";
    $("fija-s").textContent = "";
  }
  $("b-fija-x").textContent = op ? "INTERRUMPIR (sale de corriente fija)" : "SALIR DE CORRIENTE FIJA";
}
function renderOp(W) {
  const O = W.operacion;
  $("op").hidden = !O;
  if (!O) { S.opAsk = false; return; }
  const nom = O.tipo === "ajuste_ma" ? "Ajuste 4-20 mA" : "Prueba de lazo";
  $("op-t").textContent = `${nom} en ${O.tag} · ${O.aviso || "fijado " + fmt(O.punto_ma, 3) + " mA"}`;
  $("op-in").hidden = !O.espera_lectura;
  if (O.espera_lectura && !S.opAsk) { S.opAsk = true; $("op-ma").value = ""; $("op-ma").focus(); }
  if (!O.espera_lectura) S.opAsk = false;
}
function renderOpResult(R) {
  let h = "";
  if (R.campo === "prueba_lazo" && R.puntos) {
    h = '<table class="pts"><tr><th>Fijado</th><th>Medido</th><th>Error</th></tr>' + R.puntos.map(p =>
      `<tr><td>${fmt(p.fijado, 3)} mA</td><td>${p.ok ? fmt(p.medido, 3) + " mA" : (p.probado ? "sin medida" : "no se probó")}</td>` +
      `<td>${p.ok ? (p.error_ma >= 0 ? "+" : "") + fmt(p.error_ma, 3) : "—"}</td></tr>`).join("") + "</table>";
  } else if (R.campo === "ajuste_ma" && R.ajuste && R.ajuste.ok) {
    const A = R.ajuste;
    h = '<table class="pts"><tr><th>Punto</th><th>Antes</th><th>Después</th></tr>' +
      `<tr><td>4 mA</td><td>${fmt(A.cero_antes, 3)}</td><td>${fmt(A.cero_despues, 3)}</td></tr>` +
      `<tr><td>20 mA</td><td>${fmt(A.ganancia_antes, 3)}</td><td>${fmt(A.ganancia_despues, 3)}</td></tr></table>`;
  }
  $("op-res").innerHTML = h;
}
$("b-op-ma").onclick = async () => {
  const ma = parseFloat($("op-ma").value.replace(",", "."));
  if (!isFinite(ma)) { wrMsg("error", "Escribe la lectura en mA (p. ej. 4.012).", "s-msg"); return; }
  const r = await api("/api/write/medido", { ma });
  if (!r.ok) wrMsg("error", r.j.error || "no se pudo enviar la lectura", "s-msg");
  S.opAsk = false;
};
async function exitFixed(motivo) {
  const r = await api("/api/write/salir", { motivo });
  if (!r.ok) wrMsg("error", r.j.error || "no se pudo pedir la salida", "s-msg");
}
$("b-op-x").onclick = () => exitFixed("interrumpido desde la pagina");
$("b-fija-x").onclick = () => exitFixed("pedido desde la pagina");
$("s-med").onchange = () => renderWriteLock();
// Al ocultar o cerrar la página, la placa saca al equipo de corriente fija (CLAUDE.md §2.3)
function leaveFixed() {
  const W = (S.st || {}).escritura || {};
  if ((W.fija && !W.fija.saliendo) || W.operando) {
    try { navigator.sendBeacon("/api/write/salir", JSON.stringify({ motivo: "se oculto o cerro la pagina" })); } catch (e) {}
  }
}
document.addEventListener("visibilitychange", () => { if (document.visibilityState === "hidden") leaveFixed(); });
window.addEventListener("pagehide", leaveFixed);

// ------------------------------------------------------------ ajustes y calibración (S4)
const CAL_PASO = { midiendo_1: "midiendo el punto 1…", esperando: "", midiendo_2: "midiendo el punto 2…" };
function renderCal(c) {
  S.cal = c;
  const A = c.actual || {};
  $("cal-act").textContent = A.de_fabrica ? "Calibración de fábrica (ganancia 1, offset 0)." :
    `mA: ganancia ${fmt(A.ma_ganancia, 5)}, offset ${A.ma_offset >= 0 ? "+" : ""}${fmt(A.ma_offset, 4)} mA · ` +
    `V: ganancia ${fmt(A.v_ganancia, 5)}, offset ${A.v_offset >= 0 ? "+" : ""}${fmt(A.v_offset, 3)} V`;
  const M = c.medicion || {};
  $("cal-med").textContent = M.ok ? `La placa mide ahora: ${fmt(M.ma, 3)} mA (sin calibrar ${fmt(M.ma_crudo, 3)}) · ` +
    `${fmt(M.v, 2)} V (sin calibrar ${fmt(M.v_crudo, 2)})` : "Sin medición (ADS1115)";
  const b = $("b-cal"), x = $("b-cal-x");
  if (!c.activa) { b.textContent = "MEDIR PUNTO 1"; b.disabled = false; x.disabled = true; }
  else if (c.paso === "esperando") {
    b.textContent = "MEDIR PUNTO 2"; b.disabled = false; x.disabled = false;
    $("cal-tipo").value = c.tipo; $("cal-r1").value = c.ref1; $("cal-r2").value = c.ref2;
  } else { b.textContent = `${CAL_PASO[c.paso]} (${c.lecturas}/${c.de})`; b.disabled = true; x.disabled = false; }
  ["cal-tipo", "cal-r1", "cal-r2"].forEach(i => { $(i).disabled = !!c.activa; });
  const m = c.mensaje && c.mensaje.texto;
  const cm = $("cal-msg");
  if (m && c.mensaje.seq !== S.calSeq0) {
    cm.textContent = "[cal] " + m;
    cm.className = "msg " + (/guardada/.test(m) ? "ok" : /cancelada|no se/.test(m) ? "error" : "aviso");
  }
}
async function tickCal() {
  if (!$("aj").open) return;
  const st = S.st && S.st.cal;
  if (S.cal && st && !st.activa && !S.cal.activa && st.seq === S.calLastSeq && Date.now() - S.calT < 2000) return;
  S.calT = Date.now();
  const r = await api("/api/cal");
  if (r.ok) { renderCal(r.j); if (st) S.calLastSeq = st.seq; }
}
$("b-cal").onclick = async () => {
  const c = S.cal || {};
  let r;
  if (!c.activa) {
    const num = v => parseFloat(String(v).replace(",", "."));
    const tipo = $("cal-tipo").value, r1 = num($("cal-r1").value), r2 = num($("cal-r2").value);
    if (!isFinite(r1) || !isFinite(r2)) { $("cal-msg").className = "msg error"; $("cal-msg").textContent = "Escribe las lecturas del patrón."; return; }
    if (!confirm(`Calibrar ${tipo === "ma" ? "mA" : "V"}: el lazo debe estar AHORA en el punto 1 (${r1} ${tipo === "ma" ? "mA" : "V"} en el patrón). ¿Medir?`)) return;
    S.calSeq0 = c.mensaje ? c.mensaje.seq : 0;
    r = await api("/api/cal", { accion: "iniciar", tipo, ref1: r1, ref2: r2 });
  } else {
    if (!confirm(`Lleva el lazo al punto 2 (${c.ref2} ${c.tipo === "ma" ? "mA" : "V"} en el patrón). ¿Ya está? ¿Medir?`)) return;
    r = await api("/api/cal", { accion: "siguiente" });
  }
  if (!r.ok) { $("cal-msg").className = "msg error"; $("cal-msg").textContent = r.j.error || "no se pudo"; }
  else renderCal(r.j);
};
$("b-cal-x").onclick = async () => { const r = await api("/api/cal", { accion: "cancelar" }); if (r.ok) renderCal(r.j); };
$("b-cal-borrar").onclick = async () => {
  if (!confirm("¿Volver a la calibración de fábrica de mA y V (ganancia 1, offset 0)?")) return;
  const r = await api("/api/cal", { accion: "borrar" });
  $("cal-msg").className = "msg " + (r.ok ? "ok" : "error");
  $("cal-msg").textContent = r.ok ? "Calibración de fábrica guardada." : (r.j.error || "no se pudo");
  if (r.ok) renderCal(r.j);
};

function renderLevel(L) {
  const v = L.resultado, d = $("nivel");
  if (L.midiendo) { d.className = "msg"; d.textContent = "Midiendo…"; return; }
  if (!v) { d.textContent = ""; return; }
  d.className = "msg " + (v.pico_mvpp !== null && v.pico_mvpp < v.cd_on_mvpp ? "error" : "ok");
  d.textContent = `Portadora ${v.portadora_pct} % del tiempo · ` +
    (v.pico_mvpp !== null ? `pico ~${v.pico_mvpp} mVpp` : "sin portadora") +
    (v.piso_mvpp !== null ? ` · piso de ruido ~${v.piso_mvpp} mVpp` : "") +
    ` · umbrales ON ~${v.cd_on_mvpp} / OFF ~${v.cd_off_mvpp} mVpp`;
}
$("b-nivel").onclick = async () => {
  const r = await api("/api/level", { s: 2 });
  if (!r.ok) { $("nivel").className = "msg error"; $("nivel").textContent = r.j.error || "no se pudo"; return; }
  renderLevel({ midiendo: true });
  for (let i = 0; i < 20; i++) {
    await sleep(500);
    const g = await api("/api/level");
    if (g.ok && !g.j.midiendo) { renderLevel(g.j); return; }
  }
};

function renderSettings(a) {
  S.aj = a;
  const R = a.rangos || {};
  for (const k of ["tx_amp", "dac_centro", "cd_on", "cd_off"]) {
    const i = $("s-" + k);
    if (document.activeElement !== i) i.value = a[k];
    if (R[k]) { i.min = R[k][0]; i.max = R[k][1]; }
  }
  if (document.activeElement !== $("s-maestro")) $("s-maestro").value = a.maestro;
  if (document.activeElement !== $("s-wifi_ssid")) $("s-wifi_ssid").value = a.wifi_ssid;
  const M = a.mvpp || {}, F = a.fabrica || {};
  $("h-tx_amp").textContent = `${R.tx_amp ? R.tx_amp.join("–") : ""} cuentas · ~${M.tx_250_ohm} mVpp sobre 250 Ω · fábrica ${F.tx_amp}`;
  $("h-dac_centro").textContent = `${R.dac_centro ? R.dac_centro.join("–") : ""} · reposo del DAC ≈ 1.32 V · fábrica ${F.dac_centro}`;
  $("h-cd_on").textContent = `${R.cd_on ? R.cd_on.join("–") : ""} cuentas · ~${M.cd_on} mVpp en el lazo · fábrica ${F.cd_on}`;
  $("h-cd_off").textContent = `al menos ${R.cd_separacion} abajo de ON · ~${M.cd_off} mVpp · fábrica ${F.cd_off}`;
  const h = $("h-wifi");
  h.textContent = a.wifi_clave_de_fabrica ? "La clave es la DE FÁBRICA: cámbiala. Se aplica al reiniciar la placa."
                                          : "Clave configurada (no se muestra). Se aplica al reiniciar la placa.";
  h.style.color = a.wifi_clave_de_fabrica ? "var(--warn)" : "";
}
async function saveSettings(body) {
  const m = $("set-msg");
  const r = await api("/api/settings", body);
  if (r.ok) {
    renderSettings(r.j);
    m.className = "msg " + (r.j.guardado ? "ok" : "aviso");
    m.textContent = r.j.guardado ? "Guardado y aplicado." : "Aplicado, pero NO se pudo guardar: se pierde al reiniciar.";
  } else { m.className = "msg error"; m.textContent = r.j.error || "no se pudo guardar"; }
  return r.ok;
}
$("b-set-modem").onclick = async () => {
  const b = {};
  for (const k of ["tx_amp", "dac_centro", "cd_on", "cd_off"]) b[k] = parseInt($("s-" + k).value, 10);
  b.maestro = $("s-maestro").value;
  if (b.maestro === "primario" && (!S.aj || S.aj.maestro !== "primario") &&
      !confirm("Como maestro PRIMARIO la placa compite con el DCS/PLC por el lazo. Úsalo solo en banco o si no hay otro maestro primario conectado. ¿Continuar?")) return;
  await saveSettings(b);
};
$("b-set-wifi").onclick = async () => {
  const b = { wifi_ssid: $("s-wifi_ssid").value };
  const c = $("s-wifi_clave").value;
  if (c) b.wifi_clave = c;
  if (await saveSettings(b)) $("s-wifi_clave").value = "";
};
$("b-fabrica").onclick = async () => {
  if (!confirm("¿Volver a los ajustes de fábrica (módem, maestro y WiFi)? La calibración de mA y V no cambia.")) return;
  const r = await api("/api/settings/fabrica", {});
  if (r.ok) { renderSettings(r.j); $("set-msg").className = "msg ok"; $("set-msg").textContent = "Ajustes de fábrica."; }
};
$("aj").addEventListener("toggle", async () => {
  if (!$("aj").open) return;
  const r = await api("/api/settings");
  if (r.ok) renderSettings(r.j);
  const l = await api("/api/level");
  if (l.ok) renderLevel(l.j);
  S.calT = 0;
  await tickCal();
});

// bitácora: con la fecha y hora del teléfono (la placa no tiene reloj)
const two = n => String(n).padStart(2, "0");
const stamp = d => `${d.getFullYear()}-${two(d.getMonth() + 1)}-${two(d.getDate())} ${two(d.getHours())}:${two(d.getMinutes())}:${two(d.getSeconds())}`;
$("b-bitacora").onclick = async () => {
  const st = await api("/api/state");
  if (!st.ok) return;
  const now = Date.now(), tPlaca = st.j.t;
  let since = 0, lines = [], lost = 0;
  for (let i = 0; i < 20; i++) {
    const r = await api(`/api/log?since=${since}`);
    if (!r.ok) break;
    lost += r.j.perdidas || 0;
    lines = lines.concat(r.j.lineas || []);
    since = r.j.seq;
    if (!r.j.mas) break;
  }
  const head = [`Bitacora HART DIY ${st.j.version} (nucleo ${st.j.nucleo})`, `Descargada: ${stamp(new Date(now))} (hora del telefono)`];
  if (lost) head.push(`(${lost} lineas mas viejas ya no estaban en la placa)`);
  const body = lines.map(l => `${stamp(new Date(now - (tPlaca - l.t)))}  ${l.texto}`);
  const blob = new Blob([head.concat([""], body).join("\r\n") + "\r\n"], { type: "text/plain;charset=utf-8" });
  const a = document.createElement("a");
  const d = new Date(now);
  a.href = URL.createObjectURL(blob);
  a.download = `bitacora_hart_${d.getFullYear()}${two(d.getMonth() + 1)}${two(d.getDate())}_${two(d.getHours())}${two(d.getMinutes())}.txt`;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
};

async function loop() {
  for (;;) {
    const t = Date.now();
    await tickState();
    await tickPv();
    await tickDevice();
    await pullLog();
    await pullFrames();
    await tickCal();
    await sleep(Math.max(60, 300 - (Date.now() - t)));
  }
}
document.addEventListener("visibilitychange", () => { if (!document.hidden) S.devTry = 0; });
loop();
</script>
</body>
</html>
)HARTUI";
