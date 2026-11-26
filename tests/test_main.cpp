// test_main.cpp — Pruebas en PC del núcleo HART (sin hardware).
//   make            (o: g++ -std=c++17 -O2 -Wall ... ver Makefile)
//   ./hart_tests
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include "sim_channel.h"
#include "sim_device.h"

using namespace hart;

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; std::printf("    FALLA %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define SECTION(name) std::printf("\n== %s\n", name)

// -------------------------------------------------------------- unitarias
static void test_frame_build() {
  SECTION("Armado de tramas y checksum");
  uint8_t buf[64];
  size_t n = build_frame(buf, sizeof buf, 5, FrameType::STX, Address::polling(0, true), 0, nullptr, 0);
  const uint8_t expect[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x02, 0x80, 0x00, 0x00, 0x82};
  CHECK(n == sizeof expect && std::memcmp(buf, expect, n) == 0);
  n = build_frame(buf, sizeof buf, 5, FrameType::STX, Address::polling(0, false), 0, nullptr, 0);
  CHECK(buf[6] == 0x00 && buf[9] == 0x02);          // maestro secundario
  CHECK(build_frame(buf, 8, 5, FrameType::STX, Address::polling(0, true), 0, nullptr, 0) == 0);  // no cabe
  // Dirección larga desde cmd0
  uint8_t c0[12] = {254, 0x26, 0x06, 5, 7, 3, 12, 0x10, 0, 0x12, 0x34, 0x56};
  Address a = Address::from_cmd0(c0, 12, true);
  CHECK(a.is_long && a.b[0] == 0xA6 && a.b[1] == 0x06 && a.b[2] == 0x12 && a.b[4] == 0x56);
  n = build_frame(buf, sizeof buf, 5, FrameType::STX, a, 1, nullptr, 0);
  CHECK(buf[5] == 0x82 && n == 5 + 1 + 5 + 2 + 1);
  std::printf("    trama cmd0 corta primario: FF FF FF FF FF 02 80 00 00 82 OK\n");
}

static void test_parser() {
  SECTION("Analizador de tramas");
  FrameParser p; Frame f; uint8_t buf[64];
  uint8_t st[2] = {0, 0x40};
  uint8_t data[5] = {12, 0x44, 0x4B, 0x20, 0x00};  // kPa, 812.5
  size_t n = build_frame(buf, sizeof buf, 7, FrameType::ACK, Address::polling(3, true), 1, data, 5, st);
  bool got = false;
  for (size_t i = 0; i < n; i++) got |= p.push(buf[i], 0, f);
  CHECK(got && f.ok() && f.command == 1 && f.byte_count == 7 && f.preambles == 7);
  CHECK(f.addr.poll() == 3 && f.from_primary_master() && f.device_status() == 0x40);
  Cmd1 c1; CHECK(decode_cmd1(f.payload(), f.payload_len(), c1) && c1.units == 12 && std::fabs(c1.pv - 812.5f) < 1e-3);
  // checksum malo
  buf[n - 1] ^= 1; got = false;
  for (size_t i = 0; i < n; i++) got |= p.push(buf[i], 0, f);
  CHECK(got && !f.ok() && !f.checksum_ok);
  // error de paridad en un byte
  buf[n - 1] ^= 1; got = false;
  for (size_t i = 0; i < n; i++) got |= p.push(buf[i], i == 9 ? RX_PARITY_ERR : 0, f);
  CHECK(got && !f.ok() && f.char_errors);
  // basura antes de los preámbulos y un solo preámbulo no bastan
  const uint8_t junk[] = {0x13, 0xFF, 0x02, 0x80};
  got = false; for (uint8_t b : junk) got |= p.push(b, 0, f);
  CHECK(!got);
}

static void test_app() {
  SECTION("ASCII empaquetado, flotantes y comandos");
  uint8_t pk[6]; pack_ascii("PT-101", pk, 6);
  char s[16]; unpack_ascii(pk, 6, s); rtrim(s);
  CHECK(std::strcmp(s, "PT-101") == 0);
  pack_ascii("abcd", pk, 3);
  CHECK(pk[0] == 0x04 && pk[1] == 0x20 && pk[2] == 0xC4);
  uint8_t fb[4] = {0x40, 0x49, 0x0F, 0xDB};
  CHECK(std::fabs(be_float(fb) - 3.14159274f) < 1e-6);
  uint8_t c0[22] = {254, 0x26, 0x06, 5, 7, 3, 12, (2 << 3) | 0, 0, 0x12, 0x34, 0x56,
                    5, 4, 0x01, 0x02, 0, 0x00, 0x26, 0x00, 0x26, 1};
  Cmd0 o; CHECK(decode_cmd0(c0, 22, o));
  CHECK(o.hart_revision == 7 && o.device_id == 0x123456 && o.has_h7 && o.manufacturer() == 0x26);
  CHECK(o.expanded_device_type == 0x2606 && o.config_change_counter == 0x0102 && o.hardware_revision == 2);
  CHECK(std::strcmp(manufacturer_text(o.manufacturer()), "Rosemount") == 0);
  CHECK(std::strcmp(unit_text(12), "kPa") == 0 && std::strcmp(unit_text(32), "degC") == 0 && unit_text(200) == nullptr);
  char t[160]; device_status_text(0x48, t, sizeof t);
  CHECK(std::strstr(t, "configuracion cambiada") && std::strstr(t, "FIJA"));
  CHECK(odd_parity_bit(0xFF) == 1 && odd_parity_bit(0x01) == 0 && odd_parity_bit(0x00) == 1);
}

// --------------------------------------------------------- capa física
static bool frames_equal(const Frame& f, const uint8_t* raw, size_t n) {
  // compara contra los bytes enviados (sin preámbulos)
  size_t i = 0; while (i < n && raw[i] == 0xFF) i++;
  uint8_t body[300]; size_t k = 0;
  body[k++] = f.delimiter;
  for (int j = 0; j < f.addr.len(); j++) body[k++] = f.addr.b[j];
  body[k++] = f.command; body[k++] = f.byte_count;
  for (int j = 0; j < f.byte_count; j++) body[k++] = f.data[j];
  body[k++] = f.checksum;
  return k == n - i && std::memcmp(body, raw + i, k) == 0;
}

static void test_loopback_ideal() {
  SECTION("Modulador -> demodulador (ideal, DAC leído directo)");
  FskTx tx; FskTx::Config tc; tx.configure(tc);
  FskRx::Config rc; rc.cd_on = 30; rc.cd_off = 20;
  sim::Collector col(rc);
  uint8_t buf[64]; uint8_t data[10] = {1, 2, 3, 4, 5, 0xFF, 0x00, 0xAA, 0x55, 0x7E};
  size_t n = build_frame(buf, sizeof buf, 5, FrameType::STX, Address::polling(0, true), 0x2A, data, 10);
  std::vector<uint16_t> x(400, 102 * 16);
  tx.start(buf, n);
  while (tx.busy()) x.push_back((uint16_t)(tx.next() * 16));
  x.insert(x.end(), 400, 102 * 16);
  col.feed(x);
  CHECK(col.frames.size() == 1 && col.frames[0].ok() && frames_equal(col.frames[0], buf, n));
  std::printf("    duracion TX: %.1f ms para %zu bytes\n", tx.samples_for(n) / 38.4, n);
}

struct Case { const char* name; double vpp; sim::Impairments im; double tone_err; };

static int run_case(const Case& c, int nframes, uint64_t seed) {
  sim::Rng rng(seed);
  int ok = 0;
  for (int k = 0; k < nframes; k++) {
    uint8_t data[32]; uint8_t len = (uint8_t)(rng.u64() % 26);
    for (int i = 0; i < len; i++) data[i] = (uint8_t)rng.u64();
    uint8_t st[2] = {0, (uint8_t)rng.u64()};
    uint8_t buf[80];
    size_t n = build_frame(buf, sizeof buf, 5, FrameType::ACK, Address::polling((uint8_t)(rng.u64() % 64), true),
                           (uint8_t)rng.u64(), data, len, st);
    std::vector<double> loop; sim::append_silence(loop, 0.03);
    auto s = sim::slave_signal(buf, n, c.vpp, c.tone_err);
    loop.insert(loop.end(), s.begin(), s.end());
    sim::append_silence(loop, 0.03);
    FskRx::Config rc;
    sim::Collector col(rc);
    col.feed(sim::to_adc(loop, c.im, rng));
    for (auto& f : col.frames) if (f.ok() && frames_equal(f, buf, n)) { ok++; break; }
  }
  return ok;
}

static void test_channel() {
  SECTION("Robustez del canal (front-end + ADC simulados)");
  std::vector<Case> cases;
  auto mk = [](const char* nm, double vpp, double tone = 0) { Case c; c.name = nm; c.vpp = vpp; c.tone_err = tone; return c; };
  cases.push_back(mk("nominal 250 mVpp", 0.25));
  cases.push_back(mk("minimo de la norma 120 mVpp", 0.12));
  { Case c = mk("120 mVpp + ruido 5 mVrms en el lazo", 0.12); c.im.noise_vrms = 0.005; cases.push_back(c); }
  { Case c = mk("hum 60 Hz de 1 Vpp", 0.25); c.im.hum_vpp = 1.0; cases.push_back(c); }
  { Case c = mk("hum 50 Hz de 1 Vpp", 0.25); c.im.hum_vpp = 1.0; c.im.hum_hz = 50; cases.push_back(c); }
  { Case c = mk("reloj ADC +2 %", 0.25); c.im.fs_err = 0.02; cases.push_back(c); }
  { Case c = mk("reloj ADC -2 %", 0.25); c.im.fs_err = -0.02; cases.push_back(c); }
  cases.push_back(mk("transmisor +1 % (limite norma)", 0.25, 0.01));
  cases.push_back(mk("transmisor -1 % (limite norma)", 0.25, -0.01));
  { Case c = mk("cable largo (polo 2 kHz)", 0.25); c.im.tilt_hz = 2000; cases.push_back(c); }
  { Case c = mk("ruido ADC 20 cuentas rms", 0.25); c.im.adc_noise_counts = 20; cases.push_back(c); }
  { Case c = mk("combinado 150 mVpp+hum+reloj+tonos+ruido", 0.15, -0.01);
    c.im.hum_vpp = 0.5; c.im.fs_err = 0.015; c.im.noise_vrms = 0.003; c.im.adc_noise_counts = 10; cases.push_back(c); }
  { Case c = mk("señal grande 1 Vpp (lazo 1 kohm)", 1.0); cases.push_back(c); }
  const int N = 100;
  uint64_t seed = 1;
  for (auto& c : cases) {
    int ok = run_case(c, N, seed++);
    std::printf("    %-44s %3d/%d tramas OK\n", c.name, ok, N);
    CHECK(ok == N);
  }
}

static void test_carrier_detect() {
  SECTION("Deteccion de portadora (norma: >=120 mVpp si, <=80 mVpp no)");
  for (double vpp : {0.06, 0.08, 0.10, 0.12}) {
    sim::Rng rng(77);
    uint8_t buf[40]; uint8_t st[2] = {0, 0}; uint8_t d[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    size_t n = build_frame(buf, sizeof buf, 5, FrameType::ACK, Address::polling(0, true), 3, d, 8, st);
    std::vector<double> loop; sim::append_silence(loop, 0.03);
    auto s = sim::slave_signal(buf, n, vpp); loop.insert(loop.end(), s.begin(), s.end());
    sim::append_silence(loop, 0.03);
    sim::Impairments im; FskRx::Config rc; sim::Collector col(rc);
    col.feed(sim::to_adc(loop, im, rng));
    bool cd = col.rx.carrier_on_count > 0;
    std::printf("    %4.0f mVpp: portadora %s, tramas %zu\n", vpp * 1000, cd ? "SI" : "no", col.frames.size());
    if (vpp <= 0.08) CHECK(!cd);
    if (vpp >= 0.12) CHECK(cd && col.frames.size() == 1 && col.frames[0].ok());
  }
}

// ------------------------------------- transacción completa maestro <-> equipo
struct Master {
  FskTx tx; std::vector<double> loop; sim::Rng rng{2024}; sim::Impairments im;
  sim::Device dev; uint8_t preambles = 5; bool primary = false;
  Master() { FskTx::Config c; tx.configure(c); }

  // Envía una petición y devuelve la respuesta (y el eco propio, si se decodificó)
  bool transact(const Address& a, uint8_t cmd, Frame& resp, bool* echo_ok = nullptr,
                const uint8_t* data = nullptr, uint8_t len = 0) {
    uint8_t req[80];
    size_t n = build_frame(req, sizeof req, preambles, FrameType::STX, a, cmd, data, len);
    std::vector<double> lp; sim::append_silence(lp, 0.02);
    auto m = sim::master_signal(tx, req, n); lp.insert(lp.end(), m.begin(), m.end());
    // El "equipo" escucha el lazo (en mV, a 38.4 kHz) y responde tras 30 ms
    FskRx::Config dc; dc.cd_on = 40; dc.cd_off = 30;   // mV pico
    sim::Collector dcol(dc);
    std::vector<uint16_t> dev_in;
    for (size_t i = 0; i < m.size(); i += 10) dev_in.push_back((uint16_t)(1000 + 1000.0 * m[i]));
    for (int i = 0; i < 2000; i++) dev_in.push_back(1000);
    dcol.feed(dev_in);
    if (dcol.frames.size() == 1) {
      uint8_t rbuf[80];
      size_t rn = dev.respond(dcol.frames[0], rbuf, sizeof rbuf);
      if (rn) {
        sim::append_silence(lp, 0.03);
        auto s = sim::slave_signal(rbuf, rn, 0.25);
        lp.insert(lp.end(), s.begin(), s.end());
      }
    }
    sim::append_silence(lp, 0.03);
    FskRx::Config rc; sim::Collector col(rc);
    col.feed(sim::to_adc(lp, im, rng));
    bool got = false;
    for (auto& f : col.frames) {
      if (f.is_request() && echo_ok) *echo_ok = f.ok() && frames_equal(f, req, n);
      if (f.is_response() && f.ok() && f.command == cmd) { resp = f; got = true; }
    }
    return got;
  }
};

static void test_transaction() {
  SECTION("Transaccion completa: maestro (ESP32 simulado) <-> transmisor simulado");
  Master m; m.im.hum_vpp = 0.3; m.im.noise_vrms = 0.002; m.im.fs_err = 0.01;
  Frame r; bool echo = false;
  // 1) Encuesta en dirección 0 con comando 0
  CHECK(m.transact(Address::polling(0, m.primary), CMD_READ_UNIQUE_ID, r, &echo));
  CHECK(echo);
  Cmd0 c0; CHECK(decode_cmd0(r.payload(), r.payload_len(), c0));
  std::printf("    cmd0: fabricante 0x%02X (%s), tipo 0x%04X, HART %u, ID %06X, preambulos %u\n",
              c0.manufacturer(), manufacturer_text(c0.manufacturer()), c0.expanded_device_type,
              c0.hart_revision, (unsigned)c0.device_id, c0.min_preambles_m2s);
  CHECK(c0.device_id == 0x123456 && c0.hart_revision == 7);
  Address la = Address::from_cmd0(r.payload(), r.payload_len(), m.primary);
  // 2) Comandos con dirección larga
  Cmd13 c13; CHECK(m.transact(la, CMD_READ_TAG_DESC_DATE, r) && decode_cmd13(r.payload(), r.payload_len(), c13));
  std::printf("    cmd13: TAG='%s' DESC='%s' fecha %02u/%02u/%u\n", c13.tag, c13.descriptor, c13.day, c13.month, c13.year);
  CHECK(std::strcmp(c13.tag, "PT-101") == 0 && std::strcmp(c13.descriptor, "PRESION VAPOR") == 0 && c13.year == 2026);
  Cmd15 c15; CHECK(m.transact(la, CMD_READ_DEVICE_INFO, r) && decode_cmd15(r.payload(), r.payload_len(), c15));
  std::printf("    cmd15: rango %.1f .. %.1f %s, amortiguamiento %.2f s, transf. %s\n",
              c15.lrv, c15.urv, unit_text(c15.range_units), c15.damping_s, transfer_function_text(c15.transfer_fn));
  CHECK(c15.urv == 1000.0f && c15.lrv == 0.0f && c15.range_units == 12);
  Cmd3 c3; CHECK(m.transact(la, CMD_READ_DYNAMIC_VARS, r) && decode_cmd3(r.payload(), r.payload_len(), c3));
  std::printf("    cmd3: %.3f mA | PV %.2f %s | SV %.2f %s\n", c3.current_ma, c3.value[0], unit_text(c3.units[0]),
              c3.value[1], unit_text(c3.units[1]));
  CHECK(c3.n_vars == 2 && std::fabs(c3.value[0] - 812.5f) < 1e-3 && std::fabs(c3.current_ma - 17.0f) < 1e-4);
  Cmd20 c20; CHECK(m.transact(la, CMD_READ_LONG_TAG, r) && decode_cmd20(r.payload(), r.payload_len(), c20));
  std::printf("    cmd20: tag largo='%s'\n", c20.long_tag);
  Cmd12 c12; CHECK(m.transact(la, CMD_READ_MESSAGE, r) && decode_cmd12(r.payload(), r.payload_len(), c12));
  std::printf("    cmd12: mensaje='%s'\n", c12.message);
  // 3) Dirección equivocada: no debe haber respuesta
  CHECK(!m.transact(Address::polling(5, m.primary), CMD_READ_PV, r));
  // 4) Comando no implementado -> código 64 (el 48 ya lo implementa el equipo simulado; el 50 no)
  CHECK(m.transact(la, 50, r) && r.response_code() == 64);
  std::printf("    cmd50 en equipo simulado: '%s'\n", response_code_text(r.response_code()));
}

// ------------------------------------------------------------ escritura HART
static void test_write_builders() {
  SECTION("Escritura: armado de peticiones (bytes exactos)");
  WriteRequest r;
  // cmd 35: unidades, URV, LRV (flotantes big-endian)
  CHECK(req_write_range(12, 1000.0f, 0.0f, r) && r.cmd == 35 && r.len == 9 && r.data[0] == 12);
  const uint8_t urv1000[4] = {0x44, 0x7A, 0x00, 0x00};
  CHECK(std::memcmp(r.data + 1, urv1000, 4) == 0 && be_float(r.data + 5) == 0.0f);
  CHECK(!req_write_range(12, 5.0f, 5.0f, r));                 // URV == LRV: inválido
  // cmd 40: 4 mA = 0x40800000 ; 0 = salir ; fuera de rango
  CHECK(req_fixed_current(4.0f, r) && r.data[0] == 0x40 && r.data[1] == 0x80 && r.len == 4);
  CHECK(req_fixed_current(0.0f, r) && be_float(r.data) == 0.0f);
  CHECK(!req_fixed_current(2.0f, r) && !req_fixed_current(30.0f, r));
  // cmd 45/46: solo valores cercanos al punto
  CHECK(req_trim_current(false, 4.012f, r) && r.cmd == 45 && !req_trim_current(false, 12.0f, r));
  CHECK(req_trim_current(true, 19.98f, r) && r.cmd == 46 && !req_trim_current(true, 4.0f, r));
  // cmd 18 con acentos y minúsculas -> ASCII empaquetado
  CHECK(req_write_tag_desc_date("pt-102", "Presión línea ñ", 24, 11, 2026, r));
  char t[9], d[17]; unpack_ascii(r.data, 6, t); unpack_ascii(r.data + 6, 12, d); rtrim(t); rtrim(d);
  CHECK(std::strcmp(t, "PT-102") == 0 && std::strcmp(d, "PRESION LINEA N") == 0);
  CHECK(r.len == 21 && r.data[18] == 24 && r.data[19] == 11 && r.data[20] == 126);
  std::printf("    cmd18 'Presión línea ñ' -> '%s'\n", d);
  CHECK(!req_write_tag_desc_date("TAG-DEMASIADO-LARGO", "X", 1, 1, 2026, r));
  CHECK(!req_write_tag_desc_date("PT€1", "X", 1, 1, 2026, r));   // '€' no es representable
  // cmd 22: Latin-1 con relleno NUL
  CHECK(req_write_long_tag("Válvula FV-12", r) && r.len == 32 && r.data[1] == 0xE1 && r.data[13] == 0);
  // cmd 6 depende de la revisión HART
  CHECK(req_write_polling_address(0, 7, true, r) && r.len == 2 && r.data[1] == 1);
  CHECK(req_write_polling_address(3, 5, false, r) && r.len == 1 && !req_write_polling_address(20, 5, false, r));
  // cmd 38: HART 7 lleva el contador de cambios
  CHECK(req_reset_config_flag(7, 0x0108, r) && r.len == 2 && r.data[0] == 0x01 && r.data[1] == 0x08);
  CHECK(req_reset_config_flag(5, 0, r) && r.len == 0);
  CHECK(req_no_data(43, r) && r.len == 0 && !req_no_data(35, r));
  CHECK(is_write_command(35) && is_write_command(200) && !is_write_command(3) && !is_write_command(48));
  // CLAUDE.md §2.1: lo que no es una lectura conocida es escritura. 39 (grabar EEPROM),
  // 71 (bloquear equipo), 109 (control de burst), 31 (comando extendido de HART 7, puede
  // llevar cualquier comando de 16 bits) y los reservados 254/255 NO son lecturas.
  CHECK(is_write_command(39) && is_write_command(71) && is_write_command(109) && is_write_command(31));
  CHECK(is_write_command(254) && is_write_command(255) && is_write_command(4) && is_write_command(127));
  CHECK(is_read_command(0) && is_read_command(3) && is_read_command(11) && is_read_command(48) &&
        is_read_command(76) && is_read_command(105) && is_read_command(115));
  CHECK(is_known_write_command(35) && is_known_write_command(6) && !is_known_write_command(39) &&
        !is_known_write_command(200) && !is_known_write_command(3));
  {  // los 256 comandos: cada uno es lectura O escritura, nunca las dos; 34 lecturas
    int reads = 0; bool partition = true, known_ok = true;
    for (int i = 0; i < 256; i++) {
      uint8_t c = (uint8_t)i;
      reads += is_read_command(c);
      if (is_read_command(c) == is_write_command(c)) partition = false;
      if (is_known_write_command(c) && is_read_command(c)) known_ok = false;   // ninguna escritura en la lista
    }
    CHECK(partition && known_ok && reads == 34);
  }
  CHECK(classify_rc(35, 14) == RcClass::WARNING && classify_rc(35, 11) == RcClass::ERROR &&
        classify_rc(40, 32) == RcClass::BUSY && classify_rc(40, 0x88) == RcClass::COMM_ERROR);
  std::printf("    cmd35 rc11 -> '%s'\n", write_rc_text(35, 11));
}

static GuardContext bench_ctx() {
  GuardContext c; c.compiled_in = true; c.switch_on = true; c.identified = true;
  c.device_id = 0x123456; c.hart_rev = 7; c.loop_mode = LoopMode::ALIMENTAR;
  return c;
}

static void test_guard() {
  SECTION("Escritura: candados y confirmacion en 2 pasos");
  WriteRequest tag, rng, fix, poll, dev;
  req_write_tag_desc_date("PT-1", "X", 1, 1, 2026, tag);
  req_write_range(12, 100.0f, 0.0f, rng);
  req_fixed_current(12.0f, fix);
  req_write_polling_address(1, 7, true, poll);
  dev.cmd = 200; dev.len = 2;
  GuardContext c = bench_ctx();
  CHECK(check_write(rng, c) == GuardResult::OK);
  GuardContext k = c; k.compiled_in = false;  CHECK(check_write(rng, k) == GuardResult::DISABLED_AT_BUILD);
  k = c; k.switch_on = false;                 CHECK(check_write(rng, k) == GuardResult::SWITCH_OFF);
  k = c; k.identified = false;                CHECK(check_write(rng, k) == GuardResult::NOT_IDENTIFIED);
  k = c; k.write_protect = 1;                 CHECK(check_write(tag, k) == GuardResult::WRITE_PROTECTED);
  // Lazo vivo: el TAG pasa; rango y corriente fija piden "lazo en manual"
  k = c; k.loop_mode = LoopMode::LAZO;
  CHECK(check_write(tag, k) == GuardResult::OK);
  CHECK(check_write(rng, k) == GuardResult::NEEDS_LOOP_ACK && check_write(fix, k) == GuardResult::NEEDS_LOOP_ACK);
  k.loop_ack = true; CHECK(check_write(fix, k) == GuardResult::OK);
  // Alto riesgo: dirección de sondeo y específicos piden modo experto
  CHECK(check_write(poll, c) == GuardResult::NEEDS_EXPERT && check_write(dev, c) == GuardResult::NEEDS_EXPERT);
  k = c; k.expert = true; CHECK(check_write(poll, k) == GuardResult::OK);
  WriteRequest r38; req_reset_config_flag(7, 7, r38);
  CHECK(check_write(r38, c) == GuardResult::SECONDARY_NO_CMD38);
  WriteRequest bad = rng; bad.len = 5; CHECK(check_write(bad, c) == GuardResult::BAD_ARGUMENT);
  WriteRequest rd; rd.cmd = 3; CHECK(check_write(rd, c) == GuardResult::NOT_A_WRITE);
  // Un comando desconocido (aquí 39, grabar EEPROM) es escritura de alto riesgo: pasa por
  // todos los candados, pide modo experto y, en lazo vivo, "lazo en manual"
  WriteRequest unk; unk.cmd = 39; unk.len = 0;
  CHECK(check_write(unk, c) == GuardResult::NEEDS_EXPERT);
  k = c; k.switch_on = false; CHECK(check_write(unk, k) == GuardResult::SWITCH_OFF);
  k = c; k.expert = true; CHECK(check_write(unk, k) == GuardResult::OK);
  k.loop_mode = LoopMode::LAZO; CHECK(check_write(unk, k) == GuardResult::NEEDS_LOOP_ACK);
  k.loop_ack = true; CHECK(check_write(unk, k) == GuardResult::OK);
  WriteRequest u255; u255.cmd = 255; CHECK(check_write(u255, c) == GuardResult::NEEDS_EXPERT);
  { WriteSession su; uint16_t t = 0;
    CHECK(su.prepare(unk, c, 1000, t) == GuardResult::NEEDS_EXPERT && !su.pending()); }
  // Sesión
  WriteSession s; uint16_t tok = 0; WriteRequest out;
  CHECK(s.prepare(rng, c, 1000, tok) == GuardResult::OK && s.pending() && tok != 0);
  CHECK(s.commit((uint16_t)(tok + 1), c, 2000, out) == GuardResult::TOKEN_MISMATCH && s.pending());
  CHECK(s.commit(tok, c, 2000, out) == GuardResult::OK && out.cmd == 35 && !s.pending());
  CHECK(s.commit(tok, c, 2100, out) == GuardResult::NO_PENDING);
  s.prepare(rng, c, 1000, tok); CHECK(s.commit(tok, c, 1000 + 31000, out) == GuardResult::EXPIRED);
  s.prepare(rng, c, 1000, tok); k = c; k.device_id = 0x999999;
  CHECK(s.commit(tok, k, 2000, out) == GuardResult::DEVICE_CHANGED);
  s.prepare(rng, c, 1000, tok); k = c; k.switch_on = false;          // apagaron el interruptor
  CHECK(s.commit(tok, k, 2000, out) == GuardResult::SWITCH_OFF);
  FixedCurrentWatchdog w(300000); w.entered(0);
  CHECK(!w.must_exit(299999) && w.must_exit(300000));
  w.activity(250000); CHECK(!w.must_exit(500000) && w.must_exit(550000));
}

// Maestro con escritura protegida por el guardia (como lo hará el firmware)
struct WriteMaster : Master {
  Address la; GuardContext ctx; bool identified = false;
  bool identify() {
    Frame r;
    if (!transact(Address::polling(0, primary), CMD_READ_UNIQUE_ID, r)) return false;
    Cmd0 c0; if (!decode_cmd0(r.payload(), r.payload_len(), c0)) return false;
    la = Address::from_cmd0(r.payload(), r.payload_len(), primary);
    Cmd15 c15;
    if (!transact(la, CMD_READ_DEVICE_INFO, r) || !decode_cmd15(r.payload(), r.payload_len(), c15)) return false;
    ctx = bench_ctx(); ctx.device_id = c0.device_id; ctx.hart_rev = c0.hart_revision;
    ctx.write_protect = c15.write_protect; ctx.primary_master = primary;
    return identified = true;
  }
  // Escritura completa: guardia -> sesión de 2 pasos -> transacción -> verificación del eco
  GuardResult write(const WriteRequest& q, Frame& r, bool& sent, uint32_t now = 1000) {
    sent = false;
    WriteSession s; uint16_t tok; WriteRequest out;
    GuardResult g = s.prepare(q, ctx, now, tok);
    if (g != GuardResult::OK) return g;
    g = s.commit(tok, ctx, now + 500, out);
    if (g != GuardResult::OK) return g;
    sent = transact(la, out.cmd, r, nullptr, out.data, out.len);
    return GuardResult::OK;
  }
};

static void test_write_transactions() {
  SECTION("Escritura por el canal FSK simulado (con ruido) y lectura de verificacion");
  WriteMaster m; m.im.hum_vpp = 0.3; m.im.noise_vrms = 0.002; m.im.fs_err = 0.01;
  CHECK(m.identify());
  Frame r; bool sent; WriteRequest q;
  // TAG/descriptor/fecha
  req_write_tag_desc_date("PT-102", "Vapor línea 3", 24, 11, 2026, q);
  CHECK(m.write(q, r, sent) == GuardResult::OK && sent && r.response_code() == 0);
  CHECK(echo_matches(q, r.payload(), r.payload_len()) && (r.device_status() & 0x40));
  Cmd13 c13; CHECK(m.transact(m.la, CMD_READ_TAG_DESC_DATE, r) && decode_cmd13(r.payload(), r.payload_len(), c13));
  CHECK(std::strcmp(c13.tag, "PT-102") == 0 && std::strcmp(c13.descriptor, "VAPOR LINEA 3") == 0 && c13.day == 24);
  std::printf("    cmd18 escrito y releido: TAG='%s' DESC='%s'\n", c13.tag, c13.descriptor);
  // Rango y amortiguamiento
  req_write_range(12, 1600.0f, -50.0f, q);
  CHECK(m.write(q, r, sent) == GuardResult::OK && sent && r.response_code() == 0 && echo_matches(q, r.payload(), r.payload_len()));
  req_write_damping(0.8f, q);
  CHECK(m.write(q, r, sent) == GuardResult::OK && sent && r.response_code() == 0);
  Cmd15 c15; CHECK(m.transact(m.la, CMD_READ_DEVICE_INFO, r) && decode_cmd15(r.payload(), r.payload_len(), c15));
  CHECK(c15.urv == 1600.0f && c15.lrv == -50.0f && std::fabs(c15.damping_s - 0.8f) < 1e-6f);
  std::printf("    cmd35/34 escritos y releidos: %.1f .. %.1f kPa, %.2f s\n", c15.lrv, c15.urv, c15.damping_s);
  // Errores del equipo: URV fuera del sensor -> rc 11, sin datos; span chico -> aviso 14
  req_write_range(12, 5000.0f, 0.0f, q);
  CHECK(m.write(q, r, sent) == GuardResult::OK && sent && r.response_code() == 11 && r.payload_len() == 0);
  CHECK(classify_rc(35, r.response_code()) == RcClass::ERROR);
  req_write_range(12, 105.0f, 100.0f, q);
  CHECK(m.write(q, r, sent) == GuardResult::OK && sent && classify_rc(35, r.response_code()) == RcClass::WARNING);
  std::printf("    URV 5000 -> rc %u '%s'\n", 11, write_rc_text(35, 11));
  // Amortiguamiento 100 s: el equipo lo deja en 32 s (aviso 8) y el eco trae el valor real
  req_write_damping(100.0f, q);
  CHECK(m.write(q, r, sent) == GuardResult::OK && sent && r.response_code() == 8 && be_float(r.payload()) == 32.0f);
  // Corriente fija sin ack en lazo vivo: el guardia no deja salir nada
  int before = m.dev.writes_seen;
  m.ctx.loop_mode = LoopMode::LAZO; req_fixed_current(12.0f, q);
  CHECK(m.write(q, r, sent) == GuardResult::NEEDS_LOOP_ACK && !sent && m.dev.writes_seen == before);
  m.ctx.loop_mode = LoopMode::ALIMENTAR;
  // Equipo protegido contra escritura: cmd 15 lo reporta y el guardia bloquea
  m.dev.write_protect = 1; CHECK(m.identify() && m.ctx.write_protect == 1);
  req_write_damping(1.0f, q);
  CHECK(m.write(q, r, sent) == GuardResult::WRITE_PROTECTED && !sent);
  // ...y si alguien se saltara el guardia, el equipo respondería 7
  CHECK(m.transact(m.la, q.cmd, r, nullptr, q.data, q.len) && r.response_code() == 7);
  m.dev.write_protect = 0;
}

// Ajuste 4-20 mA de punta a punta por el canal FSK simulado
struct SimTrimIO : TrimIO {
  WriteMaster& m; sim::Rng rng{7}; int transactions = 0; float meas_noise_ua = 0.5f;
  explicit SimTrimIO(WriteMaster& mm) : m(mm) {}
  bool transact(const WriteRequest& q, Frame& r) override {
    if (check_write(q, m.ctx) != GuardResult::OK) return false;
    transactions++;
    return m.transact(m.la, q.cmd, r, nullptr, q.data, q.len);
  }
  bool measure_ma(float& ma) override { ma = m.dev.actual_ma() + (float)(rng.gauss() * meas_noise_ua * 1e-3); return true; }
  void wait_ms(uint32_t) override {}
};

static void test_trim() {
  SECTION("Ajuste asistido 4-20 mA (cmd 40/45/46) contra transmisor con error de DAC");
  WriteMaster m; m.im.noise_vrms = 0.002; CHECK(m.identify());
  SimTrimIO io(m);
  float e4 = m.dev.dac_a * 4.0f + m.dev.dac_b, e20 = m.dev.dac_a * 20.0f + m.dev.dac_b;
  TrimResult t = run_current_trim(io);
  std::printf("    antes: 4 mA -> %.4f, 20 mA -> %.4f | despues: %.4f / %.4f mA (%d transacciones)\n",
              t.zero_before, t.gain_before, t.zero_after, t.gain_after, io.transactions);
  // el punto de 20 mA se mide después de corregir el cero, por eso no es exactamente e20
  CHECK(std::fabs(t.zero_before - e4) < 0.002f && std::fabs(t.gain_before - 20.0f) > 0.02f && e20 > 20.05f);
  CHECK(t.ok && std::fabs(t.zero_after - 4.0f) <= 0.002f && std::fabs(t.gain_after - 20.0f) <= 0.002f);
  CHECK(!m.dev.fixed);                                       // nunca se queda en corriente fija
  // El equipo quedó ajustado de verdad
  m.dev.fixed = true; m.dev.fixed_level = 12.0f;
  CHECK(std::fabs(m.dev.actual_ma() - 12.0f) < 0.003f);
  m.dev.fixed = false;
  // Prueba de lazo 4/12/20 mA
  const float pts[3] = {4.0f, 12.0f, 20.0f}; LoopCheckPoint res[3];
  CHECK(run_loop_check(io, pts, 3, res) && !m.dev.fixed);
  CHECK(std::fabs(res[1].measured_ma - 12.0f) < 0.003f);
  // Medición incoherente (el lazo no pasa por el shunt): aborta y sale de corriente fija
  struct NoLoop : SimTrimIO { using SimTrimIO::SimTrimIO; bool measure_ma(float& ma) override { ma = 0.0f; return true; } } bad(m);
  TrimResult tb = run_current_trim(bad);
  CHECK(!tb.ok && tb.error && !m.dev.fixed);
  std::printf("    sin corriente por el shunt -> '%s'\n", tb.error);
}

// -------------------------------------------------- alimentación del lazo
struct SimLoopIO : LoopPowerIO {
  bool relay = false, armed = true, supply = true, live_loop = false, transmitter = true, shorted = false;
  bool four_wire = false;   // transmisor de 4 hilos con salida activa + JP2 (K1 abierto)
  float tx_ma = 12.0f, vsup = 23.5f;
  void set_relay(bool on) override { relay = on; }
  bool measure(LoopMeasurement& m) override {
    m.ok = true;
    bool closed = relay && armed;
    if (!closed && four_wire) { m.loop_ma = tx_ma; m.terminal_v = tx_ma * 1e-3f * 250.0f; return true; }
    if (!closed) { m.loop_ma = 0; m.terminal_v = live_loop ? 18.7f : 0.0f; return true; }
    if (!supply) { m.loop_ma = 0; m.terminal_v = 0; return true; }
    if (shorted) { m.loop_ma = 31.0f; m.terminal_v = 0.1f; return true; }
    if (!transmitter) { m.loop_ma = 0; m.terminal_v = vsup - 0.7f; return true; }
    m.loop_ma = tx_ma; m.terminal_v = vsup - 0.7f - tx_ma * 1e-3f * (250.0f + 45.0f);
    return true;
  }
};

static void test_loop_power() {
  SECTION("Modos LAZO / ALIMENTAR con enclavamiento");
  SimLoopIO io; LoopPower lp(io);
  // 1) Lazo vivo conectado: se niega a alimentar
  io.live_loop = true;
  CHECK(lp.request_power(0) == LoopEvent::LIVE_LOOP_DETECTED && !io.relay && lp.mode() == LoopMode::LAZO);
  std::printf("    lazo vivo: '%s'\n", loop_event_text(LoopEvent::LIVE_LOOP_DETECTED));
  // 2) Banco: alimenta y reporta
  io.live_loop = false;
  CHECK(lp.request_power(1000) == LoopEvent::NONE && io.relay);
  CHECK(lp.poll(1100) == LoopEvent::NONE && lp.poll(1400) == LoopEvent::POWER_ON && lp.mode() == LoopMode::ALIMENTAR);
  CHECK(std::fabs(lp.last().loop_ma - 12.0f) < 1e-3f && lp.last().terminal_v > 18.0f);
  // 3) Corto: el limitador da ~31 mA; tras 0.5 s se abre K1
  io.shorted = true;
  CHECK(lp.poll(2000) == LoopEvent::NONE && lp.poll(2300) == LoopEvent::NONE);
  CHECK(lp.poll(2600) == LoopEvent::OVERCURRENT && !io.relay && lp.mode() == LoopMode::LAZO);
  io.shorted = false;
  // 4) Interruptor ARMAR 24V apagado: K1 no cierra -> se detecta y se apaga
  io.armed = false;
  CHECK(lp.request_power(3000) == LoopEvent::NONE && lp.poll(3400) == LoopEvent::NO_SUPPLY_OR_NOT_ARMED && !io.relay);
  io.armed = true;
  // 5) Sin transmisor conectado: queda alimentado con aviso de circuito abierto
  io.transmitter = false;
  CHECK(lp.request_power(4000) == LoopEvent::NONE && lp.poll(4400) == LoopEvent::OPEN_CIRCUIT && io.relay);
  io.transmitter = true; io.tx_ma = 20.0f; io.vsup = 13.0f;      // fuente externa baja
  CHECK(lp.poll(4500) == LoopEvent::LOW_TERMINAL_VOLTAGE);
  // 6) Volver a modo LAZO
  CHECK(lp.request_parallel() == LoopEvent::POWER_OFF && !io.relay);
  // 6b) Transmisor de 4 hilos (JP2) a 4 mA: solo 1 V en bornes, pero hay corriente -> no alimentar
  io.four_wire = true; io.tx_ma = 4.0f;
  CHECK(lp.request_power(6000) == LoopEvent::ACTIVE_SOURCE_DETECTED && !io.relay && lp.mode() == LoopMode::LAZO);
  // 6c) El mismo transmisor a 12 y 20 mA: 3 y 5 V en bornes (I x 250 ohm) superan live_v, pero
  //     la causa es la corriente por el shunt: el mensaje debe ser el de fuente activa / JP2
  io.tx_ma = 12.0f;
  CHECK(lp.request_power(6100) == LoopEvent::ACTIVE_SOURCE_DETECTED && !io.relay);
  io.tx_ma = 20.0f;
  CHECK(lp.request_power(6200) == LoopEvent::ACTIVE_SOURCE_DETECTED && !io.relay);
  io.four_wire = false; io.tx_ma = 12.0f; io.vsup = 23.5f;
  // 7) Sin medición no se alimenta
  struct NoAds : SimLoopIO { bool measure(LoopMeasurement& m) override { m.ok = false; return false; } } na;
  LoopPower lp2(na); CHECK(lp2.request_power(0) == LoopEvent::MEAS_FAIL && !na.relay);
  // Escalas del ADS1115
  MeasCal c;
  CHECK(std::fabs(shunt_counts_to_ma(12800, 0.256f, c) - 10.0f) < 1e-4f);     // 0.1 V / 10 Ω
  CHECK(std::fabs(terminal_counts_to_v(8192, 2.048f, c) - 24.576f) < 1e-3f); // 0.512 V * 48
  float g, o; CHECK(two_point_cal(4.010f, 4.000f, 20.050f, 20.000f, g, o));
  CHECK(std::fabs(4.010f * g + o - 4.0f) < 1e-5f && std::fabs(20.050f * g + o - 20.0f) < 1e-5f);
}

int main() {
  std::printf("Pruebas del nucleo HART DIY v%s\n", HART_CORE_VERSION);
  test_frame_build();
  test_parser();
  test_app();
  test_loopback_ideal();
  test_carrier_detect();
  test_channel();
  test_transaction();
  test_write_builders();
  test_guard();
  test_write_transactions();
  test_trim();
  test_loop_power();
  std::printf("\nRESULTADO: %d verificaciones OK, %d fallas\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
