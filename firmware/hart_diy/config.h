// config.h — Configuración del hardware v2 "todo en uno" y valores por defecto.
// FUENTE ÚNICA DE VERDAD de pines y constantes. Coincide con hardware/planos_hart_diy.pdf
// (esquemático hojas 1 y 2) y con la PCB. No cambiar pines sin actualizar los planos.
#pragma once

// ------------------------------------------------------------------ pines
// Columna izquierda del ESP32 DevKit V1 (30 pines): front-end HART
#define PIN_HART_RX_ADC   34   // ADC1_CH6, solo entrada. Señal del receptor (centrada en ~1.32 V)
#define PIN_HART_TX_DAC   25   // DAC1 (8 bits). Seno FSK hacia el filtro Sallen-Key
#define PIN_HART_TX_EN    33   // Alto = cierra el switch U2A (transmitiendo). Pull-down 100k (R11). (v1 usaba GPIO27)
// Columna derecha: medición, relevador e interruptores
#define PIN_I2C_SCL       22   // ADS1115 (módulo con pull-ups de 10k a 3V3)
#define PIN_I2C_SDA       21
#define PIN_RELAY         19   // Alto = energiza K1 (modo ALIMENTAR) si el DIP "ARMAR 24V" está en ON
#define PIN_WRITE_ENABLE  18   // Entrada: BAJO = DIP "ESCRITURA" en ON (pull-up R21 de 10k)
#define PIN_LED_STATUS     2   // LED azul de la DevKit: portadora / actividad

// ----------------------------------------------------- ADS1115 (medición)
#define ADS1115_ADDR      0x48 // ADDR a GND
// AIN0-AIN1: shunt de 10 Ω (R23) -> mA del lazo.  PGA ±0.256 V -> 25.6 mA a fondo de escala
// AIN2-AIN3: divisores 4.7M/100k de LAZO- (AIN2) y LAZO+ (AIN3): V_bornes = -(AIN2-AIN3) * 48
#define MEAS_SHUNT_OHM    10.0f
#define MEAS_DIVIDER      48.0f
#define MEAS_FSR_MA_V     0.256f
#define MEAS_FSR_V_V      2.048f

// --------------------------------------------------- alimentación del lazo
#define LOOP_LIVE_V             2.0f    // con K1 abierto: más voltaje en bornes = lazo energizado (no alimentar)
#define LOOP_OVERCURRENT_MA     24.5f   // sostenido > 500 ms -> abrir K1 (el hardware limita a ~31 mA)
#define LOOP_MIN_TERMINAL_V     10.0f   // aviso de voltaje insuficiente en bornes del transmisor
#define LOOP_AUTO_OFF_MIN       30      // apagar ALIMENTAR tras 30 min sin uso (ahorra batería)

// --------------------------------------------------------- muestreo y DSP
#define HART_ADC_FS_HZ        38400   // tasa del ADC continuo (ESP32 clásico: mínimo 20 kHz)
#define HART_RX_DECIM         4       // 38400/4 = 9600 Hz internos (8 muestras por bit)
#define HART_DAC_FS_HZ        38400   // tasa de actualización del DAC en TX (32 muestras por bit)
// El ESP32 clásico puede entregar las muestras del ADC por el I2S intercambiadas de dos en
// dos (1, 0, 3, 2...). Al demodulador no le importa (probado en tests/test_drivers.cpp), pero
// 'cap' debe salir en orden: verificar en H1 con 'tone 1200' + 'cap 1' + analyze_capture.py.
#define HART_ADC_SWAP_PAIRS   0

// Umbrales de portadora en "amplitud pico, cuentas ADC" (ver docs/hardware.md, calibración).
// Con la ganancia del front-end (~2.66) y ~0.806 mV/cuenta: cuentas ≈ 1.65 × mVpp en el lazo.
#define HART_CD_ON_COUNTS     165     // ≈100 mVpp en el lazo
#define HART_CD_OFF_COUNTS    140     // ≈85 mVpp en el lazo

// ----------------------------------------------------------------- TX
#define HART_DAC_CENTER       102     // código DAC de reposo ≈ VREF (1.32 V). Calibrable.
#define HART_DAC_AMPLITUDE    46      // pico en cuentas: 46 ≈ 450 mVpp sobre 250 Ω, ≈ 495 mVpp en modo ALIMENTAR (295 Ω)
#define HART_TX_LEAD_BITS     2
#define HART_TX_TAIL_BITS     1

// ---------------------------------------------------------- protocolo
#define HART_PRIMARY_MASTER   0       // 0 = maestro secundario (como un comunicador de mano). Recomendado.
#define HART_DEFAULT_PREAMBLES 10     // hasta leer el cmd 0; luego se usa lo que pida el equipo (mín. 5)
#define HART_RESPONSE_TIMEOUT_MS 400  // STO = 256 ms + margen
#define HART_RETRIES          2
#define HART_IDLE_BEFORE_TX_MS 20     // escuchar el lazo libre antes de transmitir
// Tiempos de enlace (1 carácter = 11 bits a 1200 bps = 9.17 ms). Turno entre maestros:
//   RT2 = 8 caracteres: tras una respuesta al OTRO maestro (o un burst con nuestro bit)
//         tenemos el turno dentro de RT2; tras una respuesta a NOSOTROS dejamos pasar RT2.
//   RT1 = 33 (primario) / 41 (secundario) caracteres de silencio para hablar sin turno:
//         el primario siempre gana porque su RT1 es más corto.
#define HART_RT2_MS           74      // 73.3 ms
#define HART_RT1_PRIMARY_MS   303     // 302.5 ms
#define HART_RT1_SECONDARY_MS 376     // 375.8 ms
#define HART_TOKEN_MARGIN_MS  10      // margen sobre RT2 (cubre la detección de portadora)
#define HART_MAX_DEVICES      16      // equipos que recuerda la caché (multidrop)
// Lectura en vivo de la web (S3): la PV con el cmd 1 (~0.43 s por transacción con 5
// preámbulos: unas 2.3 por segundo como máximo a 1200 bps); el cmd 3 (mA y SV/TV/QV) y el
// cmd 2 (% del rango), más largos, cada tanto. Así la PV se refresca ~2.1 veces/s. Se
// detiene si la página deja de pedirla durante LEASE.
#define HART_LIVE_LEASE_MS    3000
#define HART_LIVE_CMD3_MS     4000
#define HART_LIVE_CMD2_MS     8000
#define HART_DIY_APP_VERSION  "0.6.0 (S6)"   // la aplicación (src/app): fase del plan

// ---------------------------------------------------------------- WiFi (S6)
// Punto de acceso de la placa. Son los valores de FÁBRICA: cámbialos con
// 'set wifi_ssid' / 'set wifi_clave' o en la página (Ajustes); se guardan en NVS.
#define WIFI_AP_SSID          "HART-DIY"
#define WIFI_AP_PASS          "hartdiy1234"   // WPA2: de 8 a 63 caracteres

// ---------------------------------------------------------- SEGURIDAD
// 1 = el código de escritura se compila, pero CADA escritura sigue pasando por los
// candados de src/hart/hart_write_guard.h: interruptor físico ESCRITURA, equipo
// identificado y sin protección, "lazo en manual" en modo LAZO, modo experto para
// cmd 6/42/específicos/desconocidos y confirmación en 2 pasos. 0 = firmware de solo lectura.
#define HART_ALLOW_WRITES     1
#define HART_FIXED_CURRENT_IDLE_MS 300000   // salir solo de corriente fija (cmd 40) tras 5 min sin uso
#define HART_FIXED_CURRENT_WEB_LOST_MS 10000   // pedida desde la página: salir si deja de preguntar 10 s
