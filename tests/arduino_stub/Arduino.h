// Arduino.h falso para revisar en PC que el sketch y el núcleo compilan junto a las
// macros que define el core de Arduino-ESP32 (una colisión de nombres como OUTPUT
// rompe la compilación en el ESP32). No es un emulador: solo stubs.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <cstring>
// esp32-hal-gpio.h
#define LOW               0x0
#define HIGH              0x1
#define INPUT             0x01
#define OUTPUT            0x03
#define PULLUP            0x04
#define INPUT_PULLUP      0x05
#define PULLDOWN          0x08
#define INPUT_PULLDOWN    0x09
#define OPEN_DRAIN        0x10
#define OUTPUT_OPEN_DRAIN 0x13
#define ANALOG            0xC0
#define DISABLED  0x00
#define RISING    0x01
#define FALLING   0x02
#define CHANGE    0x03
#define ONLOW     0x04
#define ONHIGH    0x05
// Arduino.h
#define PI 3.1415926535897932384626433832795
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105
#define EULER 2.718281828459045235360287471352
#define SERIAL  0x0
#define DISPLAY 0x1
#define LSBFIRST 0
#define MSBFIRST 1
#define DEFAULT 1
#define EXTERNAL 0
#define NOT_A_PIN -1
#define NOT_A_PORT -1
#define NOT_AN_INTERRUPT -1
#define NOT_ON_TIMER 0
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#define radians(deg) ((deg) * DEG_TO_RAD)
#define degrees(rad) ((rad) * RAD_TO_DEG)
#define sq(x) ((x) * (x))
#define bit(b) (1UL << (b))
#define lowByte(w) ((uint8_t)((w) & 0xff))
#define highByte(w) ((uint8_t)((w) >> (8)))
#define F(s) (s)
// binary.h (muestra)
#define B0 0
#define B1 1
#define B10 2
#define B11 3
#define B100 4
// stubs mínimos
struct SerialStub {
  void begin(int) {}
  template <class... A> int printf(const char* f, A... a) { return std::printf(f, a...); }
  void print(const char* s) { std::printf("%s", s); }
  void println(const char* s = "") { std::printf("%s\n", s); }
};
static SerialStub Serial;
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return 1; }
inline uint32_t micros() { static uint32_t t = 0; return t += 3; }
inline uint32_t millis() { return micros() / 1000; }
inline void delay(int) {}
