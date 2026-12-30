# Chameleon: medir el motor

El motor (`Source/Engine/Chameleon/ChameleonEngine.*`, `ChameleonMap.*` y `ChameleonImport.*`) no usa JUCE: se compila y se mide solo en segundos.

    cmake --build build --target Chameleon_motor_test
    build/Chameleon_motor_test                       # acaba en == MOTOR DE CHAMELEON BIEN == o sale con 1
    build/Chameleon_motor_test bucles                # un grupo: leer, bucles, zonas, formas, ligar, voces, importar, sfz o coste
    build/Chameleon_motor_test --sfz <archivo.sfz>…  # qué entiende de esos SFZ y qué no
    build/Chameleon_motor_test --carpeta <carpeta>   # cómo repartiría esa carpeta de WAV

Con la variable `VER=1`, enseña los casos uno a uno. La CI de Windows lo pasa en cada subida.

| Grupo | Qué mide | Límite |
|---|---|---|
| `leer` | En su nota, la muestra sale igual bit a bit. Afinación y ruido de −24 a +36 semitonos, lo que no cabe al subir y los agudos | 0,01 cents; −92 dB; −60 dB; 0,6 dB |
| `bucles` | Un solo ciclo, cruce de ruido y de un tono, ida y vuelta, Sustain y del revés | −60 dB; 0,6 dB; −80 dB |
| `zonas` | Teclas, fuerza, cruce entre capas, tomas alternas, grupos, sonidos de soltar y pedal | El valor exacto |
| `formas` | Envolventes, los seis filtros contra la curva que se dibuja, encenderlos con la nota puesta, vibrato, Mono, Legato y Glide | 0,05 dB en los filtros |
| `ligar` | Legato entre muestras distintas, con y sin Glide: chasquidos, huecos, ruido del ataque y pasajes rápidos; las zonas con su envolvente, que sigan a los mandos; y mover la envolvente, el final o el bucle de lo que ya suena | Entre −2,2 y +1,6 dB en el cruce; 3 dB de ruido; 5 % en los tiempos |
| `voces` | Robar voces sin chasquido, 120 instrumentos al azar con cualquier tamaño de bloque, y que nadie se quede con una muestra cogida | Diferencia menor de 0,0002; sin infinitos |
| `importar` | Nombres de librerías de verdad, reparto sin huecos, la nota de un sonido, los golpes de un ritmo y ajustar un bucle | 0,08 semitonos; 3 ms |
| `sfz` | Un SFZ con de todo, cambios de articulación por tecla y 4000 textos rotos | Lo que dice el SFZ |
| `coste` | 64 voces en estéreo | Solo informa |

Sanitizadores (Clang 20): los tres `.cpp` y la prueba con `-fsanitize=address,undefined`, y otra vez con `-fsanitize=realtime -DVALLEY_RTSAN` (vigila todo lo que hace el motor al tocar).

`demo_legato.py "<Valley S>" <carpeta> <archivo.sfz>`: una frase suelta, en Mono, en Legato y con Glide, y lo que baja el volumen en cada unión.

Dentro de Valley: `VALLEY_SELFTEST_SOLO=chameleon`. Incluye las pruebas de uso: volver de la biblioteca, que lo que se toca sea lo que se ve, y que cada mando cambie lo que suena o diga por qué no. Con `VALLEY_CHAMELEON_LIBRERIA=<carpeta>` prueba además una librería de verdad (o un SFZ) y deja una captura.

Los del mundo y experimentales: `python3 Tests/Chameleon/mundo.py <repositorios> <Chameleon_motor_test> Resources/Chameleon/Library.json` los vuelve a poner en el catálogo. Los repositorios se clonan en una carpeta, cada uno con su nombre y en la versión que dice el script. Con `VALLEY_CHAMELEON_CATALOGO=<esa carpeta>`, la autoprueba de Chameleon los baja de un servidor local, los abre, los toca y deja lo que suena en `catalogo/` (en crudo, 16 bits, estéreo, 48 kHz). `Chameleon_motor_test --sf2 <archivo> <carpeta>` saca un SoundFont.
