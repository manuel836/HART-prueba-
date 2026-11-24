// Compila el sketch real en PC con el Arduino.h falso y corre setup() una vez.
#include "Arduino.h"
#include "../../firmware/hart_diy/hart_diy.ino"
int main() { setup(); return 0; }
