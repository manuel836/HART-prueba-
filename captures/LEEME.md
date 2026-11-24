Aquí guarda las capturas crudas del ADC que hagas con el comando `cap` del firmware
(formato `#CAPTURE fs=... n=...`). Analízalas con:

    tests/hart_decode captures/archivo.txt
    python tools/analyze_capture.py captures/archivo.txt --plot captures/archivo.png
