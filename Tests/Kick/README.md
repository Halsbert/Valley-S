# Kickopotamus: comprobar el motor contra Bombo

El motor de Kickopotamus (`Source/Engine/Kick/`) es una traducción a C++ del motor
de Bombo (`Resources/Kick/Bombo.html`). Esta prueba demuestra que suena igual.

1. Generar los bombos de referencia con el JavaScript original (Node 18 o más):

       node Tests/Kick/make_reference.js Resources/Kick/Bombo.html /tmp/kref 0 450 [paso]

   Salen 650 casos: los 450 presets a 48 kHz y, de uno de cada nueve, cuatro
   variantes (44,1 kHz, transpuesto +5, sin bucle y a 137 BPM transpuesto -3).

2. Compilar y comparar:

       g++ -std=c++17 -O2 -o kick_compare Tests/Kick/kick_compare.cpp Source/Engine/Kick/Kick{Core,Engines,Fx,Render}.cpp
       ./kick_compare /tmp/kref

   Mide la diferencia máxima de cada caso respecto al pico. Aprueba por debajo
   de -80 dB.

   Con CMake también se compila como `KickCompare` (la CI de Windows lo pasa en
   cada push, con `[paso]` 3: uno de cada tres presets).

3. Las capas MUESTRA (audio propio) van aparte: 5 audios inventados (`sample_cases.js`) y 50 bombos que los tocan
   con todos los mandos de la capa. También se comparan el tono y el pico que se detectan en cada audio.

       node Tests/Kick/make_reference.js Resources/Kick/Bombo.html /tmp/kmref muestra
       KickCompare /tmp/kmref -120

   Resultado del 24-12-2026: los 50 coinciden; el peor, en -144 dB.

Resultado del 21-12-2026: los 650 casos coinciden; el peor queda en -138 dB
(ruido de redondeo de coma flotante). También pasa con AddressSanitizer y
UBSan. El C++ tarda de media 25 ms por bombo; el original, unos 150 ms.

Si cambia Bombo.html, regenerar los presets que lleva Valley:

    node Tests/Kick/make_presets.js Resources/Kick/Bombo.html Resources/Kick/KickPresets.json.gz
