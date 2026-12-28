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
