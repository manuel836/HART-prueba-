// phy_analogica.cpp — ver phy_analogica.h
#include "phy_analogica.h"
#include <algorithm>
#include <cmath>

namespace sim {

static const uint64_t FS_A_INT = 384000;   // = FS_A de sim_channel.h
static const uint64_t DAC_DIV = FS_A_INT / HART_DAC_FS_HZ;   // 10 muestras de 384 kHz por muestra del DAC

PhyAnalogica::PhyAnalogica(BusHart& bus, const ConfigAnalogica& c) : cfg(c), bus_(bus), rng_(c.semilla) {
  id_ = bus.unir(this);
  hart::FskTx::Config t;                    // el mismo modulador y los mismos valores del ESP32
  t.fs_hz = HART_DAC_FS_HZ;
  t.center = HART_DAC_CENTER;
  t.amplitude = HART_DAC_AMPLITUDE;
  t.lead_bits = HART_TX_LEAD_BITS;
  t.tail_bits = HART_TX_TAIL_BITS;
  tx_.configure(t);
  code_ = t.center;
  hum_fase_ = rng_.uni() * 6.283;
  configurar_rx_();
  bus_.al_transmitir = [this](int q, const uint8_t* b, size_t n) { if (q != id_) nuevo_gen_(q, b, n); };
  bus_.al_cortar = [this](int q) { for (auto& g : gens_) if (g->quien == q) g->tx.abort(); };
}

PhyAnalogica::~PhyAnalogica() {
  bus_.al_transmitir = nullptr;
  bus_.al_cortar = nullptr;
}

void PhyAnalogica::configurar_rx_() {
  double fs = (double)HART_ADC_FS_HZ * (1.0 + cfg.fs_err);
  paso_adc_ = FS_A / fs;
  fs_medida_ = (float)fs;                   // lo que el ESP32 mide al arrancar
  hart::FskRx::Config rc;
  rc.fs_in_hz = fs_medida_;
  rc.decim = HART_RX_DECIM;
  rc.cd_on = cd_on_;
  rc.cd_off = cd_off_;
  rx_.configure(rc);
  rx_.set_callbacks(
      [](void* ctx, uint8_t v, uint8_t fl) {
        PhyAnalogica& p = *static_cast<PhyAnalogica*>(ctx);
        p.rxq_.push_back({v, fl});
        p.bytes_rx++;
        if (fl & hart::RX_ABORTED) p.bytes_cortados++;
        else if (fl) p.bytes_mal++;
      },
      [](void*, bool) {}, this);
}

double PhyAnalogica::senal_equipos_vpp() const {
  if (cfg.senal_mvpp > 0) return cfg.senal_mvpp / 1000.0;
  return cfg.amplitud_ma * 1e-3 * z_rx_;
}

void PhyAnalogica::nuevo_gen_(int quien, const uint8_t* b, size_t n) {
  std::unique_ptr<Gen> g(new Gen());
  g->quien = quien;
  g->b.assign(b, b + n);
  bool dcs = quien == id_dcs_;
  double e = dcs ? 0.0 : cfg.tono_err;
  hart::FskTx::Config c;
  c.fs_hz = (uint32_t)FS_A_INT;
  c.center = 128;
  c.amplitude = 127;
  c.f_mark_hz = (uint16_t)std::lround(1200 * (1 + e));
  c.f_space_hz = (uint16_t)std::lround(2200 * (1 + e));
  c.baud = (uint16_t)std::lround(1200 * (1 + e));
  g->tx.configure(c);
  g->n0 = n_;
  g->vpp = dcs ? cfg.dcs_mvpp / 1000.0 : senal_equipos_vpp();
  g->tx.start(g->b.data(), g->b.size());
  gens_.push_back(std::move(g));
}

bool PhyAnalogica::send(const uint8_t* frame, size_t n) {
  if (tx_busy() || n == 0) return false;
  tx_buf_.assign(frame, frame + n);
  tx_.start(tx_buf_.data(), tx_buf_.size());
  bus_.transmitir(id_, frame, n);           // los equipos reciben los bytes por el bus
  return true;
}

void PhyAnalogica::abort_tx() {
  tx_.abort();
  tono_rest_ = 0;
  bus_.cortar(id_);
}

bool PhyAnalogica::set_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off) {
  centro_ = dac_center;
  amp_ = dac_amplitude;
  cd_on_ = cd_on;
  cd_off_ = cd_off;
  modem_pend_ = true;
  aplicar_modem_();
  return true;
}

void PhyAnalogica::aplicar_modem_() {
  if (!modem_pend_ || tx_.busy() || tono_rest_ > 0 || rx_.carrier()) return;
  hart::FskTx::Config t = tx_.config();
  t.center = centro_;
  t.amplitude = amp_;
  tx_.configure(t);
  code_ = centro_;
  configurar_rx_();
  modem_pend_ = false;
}

bool PhyAnalogica::start_tone(uint16_t hz, uint32_t ms) {
  if (tx_busy() || ms == 0) return false;
  tono_inc_ = 2.0 * M_PI * hz / (double)HART_DAC_FS_HZ;
  tono_fase_ = 0;
  tono_rest_ = (uint32_t)((uint64_t)ms * HART_DAC_FS_HZ / 1000u);
  // El lazo queda ocupado mientras dura (los equipos lo ven como portadora)
  size_t nb = (size_t)std::ceil(ms / (11000.0 / 1200.0));
  std::vector<uint8_t> ff(nb, 0xFF);
  bus_.transmitir(id_, ff.data(), ff.size());
  return true;
}

bool PhyAnalogica::read_byte(uint8_t& value, uint8_t& flags) {
  if (rxq_.empty()) return false;
  value = rxq_.front().first;
  flags = rxq_.front().second;
  rxq_.pop_front();
  return true;
}

bool PhyAnalogica::start_capture(size_t n) {
  cap_.clear();
  cap_falta_ = n;
  return n > 0;
}

size_t PhyAnalogica::read_capture(uint16_t* dst, size_t max) {
  size_t k = 0;
  while (k < max && !cap_.empty()) { dst[k++] = cap_.front(); cap_.pop_front(); }
  return k;
}

void PhyAnalogica::reiniciar() {
  tx_.abort();
  tono_rest_ = 0;
  rxq_.clear();
  rx_.reset();
  cap_.clear();
  cap_falta_ = 0;
}

double PhyAnalogica::gauss_() {
  if (g_hay_) { g_hay_ = false; return g_sig_; }
  double u1 = rng_.uni() + 1e-12, u2 = rng_.uni();
  double r = std::sqrt(-2.0 * std::log(u1)), t = 2.0 * M_PI * u2;
  g_sig_ = r * std::sin(t);
  g_hay_ = true;
  return r * std::cos(t);
}

void PhyAnalogica::avanzar(uint64_t hasta_us) {
  aplicar_modem_();
  uint64_t fin = hasta_us * FS_A_INT / 1000000ull;
  const double w_hum = 2.0 * M_PI * cfg.hum_hz / FS_A;
  if (w_hum != hum_w_) {               // (re)arranca el fasor si cambió la frecuencia
    hum_w_ = w_hum;
    hum_c_ = std::cos(w_hum * (double)n_ + hum_fase_);
    hum_s_ = std::sin(w_hum * (double)n_ + hum_fase_);
  }
  const double cw = std::cos(w_hum), sw = std::sin(w_hum);
  while (n_ < fin) {
    double v = 0;
    for (auto& g : gens_)
      if (n_ >= g->n0 && g->tx.busy()) v += ((int)g->tx.next() - 128) / 127.0 * g->vpp / 2.0;
    // Nuestro TX: el DAC se actualiza a 38.4 kHz y se retiene entre muestras
    if (n_ % DAC_DIV == 0) {
      if (tx_.busy()) code_ = tx_.next();
      else if (tono_rest_ > 0) {
        code_ = (uint8_t)std::lround(centro_ + amp_ * std::sin(tono_fase_));
        tono_fase_ += tono_inc_;
        tono_rest_--;
      } else code_ = centro_;
    }
    // Un tono de 12 kHz y 1e-12 V (nueve órdenes debajo de una cuenta del ADC) mantiene los
    // estados de todos los filtros lejos de los números desnormalizados cuando no hay señal;
    // con ellos cada paso de filtro se vuelve decenas de veces más lento. (Uno de ±x
    // alternado no sirve: los pasa-bajas bilineales tienen un cero justo en Nyquist.)
    static const double DITHER[32] = {
        0.000, 0.195, 0.383, 0.556, 0.707, 0.831, 0.924, 0.981, 1.000, 0.981, 0.924, 0.831, 0.707, 0.556, 0.383, 0.195,
        0.000, -0.195, -0.383, -0.556, -0.707, -0.831, -0.924, -0.981, -1.000, -0.981, -0.924, -0.831, -0.707, -0.556,
        -0.383, -0.195};
    const double antidenormal = 1e-12 * DITHER[n_ & 31];
    // El DAC entra al Sallen-Key acoplado en AC: cuenta la variación alrededor de su reposo
    double vdac = ((int)code_ - centro_) * 3.3 / 255.0 + antidenormal;
    v += tx_gan_ * sk2_.step(sk1_.step(vdac));
    if (cfg.hum_vpp > 0) v += cfg.hum_vpp / 2.0 * hum_s_;
    double c0 = hum_c_;
    hum_c_ = c0 * cw - hum_s_ * sw;    // rota el fasor una muestra
    hum_s_ = hum_s_ * cw + c0 * sw;
    if ((n_ & 0xFFFFF) == 0) {         // renormaliza de vez en cuando (error de redondeo)
      double m = std::sqrt(hum_c_ * hum_c_ + hum_s_ * hum_s_);
      hum_c_ /= m; hum_s_ /= m;
    }
    if (cfg.ruido_vrms > 0) v += cfg.ruido_vrms * gauss_();
    double a = afe_.step(v + antidenormal) + VREF;
    // ADC del ESP32: interpola entre la muestra anterior y esta, cuantiza a 12 bits
    while (t_adc_ <= (double)n_) {
      double f = t_adc_ - ((double)n_ - 1.0);
      double va = a_prev_ + (a - a_prev_) * f;
      double c = std::round(va / ADC_LSB + cfg.adc_ruido * gauss_());
      uint16_t cc = (uint16_t)std::min(4095.0, std::max(0.0, c));
      rx_.push((float)cc);
      if (cap_falta_) { cap_.push_back(cc); cap_falta_--; }
      cuenta_seg_++;
      t_adc_ += paso_adc_;
    }
    a_prev_ = a;
    n_++;
    if (n_ - n_seg_ >= FS_A_INT) {           // tasa medida en cada segundo virtual
      fs_medida_ = (float)((double)cuenta_seg_ * FS_A / (double)(n_ - n_seg_));
      cuenta_seg_ = 0;
      n_seg_ = n_;
    }
  }
  gens_.erase(std::remove_if(gens_.begin(), gens_.end(), [](const std::unique_ptr<Gen>& g) { return !g->tx.busy(); }),
              gens_.end());
}

}  // namespace sim
