# Seguridad y reglas de uso (v2)

Esta es una herramienta de taller hecha en casa. **No está certificada** (ni
intrínsecamente segura, ni a prueba de explosión, ni registrada ante la FieldComm
Group). Úsala con criterio de instrumentista:

1. **Áreas clasificadas**: nunca la conectes en campo dentro de un área clasificada
   ni del lado de campo de una barrera intrínsecamente segura. Conéctate en el cuarto
   de control, gabinete de clemas o tarjeta del DCS/PLC (área segura). La placa tiene
   un elevador de 24 V y un relevador: no es apta para atmósferas explosivas.
2. **Permiso**: en planta, solo con autorización y avisando a operación.
3. **Modo LAZO en planta, ALIMENTAR solo en banco**. En un lazo vivo deja el DIP
   **ARMAR 24V en OFF**: así el relevador no puede cerrar aunque el firmware falle.
   El firmware además se niega a alimentar si detecta voltaje en bornes. Inyectar
   corriente en un lazo vivo cambia lo que ve el DCS y puede disparar el proceso.
4. **JP2 (4 HILOS) quitado** salvo para un transmisor de 4 hilos con salida activa en
   banco. Con JP2 puesto, LAZO+ queda unido a la tierra de la placa a través de 250 Ω:
   en un lazo vivo eso es una carga extra (y un corto si la placa está aterrizada por
   una laptop con cargador).
5. **Cambia la clave del WiFi de la placa** (de fábrica: `hartdiy1234`) con
   `set wifi_clave <clave>` o en la página (Ajustes) antes de llevarla a planta: quien se
   conecte a ese WiFi ve los equipos y puede pedir el modo ALIMENTAR (las escrituras
   además piden el DIP ESCRITURA y confirmación). La clave nunca se muestra, ni por la CLI
   ni por la web.
6. **Empieza escuchando**: el modo `sniff` no transmite nada. Úsalo primero para ver
   si el DCS ya hace HART en ese lazo.
7. **Escritura con candado físico**: deja el DIP **ESCRITURA en OFF** salvo cuando de
   verdad vayas a escribir. Rango, unidades, amortiguamiento y cero cambian la medición
   que ve el proceso; corriente fija y ajuste 4-20 mA (40, 45, 46) mueven la salida
   directamente. En un lazo vivo, pon el lazo en manual o sigue el bypass de tu planta
   antes de confirmar. Después de escribir, el firmware relee y muestra antes/después.
8. **Corriente fija**: nunca dejes un transmisor en corriente fija. El firmware sale
   solo a los 5 minutos sin uso, pero verifica siempre al terminar (bit "corriente de
   lazo FIJA" en el estado).
9. **Alimentación flotante**: alimenta el ESP32 con un power bank. Si usas una laptop
   por USB, que esté desconectada de su cargador. Así no hay caminos a tierra.
10. **Límites eléctricos**: máximo 30 V DC en FUENTE EXT y 36 V DC entre LAZO+ y LAZO−
   en modo LAZO. No la conectes a circuitos de CA.
11. Si el lazo pertenece a una función de seguridad (SIS, enclavamientos, paros),
    no te conectes sin seguir el procedimiento de bypass de tu planta.
