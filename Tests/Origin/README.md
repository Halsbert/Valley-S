# ORIGIN: medir el motor

`medir_motor.py` toca ORIGIN y analiza el audio: el motor suelto, o el instrumento de verdad dentro de Valley, bloque a bloque y sin tarjeta
(`--origin-probe`, en `Source/UI/Origin2/OriginProbe.cpp`). Necesita `numpy` 2 y `scipy`.

En los archivos, los identificadores y las opciones sigue llamándose «origin2»: fue el segundo. El primero se borró el 29-12-2026.

    python Tests/Origin/medir_motor.py build/Origin_motor_test <carpeta> [grupos]     # el motor suelto: tres minutos, sin compilar Valley
    python Tests/Origin/medir_motor.py "<Valley S>" <carpeta> [grupos]                # el instrumento entero, con los mismos trabajos y límites

Acaba en `== MOTOR DE ORIGIN BIEN ==` o dice qué no llega y sale con 1. Los límites son los de `docs/ORIGIN_2.md`, §7, y no se aflojan para que pase.

| Grupo | Qué mide | Límite |
|---|---|---|
| `afinacion` | De C1 a C8, a 44,1, 48 y 96 kHz | 0,1 cents |
| `nivel` | Mismo audio con cualquier bloque, techo de la salida, forma de las tablas y continua | −120 dBFS; 0 dBFS y −40 dB; 0,1 dB; −60 dBFS |
| `filtros` | Corte real de los diez primeros filtros y afinación al autooscilar | 3 % hasta 16 kHz |
| `modelos` | Los 113 modelos: lo que suena, frente a la curva que dibuja la ventana | 1 dB en todos los armónicos |
| `inclinacion` | La pendiente de los que dicen cuánto caen | 1,5 dB por octava; 3 desde 18 |
| `tonos` | Afinación de los que autooscilan y de las cuerdas y los cuerpos, de C2 a C8 y a 44,1, 48 y 96 kHz | 20 cents; 6 cents |
| `propios` | Lo que es solo de cada uno: bandas de Ring Mod y Frequency Shifter, la vuelta de Barber Pole, los reflejos de Sample & Hold, lo que duran las salas, Low Pass Gate y Fat | Los de cada línea |
| `relevo` | 170 cambios de modelo con la nota puesta | −80 dBFS, o 3 dB más que lo que ya sonaba |
| `manos` | Cutoff, Resonance y Morph moviéndose en todos, que hagan algo, el nivel al elegirlos y que el bloque dé igual | 60 dB por debajo; −45 dB; de −20 a +6 dB; −110 dBFS |
| `dentro` | Aliasing con 18 dB de Drive, de C5 a C7 | −50 dB |
| `coste` | Lo que cuesta cada modelo, frente a la tabla que usa el tope de CPU (`VER_COSTES=1` los escribe) | Un factor de 1,6 |
| `rutas` | Los dos filtros en serie y en paralelo, cada fuente por su sitio, que lo que no hace nada no cambie nada, y los modelos nuevos (Morph, vocales, Comb) | Las curvas, a 0,5 dB; las fuentes juntas y sumadas aparte, −90 dB; Comb, 1 cent |
| `saturacion` | Aliasing, continua, volumen, cuerpo frente a filo, fundamental de los graves, picos y Dynamics de las tres curvas | −55 dB en C8; −60 dB; 3 LU; Warm, más cuerpo que saturándolo todo |
| `clics` | Ciento ochenta y siete cosas que se tocan o se mueven con la nota puesta, cada una en cuatro momentos de la onda | −80 dBFS por encima de 9 kHz (si lo nuevo ya trae agudos, 3 dB más que ellos) |
| `mandos` | Que cada mando, cada origen y cada destino de la matriz cambien el sonido (566 casos) | −60 dB de diferencia como poco |
| `descanso` | Que el techo de la salida no se acuerde de lo de antes de un silencio, y que una nota en la primera muestra de la canción suene como las demás, también con un comb o con todo encendido | 0,05 dB; −100 dBFS |
| `azar` | 600 ajustes al azar | Sin NaN, sin notas mudas, sin pasar de 0 dBFS |
| `aliasing` | Las 19 tablas, de C2 a G7; y los filtros con el Drive a fondo, resonando, los dos seguidos y con la saturación, de C2 a C8 | −70 dB las tablas; −55 los filtros |
| `modulacion` | PM, FM, AM, Ring, Sync, Bend, Asym, Formant y Fold, solos y mezclados, de C2 a C7 y a 44,1, 48 y 96 kHz; que PM y FM no desafinen; que Bend y Asym no cambien el volumen; y 400 cadenas de tres osciladores al azar | −60 dB; 0,1 cents; 3 dB al 50 %; en las cadenas, el 95 % por debajo de −60 |
| `barridos` | Un LFO de 11 Hz que recorre medio mando, en cuarenta y siete destinos: todo lo que suena se repite cada vuelta, y lo que no, es ruido del movimiento | De −50 a −80 dB, según el destino (Tilt, −40) |
| `matriz` | Curve, Via y Bypass, frente a la cuenta; y que quitar una ruta no mueva las demás | −90 dBFS |
| `transporte` | LFO y secuenciador con saltos, bucles, tres tempos y doce horas de canción, frente a haber estado siempre ahí | −80 dBFS |
| `secuencia` | Lo que vale y lo que dura cada paso, con siete divisiones, Swing y Glide | 0,1 dB; 0,5 ms |
| `dibujos` | LFO de puntos libres: rectas, curvas, saltos, punto de bucle, Delay y Rise, frente a la cuenta | 1 % |
| `seguidor`, `lfos` | Lo que vale el Follower; el LFO dibujado, Once y Smooth | 5 %; 4 % |
| `efectos` | Que apagados o sin Mix no hagan nada, los dos carriles en fase, el EQ y los cruces frente a su curva, el Drive limpio y al mismo volumen, y el orden | −90 dB; 0,3 dB; −55 dB; 3 LU |
| `insertados` | Los efectos de fuera, con unos de mentira que hacen una cuenta exacta: retardos, carriles, Mix, la matriz, cambios con la nota puesta, colas, bloques y 60 cadenas al azar. Solo con el motor suelto | −200 dB; −80 dBFS por encima de 9 kHz |
| `colas` | Tiempos del Delay y de la Reverb, Tails (también en el carril B), silencio al final y todo a tope 20 s | 0,05 ms; 12 %; 0 dBFS |
| `graves` | Lo que hay por debajo de 60 Hz después de cada efecto estéreo: en el centro y entero | Los lados, −20 dB; 0,5 dB (los cuatro juntos, 1) |
| `fuentes` | Harmonic (Tilt, Odd/Even, Stretch), las ocho texturas, Density, Seed y Unison | Tilt a 0,1 dB; pares, −80 dB; Density cambia menos de 3 dB el volumen; misma semilla, −120 dBFS; unison, ±1,5 dB y los lados a 1 dB |
| `deriva` | El golpe repetido con Drift y Variance a cero, y la media de la afinación en 20 s con Drift | −120 dBFS; 1 cent |
| `tope` | Lo que cuestan las peores combinaciones | Doce veces lo de ocho voces normales |
| `banco` | Lo que se pide de cada uno de los seis sonidos del encargo (`docs/ORIGIN_2.md`, §13) | Los de esa tabla |
| `variaciones` | Cuatro variaciones de cada preset (272): volumen, picos, que sean distintas, que la semilla las repita y que cada candado guarde lo suyo | 7,5 dB; 0 dBFS; la misma semilla, bit a bit |
| `cpu` | Coste de 1 a 16 voces: media, mediana y p99 | Solo informa |

- `VALLEY_SELFTEST_SOLO=origin "Valley S" --selftest <carpeta>`: presets, guardar y abrir, deshacer, A/B, Compare, y los gestos de la ventana (arrastrar, Shift, escribir valores).
- `VALLEY_SELFTEST_SOLO=insertados`: los efectos de la biblioteca metidos en la cadena. Los 27 de Valley, uno a uno, y con `VALLEY_TEST_VST3` también un VST3: sonido, matriz, preset, A/B, proyecto, exportar, automatizar, y la página FX con el ratón. Deja capturas (`origin_dentro_*.png`) y lo que cuesta cada uno.
- `presets_origin2.py <Origin_motor_test> <carpeta>`: escribe `Resources/Origin/Origin2Presets.json`. El volumen de cada preset sale de medirlo (los que no han
  cambiado conservan el suyo); los sonidos se cambian ahí, no en el JSON.
- `demo_origin2.py "<Valley S>" <carpeta> [fase]`: una frase con cada preset (WAV y MIDI). Con `2`, solo las fuentes nuevas; con `3`, los filtros y las tres curvas de la saturación al mismo volumen; con `4`, los efectos, uno a uno; con `5`, el banco de escucha y sus parejas A/B; con `6`, los presets de los filtros nuevos y la misma frase por un modelo de cada familia; con `7`, cuatro presets, tal cual y con efectos de la biblioteca dentro.
- `muestras_libres.py <copia de VCSL>`: hace las dos grabaciones de fábrica (`Resources/Origin/Samples`), de dominio público (CC0).
- `"Valley S" --demo-origin2 [preset] --virtual`: lo abre sonando, con su ventana. `VALLEY_ESTRES_MAS=origin2` lo aprieta en la prueba de estrés, y `VALLEY_ESTRES_MAS=insertados`, los efectos de fuera (con `VALLEY_TEST_VST3`, también un VST3).
- Capturas: un trabajo con `{"jobs":[],"captures2":{"preset":4,"scales":[1.0,1.5,2.0],"tab":2}}` (`tab`: 0 y 1, los filtros; 2, la saturación; `set`, mandos por su id). Con `"models":[0,17,112]`, el panel del filtro con cada uno de esos modelos, en hojas.
- Trabajos que no suenan: `{"models":1}` escribe la tabla de los modelos en `modelos.jsonl`, y `{"name":"x","curve":[100,1000],"set":{…}}`, lo que dibuja la ventana a esas frecuencias, en `curvas.jsonl`. Los filtros dibujados van en `"filters":["…","…"]`, y los efectos de la biblioteca (solo dentro de Valley), en `"inserts":[{"type":"valleyVortex","set":{"Pitch":110},"mod":[["LFO 2","Pitch",30]],"lane":1,"mix":60}]`.

## Granite Keys
Un instrumento antiguo que ya no se ofrece, pero que los proyectos que lo llevan siguen abriendo. Lleva lo que queda del primer motor de ORIGIN
(`Source/Engine/Effects/GraniteKeys*.inc`).

    python Tests/Origin/medir.py "<Valley S>" <carpeta>

Abre `proyectos/granite-keys.valleys`, lo exporta y lo compara con `referencia.json`: los mismos valores y ±0,1 dB. Acaba en `== GRANITE KEYS COMO LA REFERENCIA ==`.
**El proyecto y la referencia no se vuelven a crear:** si deja de sonar igual, el fallo está en el cambio.

## Otras pruebas
- `sanitizar.sh <compilación con Ninja> <rtsan|asan> <carpeta>`: con los sanitizadores, en Linux. Tiene que dar 0 avisos.
