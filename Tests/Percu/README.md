# Percuspín: comprobar el motor contra la página

Percuspín usa el motor de Kickopotamus y de Suricaja con lo que le añade su página (`Resources/Percu/Percuspin.html`):
las capas METAL, SACUDIDA, CAMPANA y MADERA (`Source/Engine/Percu/PercuEngines.cpp`) y MANO en la BAQUETA
(`Source/Engine/Caja/CajaEngines.cpp`). Esta prueba demuestra que el C++ suena igual que la página.

1. Generar las referencias con el JavaScript original (Node 18 o más):

       node Tests/Percu/make_reference.js Resources/Percu/Percuspin.html /tmp/pref 0 500 [paso]
       node Tests/Percu/make_reference.js Resources/Percu/Percuspin.html /tmp/pcref capas
       node Tests/Percu/make_reference.js Resources/Percu/Percuspin.html /tmp/pmref muestra

   - Los sonidos de fábrica, cada uno tocado de una manera distinta, por turnos: nivel, variante, 44,1, 48 o 96 kHz y afinación.
   - `capas`: cada modelo de las capas nuevas y todos los tipos de BAQUETA, con todos sus mandos al azar o en los extremos.
   - `muestra`: las capas con audio propio, como en `Tests/Kick/README.md`.

2. Comparar con el comparador de Kickopotamus (CMake: `KickCompare`):

       KickCompare /tmp/pref -120

   La CI de Windows lo pasa en cada push, con los sonidos de 7 en 7: los presets van en grupos de 5 (la base y 4
   modificadores), así que un paso de 5 o de 10 probaría siempre el mismo.

Resultado del 24-12-2026:

| Qué | Casos | El peor |
|---|---|---|
| Sonidos de fábrica | 500 | −134,3 dB |
| Capas | 276 | −144,5 dB |
| Capas MUESTRA | 50 | −143,0 dB |

**Ojo:** poner los denormales a cero (FTZ/DAZ) ahorra un 18 % del cálculo, pero cambia la cola de los efectos con
realimentación (hasta −62 dB en Kickopotamus). Se probó y se quitó.

Si cambia Percuspin.html, hay que regenerar los kits que lleva Valley:

    node Tests/Kick/make_presets.js Resources/Percu/Percuspin.html Resources/Percu/PercuPresets.json.gz
