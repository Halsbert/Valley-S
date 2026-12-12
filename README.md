# Valley S.

DAW centrado en producir, que combina lo mejor de Logic Pro X y Ableton Live.
Hecho con [JUCE](https://juce.com) y [Tracktion Engine](https://github.com/Tracktion/tracktion_engine).

## Compilar en Windows

Requisitos: Git, Visual Studio 2022 (con «Desarrollo para el escritorio con C++») y CMake.

```
git submodule update --init --recursive
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release --target ValleyS
```

El programa queda en `build\ValleyS_artefacts\Release\Valley S.exe`.

También se compila solo en GitHub cada vez que se suben cambios a `main`:
pestaña **Actions** → la última ejecución → **Artifacts** → `ValleyS-Windows`.

## Atajos

| Tecla | Acción |
|---|---|
| Espacio | Reproducir / parar |
| Enter | Volver al inicio |
| R | Grabar en la pista seleccionada |
| C | Activar / desactivar el ciclo |
| K | Metrónomo |
| A W S E D F T G Y H U J K | Tocar notas (como el Musical Typing de Logic) |
| Z / X | Bajar / subir octava |
| Supr | Borrar clips seleccionados |
| Ctrl+C / Ctrl+V | Copiar / pegar (en el cursor y la pista seleccionada) |
| Ctrl+D | Duplicar clips detrás |
| Ctrl+A | Seleccionar todos los clips |
| Ctrl+Z / Ctrl+Mayús+Z | Deshacer / rehacer |
| Ctrl+N / Ctrl+O | Nuevo / abrir proyecto |
| Ctrl+S / Ctrl+Mayús+S | Guardar / guardar como |

## Ratón en el timeline

- **Doble clic** en una pista vacía: crea un clip de un compás.
- **Arrastrar** un clip: moverlo (también a otra pista). **Alt + arrastrar**: copiarlo.
- **Borde derecho** del clip: alargar o acortar.
- **Ctrl** mientras arrastras: sin ajuste a la rejilla.
- **Parte alta de la regla**: arrastra para marcar el ciclo; clic sobre él para activarlo o desactivarlo.
- **Parte baja de la regla**: mover el cursor.
- **Ctrl + rueda**: zoom. **Mayús + rueda**: desplazamiento horizontal.
- **▸ n** en un clip: despliega la carpeta de tomas; clic en una toma para elegir cuál suena.
- **Clic derecho** en un clip: copiar, duplicar, borrar, tomas.

## Piano roll

Doble clic en un clip MIDI para abrirlo en la pestaña **Piano roll** (abajo).

- **Doble clic** en vacío: nota nueva del tamaño de la rejilla. Doble clic en una nota: borrarla.
- **Arrastrar** una nota: moverla (tiempo y tono). **Alt + arrastrar**: copiar. **Borde derecho**: duración.
- **Recuadro** en vacío: seleccionar varias. **Mayús**: añadir a la selección.
- **Flechas**: ↑↓ un semitono (Mayús: octava), ←→ un paso de rejilla.
- **Q**: cuantizar a la rejilla. **Supr**: borrar. **Ctrl+C / V / D / A**: copiar, pegar, duplicar, todo.
- **Carril de velocidad**: arrastra sobre las barras para cambiarla (Mayús: varias a la vez).
- **Funciones MIDI ▾**: cuantizar (con fuerza), humanizar, transponer, velocidad (fijar, sumar, escalar),
  legato, fijar duración, invertir. Actúan sobre la selección, o sobre todo el clip si no hay nada seleccionado.
- **Automatización**: elige el parámetro y dibuja: clic añade un punto, arrastrar lo mueve, doble clic lo borra.
- **Rueda**: subir/bajar tonos. **Mayús + rueda**: horizontal. **Ctrl + rueda**: zoom. **Alt + rueda**: altura de las notas.
- El **separador** entre las pistas y el panel de abajo se puede arrastrar.

## Estructura

```
Source/
  Main.cpp                 Arranque de la aplicación
  Common.h                 Colores y utilidades compartidas
  Engine/
    AudioEngine            Motor, proyecto, instrumento, tempo
    AudioDeviceHelper      Diagnóstico y reparación del audio
    MidiFunctions          Cuantizar, humanizar, transponer, legato...
  UI/
    MainComponent          Ventana principal y atajos
    TransportBar           Barra superior (transporte, tempo, metrónomo)
    TrackArea              Pistas y timeline
    DevicePanel            Franja inferior: pestañas Instrumento / Piano roll y teclado
    PianoRoll              Editor de notas, velocidad y automatización
    AudioSettingsWindow    Ajustes de audio con diagnóstico
    ValleyLookAndFeel      Aspecto visual
```

## Hoja de ruta

- [x] Fase 0: esqueleto (transporte, pista con sinte, teclado, guardar/abrir)
- [x] Fase 1: clips MIDI en el timeline, grabación (sustituir / mezclar / tomas),
      cuenta atrás, cuantización al grabar, ciclo, varias pistas, zoom, carpetas de tomas
- [x] Fase 2: piano roll
  - Funciones MIDI de Logic (cuantizar, **humanizar**, transponer, velocidad, legato…)
  - Automatización de parámetros al estilo Ableton dentro del piano roll
- [ ] Pendiente de la fase 2: que la automatización se mueva con el clip (ahora es de la pista)
- [ ] Fase 3: sampler con time-stretch al estilo Ableton
- [ ] Fase 4: instrumentos propios
- [ ] Fase 5: efectos propios
- [ ] Fase 6: mezclador y exportación
- [ ] Más adelante: grabación de audio con comping completo (elegir trozos de cada toma, como el Quick Swipe Comping de Logic)

## Licencias

Tracktion Engine (GPLv3/comercial) y JUCE (AGPLv3/comercial). Para uso personal
o código abierto no hay coste; para venderlo hay que revisar sus licencias.
