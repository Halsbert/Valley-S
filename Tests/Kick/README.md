# Kickopotamus: comprobar el motor contra Bombo

El motor de Kickopotamus (`Source/Engine/Kick/`) es una traducción a C++ del motor
de Bombo (`extras/bombo/Bombo.html`). Esta prueba demuestra que suena igual.

1. Generar los bombos de referencia con el JavaScript original (Node 18 o más):

       node Tests/Kick/make_reference.js extras/bombo/Bombo.html /tmp/kref 0 450

   Salen 650 casos: los 450 presets a 48 kHz y, de uno de cada nueve, cuatro
   variantes (44,1 kHz, transpuesto +5, sin bucle y a 137 BPM transpuesto -3).

2. Compilar y comparar:

       g++ -std=c++17 -O2 -o kick_compare Tests/Kick/kick_compare.cpp Source/Engine/Kick/*.cpp
       ./kick_compare /tmp/kref

   Mide la diferencia máxima de cada caso respecto al pico. Aprueba por debajo
   de -80 dB.

Resultado del 21-12-2026: los 650 casos coinciden; el peor queda en -138 dB
(ruido de redondeo de coma flotante). También pasa con AddressSanitizer y
UBSan. El C++ tarda de media 29 ms por bombo; el original, unos 150 ms.
