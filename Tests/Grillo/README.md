# Grillo: comprobar el motor contra el original

El motor de Grillo (`Source/Engine/Grillo/`) es una traducción a C++ del motor
de la página original (`Resources/Grillo/Grillo.html`). Esta prueba demuestra
que suena igual.

1. Generar las referencias con el JavaScript original (Node 18 o más):

       node Tests/Grillo/make_reference.js Resources/Grillo/Grillo.html /tmp/gref [proyecto.grillo | -] [paso]

   Salen 509 casos, unos 18 minutos de audio: los 8 motores, los 96 filtros (en
   la voz y como efecto), los 22 efectos, los 32 punch-in, los moduladores, el
   secuenciador, el arpegiador, 70 proyectos al azar y la demostración. Con un
   `.grillo` propio se añaden dos casos más. Con `[paso]` 3 hace uno de cada tres.

2. Compilar `GrilloCompare` con CMake y comparar:

       cmake --build build --config Release --target GrilloCompare
       GrilloCompare /tmp/gref [umbral en dB] [solo los casos que lleven este texto]

   Mide la diferencia máxima de cada caso respecto al pico, y también la de las
   muestras de fábrica y sus tablas de ondas. Aprueba por debajo de -80 dB. La CI
   de Windows lo pasa en cada push con `[paso]` 3.

El azar del original (`Math.random`) se cambia por uno con semilla, igual en los
dos lados.

## El análisis de un audio nuevo

Al arrastrar un clip a Grillo, los cortes, el tempo, la tonalidad y la categoría los calcula Valley
(`GrilloAnalysis.cpp`), no la página. Se comparan con 26 audios:

    node Tests/Grillo/make_analysis.js Resources/Grillo/Grillo.html /tmp/garef
    GrilloCompare --analisis /tmp/garef

Resultado del 24-12-2026: los 26 salen iguales (diferencia máxima, 2e-13).

## Resultado del 22-12-2026

| Qué | Diferencia |
|---|---|
| Los 509 casos | todos coinciden; el peor queda en -128,6 dB |
| La demostración (20 s) | -397,8 dB |
| Un proyecto de Alberto (no está en el repositorio) | -138,3 dB |
| Muestras de fábrica y tablas de ondas | -399 dB |

Repetido el 27-12-2026, tras añadir la automatización desde Valley: los 509 casos, el peor en -128,6 dB.

Medido con MSVC 2022 a 48 kHz, con casos a 44,1 y 96 kHz. La demostración gasta
el 2,5 % de un núcleo; el original, en Node, el 7 %.

## Fallos del original que Valley no copia

La comparación es contra el original con solo estos arreglos (`FIXES`, en
`grillo_source.js`). Sin ellos da lo mismo, bit a bit, en 428 de los 509 casos;
los demás cambian justo por estos fallos:

1. El RETARDO a tempo va a 120 BPM hasta que se toca el tempo del proyecto.
2. RETARDO GRANULAR y CONGELAR dan a veces un valor no numérico («SONIDO
   REINICIADO») si el grano se acorta mientras suena.
3. Al cambiar de tipo de filtro, los peines siguen por la posición del anterior.
4. Si el compás mide un número exacto de bloques (a 48 kHz: 60, 75, 80, 90, 100,
   120, 125, 150 y 180 BPM, de 15 probados), ni la cadena ni el cambio de patrón
   avanzan.
5. Los punch-in que repiten pierden el sitio cada 10,9 s (visto en el código, sin
   medir en el original).

## Si cambia Grillo.html

    node Tests/Grillo/make_tables.js Resources/Grillo/Grillo.html Source/Engine/Grillo
    node Tests/Grillo/make_demo.js Resources/Grillo/Grillo.html Resources/Grillo/GrilloDemo.json

El primero rehace las tablas de mandos, filtros, moduladores, efectos y punch-in
(`GrilloTables.cpp` y `GrilloIds.h`); el segundo, el proyecto con el que arranca.
Lo que cambie en el motor hay que traducirlo a mano y volver a comparar. Si la
página deja poner valores mayores que antes (tempo, largos, desplazamientos…),
sube también sus topes en `GrilloProject.cpp`: lo que pase de ahí se recorta.
