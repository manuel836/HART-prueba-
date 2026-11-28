// core_selftest.cpp — ver core_selftest.h
#include "core_selftest.h"
#include "../../config.h"
#include "../hart/hart.h"

namespace app {

namespace {
struct Ctx {
  hart::FrameParser parser;
  hart::Frame frame;
  hal::Console* con = nullptr;
  int frames = 0;
};
}  // namespace

CoreSelftest core_selftest(hal::Console& con, uint32_t (*micros_fn)()) {
  CoreSelftest r;
  static Ctx c;                      // estático: no se lleva la pila de la tarea
  c = Ctx();
  c.con = &con;
  static hart::FskTx tx;
  static hart::FskRx rx;
  hart::FskTx::Config tc;
  tc.fs_hz = HART_DAC_FS_HZ;
  tc.center = HART_DAC_CENTER;
  tc.amplitude = HART_DAC_AMPLITUDE;
  tx.configure(tc);
  hart::FskRx::Config rc;
  rc.fs_in_hz = HART_ADC_FS_HZ;
  rc.decim = HART_RX_DECIM;
  rc.cd_on = 30;                     // la señal en memoria no pasa por el front-end
  rc.cd_off = 20;
  if (!rx.configure(rc)) {
    con.write("ERROR: configuracion del demodulador\n");
    return r;
  }
  rx.reset();
  rx.set_callbacks(
      [](void* ctx, uint8_t b, uint8_t fl) {
        Ctx& k = *static_cast<Ctx*>(ctx);
        if (k.parser.push(b, fl, k.frame)) {
          static char txt[600];
          hart::describe_frame(k.frame, txt, sizeof txt);
          k.con->printf("  trama: %s\n", txt);
          k.frames++;
        }
      },
      [](void* ctx, bool on) { if (!on) static_cast<Ctx*>(ctx)->parser.carrier_lost(); }, &c);

  // Trama de prueba: comando 0 a la dirección de sondeo 0 (como la manda el maestro)
  static uint8_t req[32];
  size_t n = hart::build_frame(req, sizeof req, HART_DEFAULT_PREAMBLES, hart::FrameType::STX,
                               hart::Address::polling(0, HART_PRIMARY_MASTER), hart::CMD_READ_UNIQUE_ID, nullptr, 0);
  con.write("Trama cmd 0: ");
  for (size_t i = 0; i < n; i++) con.printf("%02X ", req[i]);
  con.write("\n");

  // Lazo en memoria: DAC (8 bits) -> "ADC" (12 bits) -> demodulador
  tx.start(req, n);
  for (int i = 0; i < 400; i++) rx.push((float)(HART_DAC_CENTER * 16));
  while (tx.busy()) {
    float x = (float)tx.next() * 16.0f;
    uint32_t t0 = micros_fn ? micros_fn() : 0;
    rx.push(x);
    if (micros_fn) r.dsp_us += micros_fn() - t0;
    r.samples++;
  }
  for (int i = 0; i < 800; i++) rx.push((float)(HART_DAC_CENTER * 16));
  r.ok = c.frames == 1;
  if (micros_fn)
    con.printf("Muestras: %lu, tiempo DSP total %lu us -> %.2f us/muestra (presupuesto 26 us a 38.4 kHz)\n",
               (unsigned long)r.samples, (unsigned long)r.dsp_us, r.samples ? (float)r.dsp_us / r.samples : 0.0f);
  con.printf("Resultado: %s\n", r.ok ? "OK, la trama se decodifico" : "FALLA");
  return r;
}

}  // namespace app
