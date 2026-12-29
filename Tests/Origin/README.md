# ORIGIN: medir el motor y comprobar que los proyectos antiguos suenan igual

`medir.py` toca ORIGIN de verdad, bloque a bloque y sin tarjeta, y analiza el audio. El programa solo toca y guarda
(`--origin-probe`, en `Source/UI/OriginProbe.inc`); las cuentas están en Python. Necesita `numpy` 2 y `scipy`.

    python Tests/Origin/medir.py "<Valley S>" <carpeta> --rapido      # un minuto: lo que no puede cambiar
    python Tests/Origin/medir.py "<Valley S>" <carpeta>               # todo, unos seis minutos
    python Tests/Origin/medir.py "<Valley S>" <carpeta> aliasing clics

Con `--rapido` acaba en `== ORIGIN COMO LA REFERENCIA ==` o dice qué ha cambiado y sale con 1. La CI de Windows lo pasa en cada subida.

| Grupo | Qué mide | Contra la referencia |
|---|---|---|
| `inventario` | Parámetros, presets, tiempo de carga y memoria | Ids, orden, recorridos y opciones: idénticos (`parametros.tsv`). Se puede añadir al final |
| `afinacion` | Error en cents de 6 motores, de C1 a C8 | Menos de 0,1 cents |
| `continua` | Continua, repetibilidad y tamaño de bloque | Mismo audio con 64, 128, 256, 441 y 512 |
| `presets` | Los 31, con la misma frase: LUFS, cinco bandas, anchura, continua y cola | ±0,1 dB, ±0,35 s de cola |
| `proyectos` | Ocho proyectos guardados con la versión del 28-12-2026 | Mismos valores y curvas; exportación a ±0,1 dB |
| `deshacer` | Ocho gestos de la ventana: mando, opción, preset, A/B, azar, dibujar | Vuelve lo que suena y lo que se guarda |
| `azar` | Todos los mandos al azar, a tres frecuencias | Sin NaN, sin notas mudas, sin pasar de 0 dBFS |
| `aliasing`, `filtros`, `clics` | Lo que dice su nombre (`docs/ORIGIN_2.md`, §3) | Solo informan |
| `cpu` | Coste de cada pieza: media, mediana, p99 y máximo | Solo informa |

## ORIGIN 2
    python Tests/Origin/medir_motor.py build/Origin_motor_test <carpeta> [grupos]     # el motor suelto: tres minutos, sin compilar Valley
    python Tests/Origin/medir_motor.py "<Valley S>" <carpeta> [grupos]                # el instrumento entero, con los mismos trabajos y límites

Acaba en `== MOTOR DE ORIGIN 2 BIEN ==` o dice qué no llega y sale con 1. Los límites son los de `docs/ORIGIN_2.md`, §7, y no se aflojan para que pase.

| Grupo | Qué mide | Límite |
|---|---|---|
| `afinacion` | De C1 a C8, a 44,1, 48 y 96 kHz | 0,1 cents |
| `nivel` | Mismo audio con cualquier bloque, techo de la salida, forma de las tablas y continua | −120 dBFS; 0 dBFS y −40 dB; 0,1 dB; −60 dBFS |
| `filtros` | Corte real de los diez filtros y afinación al autooscilar | 3 % hasta 16 kHz |
| `rutas` | Los dos filtros en serie y en paralelo, cada fuente por su sitio, que lo que no hace nada no cambie nada, y los modelos nuevos (Morph, vocales, Comb) | Las curvas, a 0,5 dB; las fuentes juntas y sumadas aparte, −90 dB; Comb, 1 cent |
| `saturacion` | Aliasing, continua, volumen, cuerpo frente a filo, fundamental de los graves, picos y Dynamics de las tres curvas | −55 dB en C8; −60 dB; 3 LU; Warm, más cuerpo que saturándolo todo |
| `clics` | Ciento ochenta y siete cosas que se tocan o se mueven con la nota puesta, cada una en cuatro momentos de la onda | −80 dBFS por encima de 9 kHz (si lo nuevo ya trae agudos, 3 dB más que ellos) |
| `mandos` | Que cada mando, cada origen y cada destino de la matriz cambien el sonido (566 casos) | −60 dB de diferencia como poco |
| `descanso` | Que el techo de la salida no se acuerde de lo de antes de un silencio, y que una nota en la primera muestra de la canción suene como las demás, también con un comb o con todo encendido | 0,05 dB; −100 dBFS |
| `azar` | 600 ajustes al azar | Sin NaN, sin notas mudas, sin pasar de 0 dBFS |
| `aliasing` | Las 19 tablas, de C2 a G7; y los filtros con el Drive a fondo, resonando, los dos seguidos y con la saturación, de C2 a C8 | −70 dB las tablas; −55 los filtros |
| `modulacion` | PM, FM, AM, Ring, Sync, Bend, Asym, Formant y Fold, solos y mezclados, de C2 a C7 y a 44,1, 48 y 96 kHz; que PM y FM no desafinen; que Bend y Asym no cambien el volumen; y 400 cadenas de tres osciladores al azar | −60 dB; 0,1 cents; 3 dB al 50 %; en las cadenas, el 95 % por debajo de −60 |
| `barridos` | Un LFO de 11 Hz que recorre medio mando, en treinta y tres destinos: todo lo que suena se repite cada vuelta, y lo que no, es ruido del movimiento | De −50 a −80 dB, según el destino (Tilt, −40) |
| `matriz` | Curve, Via y Bypass, frente a la cuenta; y que quitar una ruta no mueva las demás | −90 dBFS |
| `transporte` | LFO y secuenciador con saltos, bucles, tres tempos y doce horas de canción, frente a haber estado siempre ahí | −80 dBFS |
| `secuencia` | Lo que vale y lo que dura cada paso, con siete divisiones, Swing y Glide | 0,1 dB; 0,5 ms |
| `dibujos` | LFO de puntos libres: rectas, curvas, saltos, punto de bucle, Delay y Rise, frente a la cuenta | 1 % |
| `seguidor`, `lfos` | Lo que vale el Follower; el LFO dibujado, Once y Smooth | 5 %; 4 % |
| `efectos` | Que apagados o sin Mix no hagan nada, los dos carriles en fase, el EQ y los cruces frente a su curva, el Drive limpio y al mismo volumen, y el orden | −90 dB; 0,3 dB; −55 dB; 3 LU |
| `colas` | Tiempos del Delay y de la Reverb, Tails (también en el carril B), silencio al final y todo a tope 20 s | 0,05 ms; 12 %; 0 dBFS |
| `graves` | Lo que hay por debajo de 60 Hz después de cada efecto estéreo: en el centro y entero | Los lados, −20 dB; 0,5 dB (los cuatro juntos, 1) |
| `fuentes` | Harmonic (Tilt, Odd/Even, Stretch), las ocho texturas, Density, Seed y Unison | Tilt a 0,1 dB; pares, −80 dB; Density cambia menos de 3 dB el volumen; misma semilla, −120 dBFS; unison, ±1,5 dB y los lados a 1 dB |
| `deriva` | El golpe repetido con Drift y Variance a cero, y la media de la afinación en 20 s con Drift | −120 dBFS; 1 cent |
| `tope` | Lo que cuestan las peores combinaciones | Doce veces lo de ocho voces normales |
| `banco` | Lo que se pide de cada uno de los seis sonidos del encargo (`docs/ORIGIN_2.md`, §13) | Los de esa tabla |
| `variaciones` | 192 variaciones de los presets: volumen, picos, que sean distintas, que la semilla las repita y que cada candado guarde lo suyo | 7,5 dB; 0 dBFS; la misma semilla, bit a bit |
| `cpu` | Coste de 1 a 16 voces: media, mediana y p99 | Solo informa |

- `VALLEY_SELFTEST_SOLO=origin "Valley S" --selftest <carpeta>`: presets, guardar y abrir, deshacer, A/B, Compare, y los gestos de la ventana (arrastrar, Shift, escribir valores).
- `presets_origin2.py <Origin_motor_test> <carpeta>`: escribe `Resources/Origin/Origin2Presets.json`. El volumen de cada preset sale de medirlo (los que no han
  cambiado conservan el suyo); los sonidos se cambian ahí, no en el JSON.
- `demo_origin2.py "<Valley S>" <carpeta> [fase]`: una frase con cada preset (WAV y MIDI) y la comparación con el ORIGIN de siempre, igualados en volumen. Con `2`, solo las fuentes nuevas; con `3`, los filtros y las tres curvas de la saturación al mismo volumen; con `4`, los efectos, uno a uno; con `5`, el banco de escucha y sus parejas A/B.
- `muestras_libres.py <copia de VCSL>`: hace las dos grabaciones de fábrica (`Resources/Origin/Samples`), de dominio público (CC0).
- `"Valley S" --demo-origin2 [preset] --virtual`: lo abre sonando, con su ventana. `VALLEY_ESTRES_MAS=origin2` lo aprieta en la prueba de estrés.
- Capturas: un trabajo con `{"jobs":[],"captures2":{"preset":4,"scales":[1.0,1.5,2.0],"tab":2}}` (`tab`: 0 y 1, los filtros; 2, la saturación; `set`, mandos por su id).

## Los proyectos antiguos
`proyectos/*.valleys` se guardaron con el motor de antes de ORIGIN 2: automatización, rutas, muestra externa, Granite Keys, A/B, Legato con afinación propia,
arpegio y todo encendido. **No se vuelven a crear ni se editan:** si uno deja de sonar igual, el fallo está en el cambio. La ruta de la muestra se guarda como
`@MUESTRA@` y se pone al vuelo.

## Cambiar la referencia
`--guardar` reescribe `parametros.tsv` y `referencia.json`. Solo cuando el cambio de sonido es a propósito, con todos los grupos, y explicándolo en el commit.

## Otras pruebas
- `forge_test.cpp` y `slices_test.cpp`: las tablas del Forge y los trozos de Resample, sueltos (CMake: `Origin_forge_test` y `Origin_slices_test`).
- `sanitizar.sh <compilación con Ninja> <rtsan|asan> <carpeta>`: con los sanitizadores, en Linux. Tiene que dar 0 avisos.
- `"Valley S" --origin-test --virtual 128`: ORIGIN dentro del DAW, con automatización, cambios de preset y reabrir. **No falla si hay bloques tarde:** mira `late=`.
- `VALLEY_ESTRES_MAS=origin "Valley S" --stress 90 --virtual`: estrés apretando ORIGIN.
- `"Valley S" --demo-origin [preset] --virtual`: lo abre sonando, con su ventana.
- Capturas de todas las páginas: un trabajo con `{"jobs":[],"captures":{"preset":1,"sizes":[[1280,850,1.0]]}}`.
