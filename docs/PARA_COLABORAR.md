# Valley S. · Guía para colaborar

Valley S. es un DAW para producir música que junta lo que más le gusta a Alberto (Halsbert) de Logic Pro y de Ableton Live. Está escrito en C++20 sobre **JUCE 9** y **Tracktion Engine**. La interfaz está en inglés y el objetivo, por ahora, es Windows (Mac más adelante).

Este documento es para quien quiera revisar o proponer mejoras, sobre todo en el **motor de audio**.

---

## 1. Organización del código

```
Source/
  Main.cpp              Arranque, ventana y modos de línea de órdenes (--selftest, --bench-stretch, --rt-stretch)
  Common.h              Colores, fuentes y utilidades comunes
  Engine/               Todo lo que suena (sin interfaz)
    AudioEngine.*       Fachada sobre Tracktion: proyecto, pistas, clips, grabación, transporte, MIDI, efectos
    Routing.cpp         Envíos/Aux, Track Stacks, grupos, bounce in situ, pistas ocultas, pista Máster, tempo, crossfader
    ClipAudio.*         El trozo de audio que se ve de un clip (para llevarlo a un instrumento)
    Comping.*           Carpetas de tomas y comping (estilo Logic)
    Exporter.*          Exportar WAV/MP3
    MidiFunctions.*     Cuantizar, legato, transponer…
    AudioDeviceHelper.* Tarjeta de sonido y entradas
    SelfTest.cpp        Autoprueba completa (ver §3)
    Effects/            Efectos propios (Utility, Auto Filter, EQ Eight, Compressor, Glue, Delay, Saturator…)
      Effects.h/.cpp    Clase base fx::Effect (parámetros automatizables, sidechain, medidor) y registro
      MixEffects.inc    EQ Eight, compresores, Delay, Saturator, Transient
    Kick/               Kickopotamus: el motor de Bombo en C++ (KickCore, KickEngines, KickFx, KickRender) y el instrumento
    Grillo/             Grillo: su motor en C++ (GrilloEngine, GrilloVoice, GrilloFx…), la biblioteca de muestras y el instrumento
    Origin2/            ORIGIN: el motor (OriginEngine, OriginOscillator, OriginFilter, OriginFx, OriginTables, OriginTextures, OriginParams; sin JUCE), el instrumento (Origin2) y los efectos de la biblioteca metidos en su cadena (OriginInserts)
    GuestHost.h         Un plugin que lleva otros dentro (ORIGIN): cómo los encuentran la automatización, las ventanas y la congelación
    Stretch/            Warp propio: Beats, Tones, Texture y Complex Pro
      TracktionStretchHook.h   Enganche al TimeStretcher de Tracktion (lo inserta cmake/PatchTracktion.cmake)
      ComplexPro.cpp    Vocoder de fase (PGHI) con conservación de formantes
      Beats.cpp, Tones.cpp, Texture.cpp, Transients.*
  UI/                   Interfaz (pistas, mezclador, piano roll, editor de clip, inspector, navegador…)
    KickView.cpp        Kickopotamus en la fila de dispositivos (pantalla de Bombo con el hipopótamo)
    KickEditor.cpp      Ventana de Kickopotamus: Bombo.html dentro de Valley (WebView2 / WebKitGTK)
    ParameterBox.*      Desplegable que elige qué parámetro se automatiza (por submenús en los instrumentos con catálogo)
    GrilloView.cpp      Grillo en la fila de dispositivos
    GrilloEditor.cpp    Ventana de Grillo: Grillo.html dentro de Valley (WebPage.h: lo común a las dos ventanas)
    Origin2/            Ventana de ORIGIN: mandos (OriginControls), pantallas (OriginScreens), fuentes (OriginSources), filtros y saturación (OriginFilters), efectos (OriginEffects; los de fuera, OriginInsertPanel) y páginas (OriginEditor)
Resources/Kick/         Bombo.html (tal cual), KickBridge.js (lo conecta con Valley) y los presets desempaquetados
Resources/Grillo/       Grillo.html (tal cual), GrilloBridge.js (lo conecta con Valley) y su proyecto de demostración
Resources/Origin/       Presets de ORIGIN (salen de Tests/Origin/presets_origin2.py)
Tests/TestPlugin/       Plugin VST3 de prueba (ganancia con 10 ms de latencia)
Tests/Kick/             Comparador del motor de Kickopotamus con el JavaScript de Bombo
Tests/Grillo/           Comparador del motor de Grillo con el JavaScript original
Tests/Origin/           Medidas de ORIGIN, un proyecto con Granite Keys, presets y audios de ORIGIN
cmake/PatchTracktion.cmake   Parches que se aplican a Tracktion al configurar
libs/tracktion_engine   Submódulo (incluye JUCE)
```

Regla general: **Engine no depende de UI.** Todo cambio de sonido se puede probar sin abrir la ventana.

---

## 2. Cómo compilar

Requisitos: CMake ≥ 3.22, un compilador C++20 (MSVC 2022 en Windows; GCC/Clang en Linux) y el submódulo.

```
git clone --recursive https://github.com/Halsbert/Valley-S.git
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target ValleyS
```

- Windows: el .exe queda en `build/ValleyS_artefacts/Release/`.
- GitHub Actions (`.github/workflows/build.yml`) compila en Windows en cada push a `main`, pasa la autoprueba y deja el .exe en *Actions → Artifacts → ValleyS-Windows* (se guarda 3 días). Los cambios solo en `.md` o `extras/` no compilan. También compara los motores de Kickopotamus y de Grillo con sus originales.

---

## 3. Cómo probar

- **Autoprueba** (lo que se ejecuta en CI):
  `"Valley S" --selftest <carpeta>`
  Con `VALLEY_TEST_VST3=<ruta a Valley Test Gain.vst3>` prueba también los plugins externos.
  Si falla solo en GitHub, `VALLEY_PANTALLA=1024x728`, `VALLEY_SIN_TARJETA=1` y un `VALLEY_PERFIL` nuevo imitan su máquina (pantalla pequeña, sin tarjeta y con las páginas sin caché).
  Con `VALLEY_SELFTEST_SOLO=kick|caja|percu|grillo|muestras|arrastrar|calidad|pistas|fundidos|warp|cortar|manejar|caras|topobajo|granite` hace solo esa parte.
  Con `VALLEY_PERFIL=<nombre>` usa una carpeta de datos aparte: se puede probar con otra Valley S. abierta sin tocar sus ajustes.
  Crea proyectos, graba, exporta y mide el audio. Unas 440 comprobaciones: warp, efectos, enrutado, comping, bounce, sidechain, tempo, grabación… Termina con `== TODO BIEN ==` o con la lista de fallos.
- **Rendimiento del warp**: `--bench-stretch` (porcentaje de tiempo real y peor bloque de cada modo).
- **Warp en tiempo real**: `--rt-stretch <wav> <modo> <bpm proyecto> <bpm clip> [proxy]` (bloques, reinicios, pico y peor bloque).

Todo cambio en Engine debería venir con su comprobación en `SelfTest.cpp`.

---

## 4. Normas de colaboración

1. **Ramas:** nadie sube directamente a `main` salvo quien integra (Claude o Alberto). Las propuestas van en una rama `propuesta/<tema>` o en un pull request.
2. **Un tema por cambio**, pequeño y con su prueba.
3. **CI verde** (`TODO BIEN`) antes de unir nada a `main`.
4. Comentarios y documentación **en castellano**. Los textos de la interfaz, **solo en inglés** y con los términos de la industria del audio (Threshold, Cutoff, Decay, Choke, Dry/Wet…); los identificadores internos no se traducen (la lista está en `CLAUDE.md`).
5. Estilo: el del código existente (llaves en línea nueva, 4 espacios, `juce::` explícito).
6. Las propuestas que lleguen por texto (sin código) son igual de bienvenidas: Claude las implementa y prueba.
7. Los minutos de CI son limitados: agrupar cambios mejor que muchos push pequeños.

### Reparto con ChatGPT (acordado)
- **ChatGPT:** lo visual (interfaz, colores, iconos, disposición). Trabaja en ramas `propuesta/…`.
- **Claude:** motor, efectos por dentro, rendimiento, CI y pruebas. Trabaja en `main`.
- Claude une las ramas visuales a `main` después de comprobar que compilan y que la autoprueba da `TODO BIEN`.
- Nadie sube código que no compile. Si un cambio visual necesita algo del motor, se pide por texto.

---

## 5. Motor de audio: estado actual

### Lo que hay
- **Base:** Tracktion Engine (grafo de nodos, procesado multihilo disponible, compensación de latencia de plugins, automatización a nivel de muestra en sus parámetros). Mezcla en coma flotante de 32 bits.
- **Pistas:** instrumento (sinte propio 4OSC o VST3), audio, Aux (envíos pre/post a 32 buses), Track Stacks, grupos de mezcla, pista Máster con automatización (tempo, volumen, panorama, crossfader y parámetros de efectos).
- **Arrastrar pistas** (`AudioEngine::moveTracks`, `UI/TrackAreaDrag.cpp`): por la cabecera, para reordenarlas o meterlas y sacarlas de un Track Stack; varias a la vez.
- **Fundidos y crossfades como en Ableton** (`Engine/Fades.h/.cpp`, `UI/TrackAreaFades.cpp`):
  - Asa cuadrada: duración; llevada sobre el clip pegado, crossfade (cada lado del corte por separado). Asa redonda: forma (inclinación y pendiente). Supr quita el fundido elegido; Ctrl+Alt+F los crea.
  - Un crossfade alarga de verdad los dos clips y guarda cuánto (`valleyXIn`, `valleyXOut`, en tiempos). **La interfaz usa siempre `fades::getLogicalRange`, no `getStartBeat/getEndBeat`**, y mueve o recorta clips entre `beginClipEdit` y `endClipEdit`.
  - El límite es el audio que hay más allá del corte (principio o final del archivo, borde del bucle) y el otro fundido del clip. Los clips con tomas hay que aplanarlos antes.
  - Audio colocado encima de otro en la misma pista: recorta el de debajo. En los cortes, 4 ms de fundido (se quita en el menú del clip → Fundidos); el ataque de un sonido entero no se toca.
- **Dividir y unir clips como en Ableton** (`UI/TrackAreaEdit.cpp`): un clic marca un punto; arrastrar en vacío, o con Mayús sobre los clips, marca un tramo. Ctrl+E divide ahí (Ctrl+T, en el cursor de reproducción) y Ctrl+J une el tramo, con sus silencios, o los clips elegidos. Si todos seguían el tempo, el clip unido también. Exportar pasa a Ctrl+Mayús+R, como en Live.
- **Grabación:** varias pistas armadas a la vez, tomas y comping, grabar la salida de otra pista o bus, monitorización de entrada.
- **Warp propio** (enganchado al TimeStretcher de Tracktion): Beats (por transitorios), Tones (granos que enlazan los ciclos de la onda), Texture (granular), Complex Pro (vocoder de fase PGHI con formantes). Complex y Re-Pitch usan los modos de Tracktion. El panel del clip tiene en cada modo los mandos de Live, con sus nombres. **Sin confirmar con Live:** los rangos y valores por defecto de Grain Size (Tones 12-100, 30; Texture 2-263, 65), Flux (0-100, 25), Formants (0-100, 100) y el rango de Envelope (8-256). Los **proxies están desactivados**: todo el warp se calcula en tiempo real.
- **Efectos propios:** Utility, Auto Filter, Chorus-Ensemble, Phaser-Flanger, Auto Pan, Overdrive, Redux, Gate, Limiter, Tuner, EQ Eight, Compressor y Glue Compressor (con sidechain), Delay, Saturator (sobremuestreo 4x) y Transient.
- **Plugins VST3:** escaneo fuera de proceso, ventana propia, estado guardado en el proyecto y latencia compensada.
- **Export:** WAV (16/24 bits con dither TPDF, o 32 bits coma flotante) y MP3; medida de volumen BS.1770-4 (LUFS integrados y pico real con sobremuestreo 4x) y normalización opcional a −14 o −9 LUFS sin pasar de −1 dBTP. Bounce in situ (pista o clips) y unir clips (Ctrl+J).
- **Congelar pistas** (clic derecho → Congelar pista): el archivo va a «<proyecto> - Audio/Procesado»; editar la pista la descongela sola.
- **Monitor de CPU** (Ventana → Monitor de CPU): carga de la tarjeta y lo que gasta cada pista y cada efecto.
- **Parámetros sin escalones:** en los efectos propios cada cambio de mando se reparte en 30 ms; con automatización el bloque se procesa en trozos de 32 muestras.
- **Plugins que fallan** (Windows): Valley S. los desactiva y sigue sonando; aviso en pantalla.

### Limitaciones conocidas
1. **No hay «doble búfer» como en Logic** ni proceso anticipado como Reaper: el búfer de la tarjeta es el mismo para las pistas que se graban y para el resto.
2. **Complex Pro es pesado** (5–18 % de un núcleo por clip) y tiene picos de 5–9 ms al arrancar o reposicionar.
3. **Convertir de frecuencia un clip dividido:** si la tarjeta no va a la frecuencia del archivo, cada trozo empieza su conversión por su cuenta y queda a menos de media muestra de su sitio (inaudible).
4. **Sidechain:** solo desde pistas, no desde buses ni con EQ de sidechain completo. La salida de una pista solo se puede grabar en una pista a la vez (límite de Tracktion).
5. **Plugins en el mismo proceso:** un VST3 que falla se desactiva (Windows), pero uno que se queda colgado en un bucle sigue bloqueando su hilo.
6. **Congelar** renderiza en el momento (la interfaz espera unos segundos con canciones largas) y exportar siempre calcula las pistas en directo.
7. **Linux con 2 núcleos:** en la prueba de estrés aparece de vez en cuando un bloque de ~0,95 s. Es una inversión de prioridad: hilos de audio en tiempo real esperan (girando) a un cerrojo de `AudioFileCache` que tiene un hilo normal, y Linux no deja correr a ese hilo hasta su límite de tiempo real (950 ms por segundo). Con más núcleos libres (un PC normal) o en Windows no se ha visto. Arreglo posible: que el hilo de audio no gire en ese cerrojo (parche a `AudioFileCache::LockedReaderFinder`).
8. **Mac** sin compilar todavía.

### Qué habría que mejorar para acercarse a Ableton/Logic (propuesta de orden)
1. **Medir primero:** banco de pruebas con 10/20/40/60 pistas (efectos, instrumentos, warp) que mida CPU, peor bloque y reparto entre núcleos. Exponerlo también en Ayuda para medir en el PC real.
2. **Rendimiento:** asegurar procesado en paralelo por pista; doble búfer (pistas no armadas con búfer grande y anticipado, la armada con el búfer de la tarjeta); freeze; medidor de carga por pista y aviso de cortes.
3. **Calidad:** dither (TPDF/noise shaping) al exportar; remuestreo de alta calidad; interpolación de coeficientes en filtros automatizados; revisar sobremuestreo en saturación y distorsión.
4. **Warp:** Complex Pro más ligero (FFT optimizada, menos trabajo por hop, repartir el arranque); mejor detección de tempo y transitorios.
5. **Fiabilidad:** plugins en proceso aparte (sandbox) opcional; recuperación ante cuelgues de plugins.
6. **Sidechain completo:** desde buses, con EQ propio y escucha del sidechain.

Preguntas abiertas para revisar:
- ¿Mejor doble búfer propio o apoyarse en lo que ofrezca Tracktion?
- ¿Merece la pena mezclar en 64 bits o basta con 32 bits en coma flotante?
- ¿Qué FFT usar en Windows para Complex Pro (la de JUCE sin IPP es lenta)?

## Prueba de rendimiento
- App: **Ayuda → Prueba de rendimiento…** (pide guardar antes; vuelve a abrir tu proyecto al acabar; informe en la carpeta de proyectos, «Prueba de rendimiento.txt»).
- Línea de órdenes: `"Valley S.exe" --benchmark informe.txt [segundos por etapa]`.
- Mide con 10/20/40/60/100/150 pistas (para sola si una etapa va mal) (EQ Eight + Compressor + Saturator, Delay 1 de cada 4): carga media y máxima del hilo de audio, cortes del dispositivo, bloques >98 %, núcleos usados y velocidad de render offline.
- Versión de Tracktion y parches: ver `docs/TRACKTION.md`.

## Rendimiento del motor (sesión 1)
- Efectos propios en reposo cuando entrada y salida llevan en silencio más que su cola (`Effect::canSleep`, `tailSeconds`). Tuner y crossfaders no duermen; el Delay calcula su cola por la realimentación.
- Al reproducir, el proceso pasa a prioridad alta en Windows (`ValleyEngineBehaviour::setProcessPriority`).
- Memoria de nodos en bloque y compartida: **desactivada** por defecto (`VALLEY_ENGINE_POOLED=1` la activa). `VALLEY_THREAD_STRATEGY=0..5` cambia la estrategia de hilos.

## Resistencia y calidad (sesión 2)
- **Prueba de estrés:** `"Valley S.exe" --stress 90 --virtual [--seed N]`. Unos 40 cambios al azar (pistas, efectos, automatización, clips, tempo, deshacer, grabar, rebotar, congelar, guardar y abrir…) mientras suena con la tarjeta virtual. Un vigilante corta si la interfaz se cuelga 20 s o el audio 6 s, y vuelca las pilas de todos los hilos. En CI (Windows) con la ventana abierta: 3.783 cambios en 90 s, peor bloque 166 %.
- **Tarjeta virtual** (`Source/Engine/VirtualDevice.*`): cronometra cada bloque (carga, cortes, valores no válidos). `--benchmark-gui informe.txt --virtual` hace lo mismo que Ayuda → Prueba de rendimiento.
- **Autoajuste:** la prueba de rendimiento compara las estrategias de hilos y se queda con la mejor si gana más de un 5 % (`setEngineTuning`).
- **Informes de fallo** (Windows): «Valley S - crash.txt» en el escritorio, con la pila con nombres de función (el .pdb va junto al .exe).
- **Autoprueba de calidad** (medida, no a oído): compensación de latencia de Limiter/Saturator/Overdrive, conversión 44,1 → 48 kHz (−130 dB), aliasing del Saturator (−86 dB), LUFS y pico real con señales de la EBU, normalizar a −14 LUFS, fundido automatizado sin escalones (−78 dB; por bloques serían −54), mando a golpe sin clic, congelar = directo.
- **Lo muy flojo ya no se corta** (30-12-2026): cada efecto e instrumento propio ponía a cero lo que no llegara a −108 dBFS (el umbral de serie de `te::sanitiseValues`). Las colas se rompían al apagarse y quedaba un resto de distorsión a −110 dBFS. Ahora el umbral está a −180.
- Errores arreglados: medidores del máster que apuntaban a memoria liberada al rehacer la reproducción (cuelgue de la prueba de rendimiento); paneles con pistas borradas al deshacer; el cerrojo global de `CRASH_TRACER`; los efectos que rehacían el tempo desde el hilo de audio (bloques de 1 s y cuelgues).

## Kickopotamus (sesión 3)
Bombo (el constructor de bombos de Alberto, `Resources/Kick/Bombo.html`) es ahora un instrumento de Valley S.
- **Motor:** el de Bombo traducido a C++ línea a línea (`Source/Engine/Kick/`). Se compara con el JavaScript original
  (`Tests/Kick/README.md`): los 450 presets y 200 variantes coinciden con −138 dB de diferencia como mucho. La CI lo repite
  en cada push con uno de cada tres presets.
- **Instrumento** (`Kickopotamus.*`): el bombo (el JSON de Bombo) va en el proyecto. Un hilo propio lo calcula al tempo del
  proyecto y a la frecuencia de la tarjeta cada vez que cambia algo (unos 25 ms por bombo); cada nota MIDI toca el golpe
  calculado (copiar muestras: casi sin CPU). Una nota nueva corta la anterior con el fundido final del bombo (5 ms).
  TECLADO: la nota afina el bombo (a la octava más cercana; solo las capas con la «P» encendida). Al exportar o congelar
  se calcula en el momento si hace falta, así que el archivo es exacto. El audio solo cambia punteros: sin memoria nueva
  ni cerrojos; lo que se sustituye se borra en el hilo de la interfaz cuando el audio ya no lo usa.
- **Ventana:** Bombo.html tal cual, con `KickBridge.js` al final. El bombo que se edita va al instrumento, el sonido sale
  por Valley (por la pista y sus efectos), el tempo es el del proyecto y el grillo es un hipopótamo que golpea con cada
  nota (`UI/Hippo.h`). La página se sirve con BOM UTF-8 (sin ella WebKit la lee como Latin-1 y no arranca) y los
  mensajes van en JSON solo ASCII (el puente de JUCE en Linux estropea los acentos).
- **Presets:** `Resources/Kick/KickPresets.json.gz`, generado con `node Tests/Kick/make_presets.js`. Si cambia
  Bombo.html, hay que volver a generarlo.
- **Probar:** `VALLEY_SELFTEST_SOLO=kick "Valley S" --selftest <carpeta>` (solo sus pruebas). `--demo-kick --virtual`
  abre una pista con Kickopotamus sonando y su ventana. En Linux, la ventana necesita `libwebkit2gtk-4.1-dev` al compilar;
  en un contenedor, además `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1`.
- **Capas MUESTRA** (audio propio): ver «Audio del arreglo en los instrumentos». El diseño del dispositivo
  (`KickView.cpp`) imita a Bombo; si ChatGPT lo retoca, que no toque `Hippo.h` sin avisar (lo usan la ventana y el dispositivo).

## Audio del arreglo en los instrumentos
Un clip de audio se arrastra a Kickopotamus, a Suricaja, a Percuspín o a Grillo, y el clip se queda donde estaba.
- **Dónde se suelta** (`UI/TrackAreaDrop.cpp`, `UI/AudioDrop.h`): en el módulo, en la ventana del instrumento o en la cabecera de
  su pista. Al pulsar un clip se elige su pista y el módulo deja de verse; por eso, al salir del arreglo por abajo vuelve la
  pista de la que se venía, si tenía uno de estos instrumentos, y pararse sobre la cabecera de una abre su módulo. Los módulos
  aceptan también archivos de Windows; en las ventanas, los recoge la página.
- **Qué entra** (`Engine/ClipAudio.*`): el trozo que se ve, con su warp, su ganancia y sus fundidos, sin los efectos de la pista.
  Se calcula en un proyecto temporal con una copia del clip, a la frecuencia de su archivo: no cambia nada ni para la
  reproducción. Un clip sin warp sale idéntico, muestra a muestra.
- **Kickopotamus y Suricaja:** una capa MUESTRA más (10 como mucho, 8 segundos por audio, como en la página). El audio va en
  `Documentos/Valley S/Muestras` (`kick::SampleStore`), y al guardar se copia a «<proyecto> - Audio/Muestras». El puente
  `SampleBridge.js` lleva las muestras entre la página y Valley.
- **Percuspín:** lo mismo, en el pad de debajo o, fuera de los pads, en el elegido.
- **Grillo:** en el pad de debajo o, fuera de los pads, en el sonido elegido. `GrilloAnalysis.cpp` hace el análisis de la página.
- **Probar:** `VALLEY_SELFTEST_SOLO=muestras` (el trozo, cómo suena, guardar, mover el proyecto y deshacer) y `=arrastrar` (el
  gesto con el ratón; abre ventanas unos segundos). Estrés: `VALLEY_ESTRES_MAS="arrastrar audio"`.

## Granite
Instrumento granular con los parámetros de Granulator III. Todo está en `docs/GRANITE.md`.

## Percuspín
El kit de 8 percusiones de la familia de Bombo (`Resources/Percu/Percuspin.html`), como instrumento. Detalles y medidas en
`docs/PERCUSPIN.md`.
- **Motor:** `Source/Engine/Percu/PercuEngines.cpp` añade sus capas al de Kickopotamus. Se compara en `Tests/Percu/README.md`.
- **Instrumento** (`Percuspin.*`): funciona como Suricaja, pero es una clase aparte, porque lleva 8 sonidos. `PercuKit.*` lee el
  kit (el mismo JSON de la página). Una ranura por pad y golpe; cada pad lleva su versión, y solo se recalcula lo que cambia.
  Las notas, los grupos, la mezcla y los ritmos van en `Live`, que se cambia entero con un puntero.
- **Ventana y módulo:** `UI/PercuEditor.cpp` y `UI/PercuView.cpp`. Lo que comparten con Kickopotamus está en `UI/Placa.h`
  (aspecto) y `UI/SampleTransfer.h` (audio propio entre la página y Valley).
- **Probar:** `VALLEY_SELFTEST_SOLO=percu`, `VALLEY_ESTRES_MAS=percu` y `--demo-percu --virtual`.

## Grillo (sesión 4)
Grillo (la caja de ritmos y sampler de Alberto, `Resources/Grillo/Grillo.html`) es ahora un instrumento de Valley S.
Al revés que Bombo, no se puede calcular por adelantado: suena en directo en el hilo de audio.
- **Motor** (`Source/Engine/Grillo/`): el del original traducido a C++. `GrilloEngine` (secuenciador y mezcla), `GrilloVoice`
  (los 8 motores de sonido), `GrilloFilters`, `GrilloFx`, `GrilloPunch`, `GrilloScript` (el modulador SCRIPT: compila su
  fórmula, sin JavaScript), `GrilloSamples` (análisis de muestras y las 11 de fábrica) y `GrilloTables` (generado: no se edita).
  Se compara con el JavaScript original (`Tests/Grillo/README.md`): 509 casos, el peor a −128,6 dB. La CI lo repite en cada
  push con uno de cada tres. Ahí están también los cinco fallos del original que aquí no se copian.
- **Instrumento** (`Grillo.*`): su proyecto va en el de Valley, en el mismo JSON que un `.grillo`, partido en 34 trozos
  (16 sonidos, 16 patrones, máster y lo general) para que deshacer solo cambie lo que cambió. Fuera del hilo de audio se
  prepara lo nuevo y se deja en un buzón por trozo; el audio lo recoge sin esperar a nadie.
  - Valley manda en reproducir, posición, bucle y tempo (el metrónomo de Grillo no está). Las notas MIDI tocan el sonido elegido.
  - **Automatización desde Valley:** todos los mandos (1.168 en un proyecto con cuatro módulos), también silenciar, solo, swing y
    encender o apagar efectos y moduladores. Los volúmenes, el patrón, los punch-in y 16 macros están siempre; los demás se
    crean al usarlos (`ParameterCatalogue.h`: `getCatalogue` da la lista con sus submenús y `useParameter` crea el mando), con
    identificadores fijos: `s3.cut`, `s3.f2.mix`, `master.m1.val`, `s3.mute`, `s3.f2.active`, `swing`. Al abrir un proyecto vuelven
    los que tienen curva. Lo que no se puede: DISPARO de un LFO (cambia si va por voces y obliga a rehacer el sonido).
  - El bloque se corta donde las curvas tienen un punto, así un salto cae en su muestra y la nota de ese instante ya lo lleva.
    Si un mando tiene curva en Valley y carril en Grillo, manda el de Grillo.
  - Con el modo automatización encendido, lo que se mueve en su ventana se enseña en la pista y, si suena, se graba
    (`setPartFromWindow`). Clic derecho en un mando → «Automatizar en Valley».
  - El motor trabaja en bloques de 128. Con un búfer que no sea múltiplo de 128 suena igual, salvo los sonidos con azar.
  - Los números de un proyecto se acotan al cargarlo (`GrilloProject.cpp`): con un infinito o un largo de 1e-300, un archivo
    dañado dejaba al motor repartiendo pasos sin fin. Los topes están por encima de lo que deja poner la página; si añades
    un valor, ponle el suyo.
- **Muestras** (`GrilloLibrary`): una biblioteca común en `Documentos/Valley S/Grillo` (WAV y ficha). Al guardar, las que usa el
  proyecto se copian a «<proyecto> - Audio/Grillo». Las de fábrica no ocupan sitio: se sintetizan.
- **Ventana** (`UI/GrilloEditor.cpp`): Grillo.html tal cual, con `GrilloBridge.js` al final, que cambia su motor, su base de datos
  y su MIDI por los de Valley. La distribución compacta (1422×760) cabe entera en un portátil: efectos y moduladores lado a
  lado, la automatización en una pestaña y el editor de paso al elegir uno. En pantallas más pequeñas se encoge. En
  AJUSTES → Distribución se vuelve a la original. Dibuja a 72 imágenes por segundo como mucho.
- **Fila de dispositivos** (`UI/GrilloView.cpp`, con JUCE, sin navegador): pantalla, 16 sonidos, 16 patrones, cadena, 8 mandos,
  GRABAR y ABRIR. Cabe desde 178 px de alto.
- **Probar:** `VALLEY_SELFTEST_SOLO=grillo "Valley S" --selftest <carpeta>` (la entrada de audio solo se prueba con
  `VALLEY_PERFIL`, porque cambia la tarjeta que recuerda Valley). `--demo-grillo --virtual` abre una pista con Grillo sonando y
  su ventana (`--sin-ventana`, solo la fila; `--parado`, sin reproducir). En la prueba de estrés, `VALLEY_ESTRES_VENTANAS=1`
  abre y cierra también su ventana, y `VALLEY_ESTRES_MAS=grillo` hace que la mitad de los cambios sean suyos.
- **Si cambia Grillo.html:** los pasos están en `Tests/Grillo/README.md`.
- **Sin probar:** con un teclado MIDI y una tarjeta de verdad, y en Linux y Mac.
