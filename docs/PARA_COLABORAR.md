# Valley S. · Guía para colaborar

Valley S. es un DAW para producir música que junta lo que más le gusta a Alberto (Halsbert) de Logic Pro y de Ableton Live. Está escrito en C++20 sobre **JUCE 8** y **Tracktion Engine**. La interfaz está en castellano y el objetivo, por ahora, es Windows (Mac más adelante).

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
    Comping.*           Carpetas de tomas y comping (estilo Logic)
    Exporter.*          Exportar WAV/MP3
    MidiFunctions.*     Cuantizar, legato, transponer…
    AudioDeviceHelper.* Tarjeta de sonido y entradas
    SelfTest.cpp        Autoprueba completa (ver §3)
    Effects/            Efectos propios (Utility, Auto Filter, EQ Eight, Compressor, Glue, Delay, Saturator…)
      Effects.h/.cpp    Clase base fx::Effect (parámetros automatizables, sidechain, medidor) y registro
      MixEffects.inc    EQ Eight, compresores, Delay, Saturator, Transient
    Stretch/            Warp propio: Beats, Texture y Complex Pro
      TracktionStretchHook.h   Enganche al TimeStretcher de Tracktion (lo inserta cmake/PatchTracktion.cmake)
      ComplexPro.cpp    Vocoder de fase (PGHI) con conservación de formantes
      Beats.cpp, Texture.cpp, Transients.*
  UI/                   Interfaz (pistas, mezclador, piano roll, editor de clip, inspector, navegador…)
Tests/TestPlugin/       Plugin VST3 de prueba (ganancia con 10 ms de latencia)
cmake/PatchTracktion.cmake   Parches que se aplican a Tracktion al configurar
libs/tracktion_engine   Submódulo (incluye JUCE)
extras/                 Material para integrar más adelante (p. ej. Bombo.html)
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
- GitHub Actions (`.github/workflows/build.yml`) compila en Windows en cada push a `main`, pasa la autoprueba y deja el .exe en *Actions → Artifacts → ValleyS-Windows* (se guarda 3 días). Los cambios solo en `.md` o `extras/` no compilan.

---

## 3. Cómo probar

- **Autoprueba** (lo que se ejecuta en CI):
  `"Valley S" --selftest <carpeta>`
  Con `VALLEY_TEST_VST3=<ruta a Valley Test Gain.vst3>` prueba también los plugins externos.
  Crea proyectos, graba, exporta y mide el audio. Unas 200 comprobaciones: warp, efectos, enrutado, comping, bounce, sidechain, tempo, grabación… Termina con `== TODO BIEN ==` o con la lista de fallos.
- **Rendimiento del warp**: `--bench-stretch` (porcentaje de tiempo real y peor bloque de cada modo).
- **Warp en tiempo real**: `--rt-stretch <wav> <modo> <bpm proyecto> <bpm clip> [proxy]` (bloques, reinicios, pico y peor bloque).

Todo cambio en Engine debería venir con su comprobación en `SelfTest.cpp`.

---

## 4. Normas de colaboración

1. **Ramas:** nadie sube directamente a `main` salvo quien integra (Claude o Alberto). Las propuestas van en una rama `propuesta/<tema>` o en un pull request.
2. **Un tema por cambio**, pequeño y con su prueba.
3. **CI verde** (`TODO BIEN`) antes de unir nada a `main`.
4. Comentarios y textos de la interfaz **en castellano**.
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
- **Grabación:** varias pistas armadas a la vez, tomas y comping, grabar la salida de otra pista o bus, monitorización de entrada.
- **Warp propio** (enganchado al TimeStretcher de Tracktion): Beats (por transitorios), Texture (granular), Complex Pro (vocoder de fase PGHI con formantes). Tones, Complex y Re-Pitch usan los modos de Tracktion. Los **proxies están desactivados**: todo el warp se calcula en tiempo real.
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
3. **Tones** no tiene «Grain Size» (usa SoundTouch de Tracktion, sin ese ajuste).
4. **Sidechain:** solo desde pistas, no desde buses ni con EQ de sidechain completo. La salida de una pista solo se puede grabar en una pista a la vez (límite de Tracktion).
5. **Plugins en el mismo proceso:** un VST3 que falla se desactiva (Windows), pero uno que se queda colgado en un bucle sigue bloqueando su hilo.
6. **Congelar** renderiza en el momento (la interfaz espera unos segundos con canciones largas) y exportar siempre calcula las pistas en directo.
7. **Linux con 2 núcleos:** en la prueba de estrés aparece de vez en cuando un bloque de ~0,95 s. Es una inversión de prioridad: hilos de audio en tiempo real esperan (girando) a un cerrojo de `AudioFileCache` que tiene un hilo normal, y Linux no deja correr a ese hilo hasta su límite de tiempo real (950 ms por segundo). Con más núcleos libres (un PC normal) o en Windows no se ha visto. Arreglo posible: que el hilo de audio no gire en ese cerrojo (parche a `AudioFileCache::LockedReaderFinder`).
8. **Principio de un render con un efecto con latencia** (Limiter, Saturator, Overdrive o un VST3 con latencia): al exportar o congelar, las primeras muestras del primer bloque (unos 5–10 ms) pueden salir en silencio, y cuántas depende del tamaño de búfer. Solo afecta si el sonido empieza justo en el inicio del render; a partir de ahí, idéntico con cualquier búfer (lo comprueba la autoprueba). Está en el render de Tracktion (`NodeRenderContext`: precuenta + descarte de la latencia); sin efectos con latencia no pasa.
9. **Mac** sin compilar todavía.

### Qué habría que mejorar para acercarse a Ableton/Logic (propuesta de orden)
1. **Medir primero:** banco de pruebas con 10/20/40/60 pistas (efectos, instrumentos, warp) que mida CPU, peor bloque y reparto entre núcleos. Exponerlo también en Ayuda para medir en el PC real.
2. **Rendimiento:** asegurar procesado en paralelo por pista; doble búfer (pistas no armadas con búfer grande y anticipado, la armada con el búfer de la tarjeta); freeze; medidor de carga por pista y aviso de cortes.
3. **Calidad:** dither (TPDF/noise shaping) al exportar; remuestreo de alta calidad; interpolación de coeficientes en filtros automatizados; revisar sobremuestreo en saturación y distorsión.
4. **Warp:** Complex Pro más ligero (FFT optimizada, menos trabajo por hop, repartir el arranque); Tones con Grain Size; mejor detección de tempo y transitorios.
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
- **Informes de fallo** (Windows): «Valley S - fallo.txt» en el escritorio, con la pila con nombres de función (el .pdb va junto al .exe).
- **Autoprueba de calidad** (medida, no a oído): compensación de latencia de Limiter/Saturator/Overdrive, conversión 44,1 → 48 kHz (−130 dB), aliasing del Saturator (−86 dB), LUFS y pico real con señales de la EBU, normalizar a −14 LUFS, fundido automatizado sin escalones (−78 dB; por bloques serían −54), mando a golpe sin clic, congelar = directo.
- Errores arreglados: medidores del máster que apuntaban a memoria liberada al rehacer la reproducción (cuelgue de la prueba de rendimiento); paneles con pistas borradas al deshacer; el cerrojo global de `CRASH_TRACER`; los efectos que rehacían el tempo desde el hilo de audio (bloques de 1 s y cuelgues).
