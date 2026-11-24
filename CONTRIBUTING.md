# Cómo contribuir

¡Gracias por el interés! Este es un proyecto de taller: un comunicador HART casero con
ESP32. Las contribuciones más valiosas ahora mismo son **pruebas con hardware real**.

## Reportar una prueba o un problema

Abre un *issue* con la plantilla "Reporte de prueba o problema" e incluye:

- Marca y modelo del transmisor, revisión HART (5, 6 o 7).
- Modo de conexión (LAZO, ALIMENTAR, FUENTE EXT, 4 HILOS) y resistencia del lazo.
- Qué hiciste, qué esperabas y qué pasó.
- La salida del monitor serie y, si es un problema de señal, una captura con `cap 2`.

## Cambios de código

1. Haz un *fork* y una rama a partir de `main`.
2. Antes de cambiar el núcleo (`firmware/hart_diy/src/hart/`) escribe primero una
   prueba en `tests/` que falle. Luego el cambio.
3. `cd tests && make test`: deben salir todas las verificaciones OK y el
   `sketch_check` debe decodificar la trama de prueba. El CI de GitHub corre lo mismo
   y además compila el sketch para el ESP32.
4. Mensajes de commit y comentarios en español; identificadores en inglés.
5. Abre un *pull request* explicando qué cambia y cómo lo probaste.

Si trabajas con Claude Code, `CLAUDE.md` ya tiene el contexto, las reglas y el flujo.

## Reglas que no se relajan

- Toda escritura HART pasa por `hart::check_write()` y `hart::WriteSession`
  (interruptor físico, identificación del equipo, confirmación en 2 pasos).
- El relevador de 24 V solo se controla con `hart::LoopPower` (enclavamientos).
- El modo escucha nunca transmite.
- Cambios a la placa: edita `hardware/scripts/netlist.py` (fuente única) y regenera
  los planos con los scripts; no edites los SVG/PDF a mano.

## Seguridad

Herramienta **no certificada**: nunca en áreas clasificadas ni del lado de campo de
barreras intrínsecamente seguras. Lee `docs/seguridad.md` antes de conectarla a un
lazo de planta.
