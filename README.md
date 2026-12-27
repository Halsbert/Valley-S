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
| Mayús+A | Modo automatización en las pistas (la A sola toca un Do) |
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

## Automatización en las pistas (como Ableton)

- **Automatización** (botón o **Mayús+A**): cada pista muestra su curva encima de los clips.
- El parámetro que se ve es **el último mando que tocas** de esa pista; además, cada cabecera tiene
  su **selector de parámetro** (los que ya tienen automatización llevan **●**).
- **Clic** en vacío: añade un punto. **Arrastrar** un punto: moverlo (Ctrl: sin rejilla).
  **Doble clic**: borrarlo. **Arrastrar en vacío**: seleccionar varios y moverlos juntos.
  **Mayús+clic**: añadir o quitar de la selección. **Supr**: borrar los seleccionados.
- **Grabar**: con el modo activo y el transporte en marcha, mueve un mando y se graba mientras lo
  sostienes (modo «touch»).
- **Clic derecho** en la cabecera: ver el parámetro en un **carril aparte** (varios a la vez,
  × para quitarlo) o borrar toda su automatización.
- **Curvas**: **Alt + arrastrar** un tramo entre dos puntos lo curva (subir el ratón lo abomba hacia arriba);
  **Alt + doble clic** lo deja recto. Funciona igual en el piano roll y en las envolventes de clip.

## Proyectos y exportación

- **Archivo ▾**: nuevo, abrir, **abrir reciente**, guardar, guardar como y **exportar**.
- **Autoguardado** a los 30 segundos de cada cambio, con las **5 últimas copias**.
  **Archivo ▾ → Recuperar autoguardado** las muestra con fecha y hora (sirve aunque hayas salido sin guardar).
  Si Valley S. se cuelga, al abrirlo te ofrece recuperar la última.
- Se puede abrir un proyecto pasándolo al programa (p. ej. doble clic en un `.valleys`).
- **Exportar** (Ctrl+E): WAV (16 o 24 bits) o MP3 (128, 192 o 320 kbps), a 44,1 o 48 kHz,
  toda la canción o solo el ciclo. Por defecto se guarda en `Música\Valley S`.
- La **automatización** de un clip viaja con él al moverlo, copiarlo, duplicarlo o pegarlo, y se borra con él.
- **Clic derecho → Renombrar** para cambiar el nombre de un clip.
- **Compás** (2/4, 3/4, 4/4, 6/8…) junto al tempo.
- **Autoprueba**: `"Valley S.exe" --selftest carpeta` crea un proyecto completo, lo guarda, lo reabre,
  comprueba que no se pierde nada y exporta a WAV y MP3. Se ejecuta sola en cada compilación de GitHub.

## Audio y warp (como Ableton)

- **Arrastra archivos de audio** (WAV, MP3, AIFF, FLAC, OGG) desde el explorador al timeline, o **Archivo ▾ → Importar audio** (Ctrl+I).
  Van a una pista de audio (si no hay una debajo, se crea). **+ Pista** permite crear pistas de instrumento o de audio.
- Los audios largos (loops, canciones) se **warpean** solos al tempo del proyecto: se detecta su BPM y el clip pasa a durar lo que toca.
- Doble clic en un clip de audio abre la pestaña **Clip de audio**:
  - **Warp** y modo: **Beats** (baterías), **Tones** (voces, bajos), **Texture** (pads, ruidos),
    **Re-Pitch** (el tono sigue a la velocidad, como un vinilo), **Complex** y **Complex Pro** (mezclas, voces).
  - Ajustes de cada modo, como en Ableton:
    - **Beats**: *Preservar* (transitorios o rejilla de 1 compás a 1/32), *Bucle* (sin bucle, adelante,
      ida y vuelta) y *Envolvente* (fundido de cada trozo).
    - **Texture**: *Grano* (tamaño, en ms) y *Flux* (aleatoriedad).
    - **Complex Pro**: *Formantes* (cuánto se conserva el timbre al transponer: voces sin efecto ardilla)
      y *Envolvente* (detalle del timbre; más bajo para sonidos agudos).
  - Los **golpes detectados** se ven como rayitas bajo la onda (más altas cuanto más fuertes).
  - **BPM del audio**: detectar, ÷2, ×2 o escribirlo.
  - **Marcadores de warp**: doble clic añade uno, arrastrar encaja ese punto donde quieras (se ajusta a semicorcheas; Ctrl: libre), doble clic sobre uno lo borra.
  - **Transponer** (semitonos y cents) sin cambiar el tempo, **ganancia**, **fundidos**, **reverse** y **loop**.
  - **Inicio y fin del sample** (banderas verde y roja en la regla) y **zona de loop** (barra ámbar): se arrastran.
  - **Desplazar ◀ ▶** (Nudge): mueve el contenido del clip una semicorchea (Ctrl: un poco).
  - **Clic derecho** en la onda: warp desde aquí (recto), **warp como loop de 1/2/4/8/16 compases**,
    cuantizar marcadores, poner el inicio o el final aquí.
  - **Envolventes**: ganancia, panorama y **transposición** del clip, y volumen/panorama de la pista.
    Se dibujan como en Ableton (clic añade, arrastrar mueve, doble clic borra) y viajan con el clip.
    **Desligada**: lo dibujado en el primer tiempo/compás(es) se repite hasta el final del clip.
  - **Groove** (con Beats, Texture o Complex Pro): plantilla de swing y cantidad.
- **Beats, Texture y Complex Pro son propios de Valley S.** (`Source/Engine/Stretch`) y hacen en un solo
  paso el warp, el tempo y el tono (Tracktion encadenaría dos estiradores):
  - **Beats** trocea en cada golpe (o en la rejilla) y dispara cada trozo a su hora y a su velocidad original:
    los ataques no se tocan. Sin estirar, suena idéntico al original.
  - **Texture** es granular (granos de Hann solapados con posición aleatoria según Flux).
  - **Complex Pro** es un vocoder de fase con reconstrucción de fase por montículo (PGHI), estéreo enlazado
    (la imagen no se deshace), golpes secos reproducidos tal cual (sin pre-eco) y tono por remuestreo de
    alta calidad con conservación de formantes («envolvente verdadera», con el detalle ajustado solo a la
    nota en voces y vientos). Sin estirar ni transponer, suena idéntico al original.
  - **Bucles sin costura**: con el clip en loop, los tres modos ven las vueltas como una sola tira
    continua (el final empalma con el principio), así no hay cortes ni bajones al volver al inicio.
  - Cada voz y cada grano leen el original con su propia ventana pequeña, a trozos cortos (como el caché
    de Tracktion): nada de lecturas grandes en el hilo de audio.
- Tones y Re-Pitch usan SoundTouch; Complex usa Signalsmith Stretch.
- Para enchufar estos modos, Valley S. hace tres cambios pequeños en Tracktion al configurar
  (`cmake/PatchTracktion.cmake`).

## Efectos y mezclador

- Pestaña **Dispositivos**: el instrumento y los efectos de la pista seleccionada. **+ Efecto** añade uno
  antes del fader; cada efecto se enciende/apaga (ON), se mueve (< >) y se quita (X). Todos sus mandos se
  pueden automatizar (último parámetro tocado, como el resto).
- Efectos: **Utility**, **Auto Filter**, **Chorus-Ensemble**, **Phaser-Flanger**, **Auto Pan**, **Overdrive**,
  **Redux**, **Gate**, **Limiter** y **Tuner** (afinador).
- **Enrutado como en Logic** (clic derecho en la cabecera de una pista, o en el Mezclador):
  - **Envíos** a buses: en el Mezclador, **+ Envío** elige el bus; al usar un bus aparece su pista **Aux**
    (con su fader y sus efectos). Arrastra el envío para el nivel, clic para cambiar de bus, pasarlo
    **antes del fader (pre)** o quitarlo; doble clic, 0 dB. No deja crear bucles.
  - **Salida** de cada pista: al máster o a un bus (p. ej. toda la batería a un Aux para comprimirla junta).
  - **Track Stack de suma**: Ctrl + clic en varias cabeceras → **Crear Track Stack**. Es una carpeta que
    suma sus pistas, con su fader y sus efectos; el triángulo la pliega. También: Meter en / Sacar del
    Track Stack y Deshacer el Track Stack.
  - **Grupos de mezcla** (1–8): el volumen (conservando las diferencias), el mute y el solo se mueven juntos.
  - **Entrada para grabar** (pistas de audio): la tarjeta, un **bus** o la **salida de otra pista**
    (para grabar un sinte con efectos, un resampleo...).
  - **Bounce in situ…**: pasa a audio la pista (o los clips seleccionados) con o sin sus efectos y su
    volumen/panorama, con cola para reverbs, a una **pista nueva** (la original queda silenciada) o
    **reemplazando**.
- **Plugins externos (VST3)**: **Archivo → Plugins externos (VST3)…** (o **+ Efecto → Buscar plugins…**) abre
  la lista; **Options… → Scan for new or updated VST3 plug-ins** los busca. La búsqueda va en **otro proceso**:
  si un plugin se cuelga, se aparta y Valley S. sigue. Luego aparecen en **+ Efecto → Plugins externos** (por
  fabricante) y, los instrumentos, en **Cambiar** del recuadro del instrumento. **Abrir** (o doble clic en el
  recuadro) muestra su ventana; mover un mando ahí lo deja como «último parámetro tocado» para automatizarlo.
  Se guardan con el proyecto (con sus ajustes) y su latencia se compensa sola. Si falta en el ordenador,
  aparece «No encontrado» y sus ajustes se conservan.
- Pestaña **Mezclador**: una columna por pista con sus efectos, panorama, fader, vúmetro con pico (clic en el
  vúmetro para borrar el pico), mute y solo, y el **Máster** a la derecha (sus efectos también: el Limiter va ahí).

## Grabar audio

- Activa las entradas en **Audio**, elige la entrada en **Grabación ▾ → Entrada de audio** y selecciona una
  pista de audio: queda armada. **R** o el botón rojo graba; con cuenta atrás si está activada.
- Con «Crear tomas», cada pasada sobre un clip se guarda como **toma** (y en ciclo, una por vuelta): el
  distintivo ▸ del clip despliega las tomas; clic en una para elegirla.
- **Comping** (como el Quick Swipe Comping de Logic), en carpetas de tomas de audio y de MIDI:
  - Encima de las tomas está la **barra del comp**: el comp que suena (**Comp 1 ▾**: nuevo, duplicar,
    renombrar, borrar), el botón **QS** (Quick Swipe) y las secciones («T1», «T2»…).
  - Con **QS**: **arrastra sobre una toma** para elegir ese trozo (se quita de las demás). Clic en una toma:
    esa toma para la sección de debajo; doble clic: la toma entera.
  - Dentro de lo elegido, arrastra los **bordes** (nunca quedan huecos) o la **sección entera**; suéltala en
    otra toma para cambiarla de toma. En la barra, los bordes también se arrastran y clic en una sección
    elige su toma (o silencio). **Ctrl** quita el ajuste a la rejilla.
  - En audio, cada unión lleva un **fundido cruzado** automático: 10 ms por defecto, de 0 a 100 ms, con curva
    de potencia constante, lineal o en S (menú del comp → Fundido entre secciones).
  - Sin **QS**: clic elige la toma entera y las asas de los lados **recortan** la toma.
  - Menú del comp (o clic derecho en el clip → Carpeta de tomas): **Aplanar** (un clip por sección, con sus
    fundidos), **Aplanar y unir** (un solo clip), **Exportar/Mover comp o toma a pista nueva** y
    **Desempaquetar** (cada toma a su pista, silenciada).
- Las grabaciones van a la carpeta «<proyecto> - Audio» junto al proyecto (o a Documentos/Valley S/Grabaciones
  si aún no está guardado). «Escuchar la entrada al grabar» está en el mismo menú.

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

## Aspecto: «Precisión»

Interfaz oscura y plana, sin texturas: líneas de 1 px, radio 4 px, acento ámbar (el río de la S) y verde azulado para reproducir (el valle).
Letra **Inter** para la interfaz y **JetBrains Mono** para las cifras (licencia OFL, en `Resources/Fonts`).

- **Barra superior**: menús (Archivo, Edición, Pista, Navegar, Grabar, Mezcla, Ver, Ventana, Ayuda), nombre del proyecto y uso de CPU.
- **Transporte**: botones para mostrar/ocultar inspector, navegador y panel inferior; pantalla con compás·tiempo·división·tick, tiempo, BPM (arrastra o doble clic) y compás (clic); medidor del máster.
- **Inspector** (izquierda): entrada y salida de la pista, instrumento, efectos (con encendido), envíos y su canal.
- **Navegador** (derecha): instrumentos, efectos, plugins VST3, samples y proyectos, con búsqueda. Doble clic o Intro para usarlo en la pista seleccionada.
- **Vista general**: encima de la regla se ve toda la canción como una cordillera; el rectángulo es lo que hay en pantalla. Clic o arrastre para ir a otra parte.
- **Cabeceras de pista**: número, nombre, M/S/R/I, volumen y tipo. R arma la pista para grabar; I escucha la entrada.
- **Barra de estado**: motor, frecuencia y bits, búfer y latencia, dispositivo, entrada y si hay cambios sin guardar.

## Pistas, pista Máster y tempo

- **Pantalla completa**: F11 o Ver → Pantalla completa (Esc para salir).
- **Paneles a tu medida**: arrastra el borde del inspector, del navegador o del panel inferior (flecha doble). El tamaño se recuerda; Ver → Restablecer lo deja como al principio.
- **Aux como en Logic**: las Aux que se crean con los envíos no salen en el arreglo, solo en el mezclador. Pulsa un envío en el inspector y su canal aparece al lado del de la pista. Clic derecho en el envío → «Mostrar su Aux en el arreglo».
- **Clic derecho en el hueco de debajo de las pistas** (o «+ Pista»): pista de instrumento, de audio o Aux, la pista Máster y las pistas ocultas.
- **Clic derecho en una pista**: duplicar (con o sin contenido, Ctrl+Mayús+D), nueva pista debajo, color, subir/bajar, ocultar y lado del crossfader (A/B).
- **Elegir el máster**: un clic en su pista (o en su columna del mezclador) y abajo salen sus efectos; los de la biblioteca van a él con doble clic.
- **Pista Máster (como en Ableton)**: carriles de *tempo de la canción*, volumen, panorama, crossfader y parámetros de los efectos del máster. Con «+» añades carriles.
  - Tempo: clic para poner un punto, arrastra para moverlo (Mayús: fino), doble clic para escribir el BPM exacto. Clic derecho: rampa hasta el siguiente punto o salto. Los clips se quedan en su compás.
- **Bounce in situ de un clip**: clic derecho en un clip de audio o MIDI → «Bounce in situ del clip…». Con pista nueva, se silencia solo ese clip.
- **Favoritos**: en el navegador, la estrella de cada instrumento, efecto o plugin lo pone arriba, en «Favoritos».
- **Plugins**: la ventana se ajusta a lo que ocupa de verdad la interfaz del plugin (p. ej. con la pantalla escalada en Windows) y, si el plugin lo permite, se puede estirar.

## Clips y efectos

- **Bucle de clip (como Logic)**: en el borde derecho de un clip, **arriba** se hace bucle (el contenido se repite, con una muesca en cada vuelta) y **abajo** se cambia la duración. Clic derecho → «Quitar el bucle».
- **Varios clips**: Ctrl o Mayús + clic, o arrastra en vacío para hacer un recuadro.
- **Unir (Ctrl+J)**: los clips MIDI seleccionados de una pista pasan a ser uno; los de audio, un solo archivo en su pista.
- **Tecla 0**: activa o desactiva los clips seleccionados (como en Ableton). Un clip desactivado se ve gris y no suena.
- **Efectos plegables**: doble clic en la cabecera de un efecto (abajo) para plegarlo en una franja, y otra vez para desplegarlo.
- **Orden de los efectos**: arrastra un efecto en el inspector a su nuevo sitio.
- La pista Máster solo enseña sus carriles (tempo, volumen…) con la automatización activada.

## Grabar varias pistas

- **R** arma la pista para grabar; puedes armar varias. Sin ninguna armada, graba la pista seleccionada.
- **I** en una pista de instrumento: suena con el teclado aunque no esté seleccionada. Así puedes tocar un instrumento y grabar su sonido en una pista de audio cuya entrada sea la salida de ese instrumento (arma la pista de audio).
- Arriba de las pistas, **M S R** quitan de golpe todos los mutes, los solos o los armados (se encienden si hay alguno).
- Las ventanas de los plugins quedan siempre delante de Valley S. (salvo minimizadas), pero no delante de otros programas.
- El editor de clip de audio sigue al clip en el que haces clic.

## Efectos de mezcla

- **EQ Eight**: 8 bandas (cortes de 12 y 48 dB/oct, estantes, campana, notch) con curva y analizador. Arrastra los puntos (frecuencia y ganancia), rueda para la Q, doble clic para encender o apagar una banda; abajo, los mandos de la banda elegida.
- **Compressor**: umbral, ratio, ataque, liberación, codo, ganancia, detector pico/RMS, filtro del sidechain y mezcla. **Sidechain** desde otra pista (arriba en la caja) y medidor de reducción.
- **Glue Compressor**: compresor de bus con ratios 2/4/10, ataques y liberaciones por pasos (con «Auto»), rango, soft clip y sidechain.
- **Delay**: estéreo, sincronizado al tempo o en ms, ping-pong, filtro en la realimentación y modulación.
- **Saturator**: seis curvas (analógica, seno, media, dura, pliegue, digital) con sobremuestreo, color, soft clip y mezcla.
- **Transient**: realza o suaviza el ataque y la cola.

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
    AudioClipEditor        Editor de clips de audio (warp, tono, fundidos)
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
- [x] Fase 3A: clips de audio con warp (modos, BPM, marcadores), transponer, ganancia, fundidos, reverse, loop
- [x] Fase 3A+1: envolventes de clip de audio, inicio/fin/loop arrastrables, warp desde aquí, warp como loop de N compases, nudge
- [x] Automatización en las pistas al estilo Ableton (último parámetro tocado, selector, carriles, grabación)
- [x] Fase 3A+2: Beats propio (Preservar, bucles, envolvente), Texture granular, Complex Pro con formantes, bucles sin costura, curvas de automatización
- [ ] Fase 3B: sampler instrumento (Clásico, One-Shot, Slice) con stretch propio
- [x] Vista de clip: envolventes desligadas (con su propio loop) y groove en clips de audio
- [x] Mezclador con máster, efectos nativos (tanda media), grabación de audio con tomas, ciclo de cualquier longitud
- [x] Teclados MIDI (activar cada uno, piloto, al enchufar), plugins VST3 externos y comping tipo Logic
- [x] Envíos y buses Aux, salidas, Track Stacks, grupos de mezcla, grabar desde un bus y bounce in situ
- [ ] Efectos en alto: EQ Eight, compresor, Glue Compressor, delay, Saturator, transientes; en máximo: reverb y transientes por frecuencias
- [ ] Más adelante: actualizaciones automáticas desde la app (instalador + versiones)
- [ ] Más adelante: afinación de audio nota a nota al estilo **Flex Pitch** de Logic (corregir, mover notas, expresión)
- [ ] Fase 3: sampler con time-stretch al estilo Ableton
- [ ] Fase 4: instrumentos propios
- [ ] Fase 5: efectos propios
- [ ] Fase 6: mezclador y exportación

## Licencias

Tracktion Engine (GPLv3/comercial) y JUCE (AGPLv3/comercial). Para uso personal
o código abierto no hay coste; para venderlo hay que revisar sus licencias.
