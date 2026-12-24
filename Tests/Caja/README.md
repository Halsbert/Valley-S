# Suricaja: comprobar el motor contra la página

Suricaja usa el motor de Kickopotamus (`Source/Engine/Kick/`) con lo que le añade la página
(`Resources/Caja/Suricaja.html`): las capas PARCHE, BORDONERA, BAQUETA y PALMADA
(`Source/Engine/Caja/CajaEngines.cpp`), el efecto ECO y el TOQUE (nivel del golpe, variantes y golpe de
referencia). Esta prueba demuestra que el C++ suena igual que la página.

1. Generar las cajas de referencia con el JavaScript original (Node 18 o más):

       node Tests/Caja/make_reference.js Resources/Caja/Suricaja.html /tmp/cref 0 500 [paso]

   Cada preset se toca de una manera distinta, por turnos: nivel 1 o más flojo (0,2 a 0,85), variante 0 a 3,
   48, 44,1 o 96 kHz y transpuesto (+4, −2). Uno de cada diez sale además en bucle de un tiempo a 140 BPM.
   Como en la página, los golpes flojos y las variantes usan las ganancias del golpe de referencia.

2. Comparar con el mismo comparador de Kickopotamus (CMake: `KickCompare`):

       KickCompare /tmp/cref -120

   Aprueba si la diferencia máxima de cada caso queda por debajo de −120 dB respecto al pico. La CI de Windows
   lo pasa en cada push con `[paso]` 3.

3. Las capas MUESTRA (audio propio), igual que en `Tests/Kick/README.md`:

       node Tests/Caja/make_reference.js Resources/Caja/Suricaja.html /tmp/cmref muestra
       KickCompare /tmp/cmref -120

   Resultado del 24-12-2026: los 50 casos coinciden; el peor, en −217 dB.

Resultado del 23-12-2026: los 550 casos (los 500 presets) coinciden; el peor queda en −173 dB. El C++ tarda de
media unos 200 ms por golpe (dos comparaciones a la vez en el PC de Alberto). En Valley, los 20 golpes de una nota
(5 niveles × 4 variantes) estaban listos en 865 ms con 4 hilos y ocupaban 10,9 MB (`--demo-caja --virtual`).

Si cambia Suricaja.html, hay que regenerar los presets que lleva Valley:

    node Tests/Kick/make_presets.js Resources/Caja/Suricaja.html Resources/Caja/CajaPresets.json.gz
