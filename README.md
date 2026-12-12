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

## Proyectos y exportación

- **Archivo ▾**: nuevo, abrir, **abrir reciente**, guardar, guardar como y **exportar**.
- **Autoguardado** cada 2 minutos. Si Valley S. se cierra de golpe, al abrirlo te ofrece recuperar el trabajo.
- **Exportar** (Ctrl+E): WAV (16 o 24 bits) o MP3 (128, 192 o 320 kbps), a 44,1 o 48 kHz,
  toda la canción o solo el ciclo. Por defecto se guarda en `Música\Valley S`.
- La **automatización** de un clip viaja con él al moverlo, copiarlo, duplicarlo o pegarlo, y se borra con él.
- **Doble clic en el nombre** de un clip para renombrarlo.
- **Compás** (2/4, 3/4, 4/4, 6/8…) junto al tempo.
- **Autoprueba**: `"Valley S.exe" --selftest carpeta` crea un proyecto completo, lo guarda, lo reabre,
  comprueba que no se pierde nada y exporta a WAV y MP3. Se ejecuta sola en cada compilación de GitHub.

## Piano roll

Doble clic en un clip MIDI para abrirlo en la pestaña **Piano roll** (abajo).

**Herramientas** (botón de herramienta, **Esc** o **clic derecho** sobre las notas, como en Logic):
Puntero, Lápiz (clic crea y arrastrando das la duración), Goma, Tijeras (corta en la rejilla),
Pegamento (une notas del mismo tono), Velocidad (arrastrar arriba/abajo), Silenciar y Pincel (pinta en la rejilla).

- Las notas nuevas usan la **duración y velocidad de la última** nota tocada o editada (como en Logic).
- La **posición** se ajusta a la rejilla; la **duración** es libre (opción en **Clip ▾** para ajustarla).
  **Ctrl** invierte el ajuste mientras arrastras.
- Al arrastrar aparece una **etiqueta** con nota, posición, duración y velocidad.
- Puntero: doble clic en vacío crea nota; doble clic en una nota la borra. Alt + arrastrar copia.
- Clic en el **teclado lateral**: suena y selecciona todas las notas de ese tono.
- **Flechas**: ↑↓ semitono (Mayús: octava), ←→ un paso. **Q**: cuantizar. **Supr**: borrar. **Ctrl+C / V / D / A**.
- **Carril de velocidad**: arrastra sobre las barras (Mayús: varias).
- **Clip ▾**: cuantización **no destructiva** con fuerza, **swing**, **escala** (la rejilla marca sus notas)
  y el ajuste de duración a la rejilla.
- **Funciones MIDI ▾**: cuantizar, humanizar, transponer, velocidad, legato, duración, invertir,
  repetir notas (Note Repeat), quitar solapamientos, borrar duplicadas y cuantizar a escala.
- **Automatización**: elige el parámetro y dibuja (clic añade, arrastrar mueve, doble clic borra).
- **Rueda**: tonos. **Mayús + rueda**: horizontal. **Ctrl + rueda**: zoom. **Alt + rueda**: altura de las notas.

## Estructura

```
Source/
  Main.cpp                 Arranque de la aplicación
  Common.h                 Colores y utilidades compartidas
  Engine/
    AudioEngine            Motor, proyecto, instrumento, tempo
    AudioDeviceHelper      Diagnóstico y reparación del audio
    MidiFunctions          Cuantizar, humanizar, transponer, legato...
    Exporter               Exportar a WAV y MP3 (LAME)
    SelfTest               Autoprueba (--selftest)
  UI/
    MainComponent          Ventana principal y atajos
    TransportBar           Barra superior (transporte, tempo, metrónomo)
    TrackArea              Pistas y timeline
    DevicePanel            Franja inferior: pestañas Instrumento / Piano roll y teclado
    PianoRoll              Editor de notas, velocidad y automatización
    ExportWindow           Ventana de exportación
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
- [x] Repaso de la escritura MIDI de Logic (herramientas, última duración/velocidad, etiqueta de ayuda,
      cuantización no destructiva, swing, escalas, Note Repeat…)
- [x] «Ponernos en serio»: guardar/abrir comprobado, autoguardado y recuperación, recientes,
      exportar a WAV/MP3, automatización que viaja con el clip, renombrar clips, compás
- [ ] Más adelante: actualizaciones automáticas desde la app (instalador + versiones)
- [ ] Fase 3: sampler con time-stretch al estilo Ableton
- [ ] Fase 4: instrumentos propios
- [ ] Fase 5: efectos propios
- [ ] Fase 6: mezclador y exportación
- [ ] Más adelante: grabación de audio con comping completo (elegir trozos de cada toma, como el Quick Swipe Comping de Logic)

## Licencias

Tracktion Engine (GPLv3/comercial) y JUCE (AGPLv3/comercial). Para uso personal
o código abierto no hay coste; para venderlo hay que revisar sus licencias.
