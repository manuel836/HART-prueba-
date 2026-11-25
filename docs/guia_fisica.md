# Guía física: compras y armado (Ruta B)

Para cuando vayas a pasar de la simulación al hardware. Primero compras todo (§1–§4),
y mientras llega sigues en la Ruta A. Cuando tengas todo, sigues el orden de §6.
Los precios son aproximados y varían mucho por tienda.

## 1. Componentes de la placa (~700 MXN; detalle en `hardware/BOM_resumen.md`)

**Módulos**
- [ ] ESP32 DevKit V1 **DOIT de 30 pines con ESP32-WROOM-32** (el ESP32 "clásico").
  ✗ No sirven ESP32-S3 ni C3 (no tienen DAC). Compra **2** (uno de repuesto).
- [ ] Módulo ADS1115 (16 bits, I2C).
- [ ] Módulo elevador MT3608. Compra **2** (son baratos y a veces llegan mal).

**Circuitos integrados y semiconductores**
- [ ] MCP6002-I/P (DIP-8) ×2 (o MCP6022 / TLV2372 / OPA2340; **no** LM358 ni TL072).
- [ ] 74HC4066N (DIP-14) ×2 (**no** CD4066).
- [ ] Bases DIP-8 y DIP-14 (torneadas si las hay).
- [ ] TIP31C ×1 · BC547 ×2 · 2N2222A en TO-92 ×2.
- [ ] 1N4148 ×10 · 1N5819 ×1 · 1N4007 ×1.
- [ ] Relevador HK19F-DC5V-SHG ×1 (u otro DPDT de 5 V con el mismo pinout: bobina 1-16,
  comunes 4/13, NA 8/9).
- [ ] LED rojo 3 mm ×1.

**Resistencias** (1/4 W; de película metálica 1 % si se puede; un kit surtido suele salir
más barato, pero revisa que traiga estos valores):
- [ ] 10 Ω ×2 (**una de 1 %**: es el shunt de medición) · 22 Ω ×1 · 100 Ω ×3
- [ ] 1 kΩ ×6 · 2.2 kΩ ×1 · 10 kΩ ×5 · 15 kΩ ×1 · 33 kΩ ×1 · 47 kΩ ×1 · 100 kΩ ×5
- [ ] 4.7 MΩ ×2 (casi nunca vienen en los kits)
- [ ] 240 Ω **½ W 1 %** ×1

**Capacitores**
- [ ] 2.2 µF ≥ 100 V de poliéster ×2 (paso 10 o 15 mm)
- [ ] Cerámicos: 100 nF ×6 · 10 nF ×2 · 4.7 nF ×1 · 2.2 nF ×1 · 390 pF C0G/NP0 ×1
- [ ] Electrolíticos: 10 µF 16 V ×2 · 47 µF 16 V ×1 · 100 µF 16 V ×1 · 47 µF 50 V ×2

**Conectores y mecánica**
- [ ] Bornera de tornillo 2 polos, paso 5.08 mm ×2
- [ ] Tira de pines hembra 1×15 ×2 (ESP32) y 1×10 ×1 (ADS1115), o tiras 1×40 para cortar
- [ ] Tira de pines macho 1×40 ×1 + 2 puentes (jumpers) de 2.54 mm
- [ ] Interruptor DIP de 2 posiciones ×1

## 2. Para fabricar la placa (planchado de tóner)

- [ ] Baquelita (placa fenólica) de **una cara**, 15 × 15 cm ×2 (por si falla el primer
  planchado)
- [ ] Cloruro férrico 250–500 ml y un recipiente de **plástico** (no metal)
- [ ] 2 copias de la hoja 4 de `hardware/planos_hart_diy_v2.pdf` en **fotocopia láser**
  al 100 % en papel couché (la impresora de inyección de tinta no sirve)
- [ ] Plancha de ropa, lija de agua fina (#600–1000) o fibra, alcohol isopropílico,
  acetona o thinner, plumón permanente de punta fina
- [ ] Minitaladro (o taladro de mano de precisión) con brocas de 0.8, 0.9, 1.0, 1.1, 1.3
  y 3.2 mm (compra repuestos de 0.8: se rompen fácil) y un punzón o clavo para marcar
- [ ] Guantes de nitrilo y lentes de seguridad

## 3. Para soldar y medir (si no los tienes)

- [ ] Cautín de 30–40 W con punta fina (o estación) y su base con esponja
- [ ] Soldadura de 0.8 mm (60/40 o sin plomo) y pasta para soldar (flux)
- [ ] Malla desoldadora o "chupón"
- [ ] Pinzas de corte y de punta, lupa
- [ ] Alambre: rígido calibre 22–24 y cable UTP (forrado) para los 13 puentes
- [ ] Multímetro (el del taller sirve)

## 4. Para probar

- [ ] Power bank de 5 V y 1 A o más
- [ ] Cable USB **de datos** (no solo de carga) del conector de tu DevKit (micro-USB o
  USB-C) para programarlo desde la PC
- [ ] Resistencia de 250 Ω (o 240 Ω + 10 Ω en serie) con caimanes, para la autoprueba
- [ ] Caimanes o puntas de gancho rojo/negro ×2
- [ ] Un **transmisor HART de pruebas** en banco (del taller; nunca uno en servicio)
- [ ] Opcional: fuente de banco de 24 V; multímetro con buena resolución en mA para
  calibrar (lo ideal: uno calibrado del taller)

## 5. Mientras llega todo

Sigue con la Ruta A de `docs/PLAN.md`: cuando lleguen las piezas, el firmware ya debe
estar desarrollado y probado en la placa virtual.

## 6. Cuando ya tengas todo: orden de trabajo

1. **Revisa las piezas** contra §1–§4 y marca lo que falte.
2. **ESP32 solo (H1)**: conéctalo a la PC con el cable de datos, instala el driver del
   puerto USB si Windows no lo reconoce (CP210x o CH340, según tu DevKit), sube el
   firmware y revisa el monitor serie. Prompt: `docs/PROMPTS.md` → H1.
3. **Ajusta un MT3608 a 24.0 V**: aliméntalo con 5 V, mide OUT+ con el multímetro y
   gira el potenciómetro multivuelta (al principio puede no cambiar: sigue girando).
4. **Prueba K1 antes de soldarlo**: en reposo 4–8 y 13–9 abiertos; con 5 V entre 1 y 16
   suena el clic y cierran.
5. **Fabrica la PCB**: `docs/hardware.md` §4.
6. **Monta en orden**: `docs/hardware.md` §5 (puentes de alambre primero).
7. **Puesta en marcha**: `docs/hardware.md` §6, sin ESP32 primero.
8. **Pruebas H3 → H4 → H5** con los prompts de la Ruta B de `docs/PROMPTS.md`: cada una
   repite en físico una prueba que ya pasó en simulación.
9. **En planta**: solo después de H5 y siguiendo `docs/seguridad.md` (modo LAZO, ARMAR
   24V en OFF, empezar escuchando, nunca en áreas clasificadas).
