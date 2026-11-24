* Etapa de 24 V: elevador -> diodo OR -> filtro RC -> Q1 seguidor + limitador Q2 -> D5 -> K1 -> bornes
* nodos: VB (salida MT3608), VSUP, QF, QB, EM, VLIM, VOUT, LPS (salida de K1), LP (LAZO+), LN (LAZO-), SHT
* carga HART: 240 ohm del lado LAZO+ (entre K1 y el borne) + shunt de 10 ohm del lado LAZO-
D7   VB   VSUP D1N5819
C16  VSUP 0    47u
R15  VSUP QF   2.2k
C17  QF   0    47u
R16  QF   QB   1k
Q1   VSUP QB EM QMODEL
R17  EM   VLIM 22
Q2   QB   EM VLIM BC547B
D5   VLIM VOUT D1N4148
RK1A VOUT LPS  0.1
R22  LPS  LP   240
RK1B LN   SHT  0.1
R23  SHT  0    10
* divisores de medición de voltaje en bornes (4.7M/100k): AIN3 = LAZO+, AIN2 = LAZO-
R26  LP   A3   4.7Meg
R27  A3   0    100k
R28  LN   A2   4.7Meg
R29  A2   0    100k
