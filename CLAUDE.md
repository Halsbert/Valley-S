# Valley S. — notas para Claude Code

Valley S. es el DAW de Alberto (Halsbert). Combina lo que más le gusta de Logic Pro X y de Ableton Live (ver `docs/`).
Está hecho con JUCE 9 (9.0.5, la que trae Tracktion) y Tracktion Engine. La plataforma principal es Windows (el PC de Alberto: i7-12700H, 20 hilos).

## Cómo hablar con Alberto
- En español, breve y al grano. Sin introducciones ni resúmenes de relleno.
- Antes de empezar una tarea, dile el nivel de esfuerzo (bajo, medio, alto o máximo) y cuánto tardará, y espera a que lo confirme.
- Si una tarea es grande, primero el plan en pocas líneas y espera su confirmación.
- Sé honesto con lo que está medido y lo que no. No digas que «supera a Logic o Ableton» sin medirlo.

## Dónde se trabaja
- En el PC, con Claude Code: empieza siempre con `git pull` (puede haber cambios hechos desde el chat o por ChatGPT).
- Desde el móvil, Alberto sigue en el chat normal de Claude, que también sube a `main`.
- GitHub es el punto de encuentro: todo lo terminado se sube, y lo que quede a medias se deja subido y apuntado aquí.

## Reparto del trabajo
- **ChatGPT:** lo visual (interfaz, colores, iconos, disposición). Trabaja en ramas `propuesta/…`. Sus tareas están en `docs/TAREAS_CHATGPT.md`.
- **Claude:** motor, efectos por dentro, rendimiento, CI y pruebas. Trabaja en `main`.
- Claude une las ramas de ChatGPT a `main` solo si compilan y la autoprueba da `== TODO BIEN ==`.
- Si una tarea necesita cambios de la otra zona, se pide por escrito, no se hace por encima.
- **ORIGIN** es de Claude entero, también la ventana (encargo de Alberto del 28-12-2026): que ChatGPT no toque sus archivos mientras dure.
- Skills propias en `.claude/skills/`: `dsp-tiempo-real`, `interfaz-sinte` y `pruebas-sonoras`. Úsalas al tocar un motor, una ventana o el sonido.

## Compilar y probar
- Tracktion va fijado a una versión concreta, con parches propios que se aplican en `cmake/PatchTracktion.cmake`. Antes de tocarlos, lee `docs/TRACKTION.md`.
- Compilar: `cmake -B build` y después `cmake --build build --config Release --target ValleyS`.
- **Autoprueba:** `"Valley S.exe" --selftest <carpeta>`. Tiene que acabar en `== TODO BIEN ==`. Con `VALLEY_TEST_VST3=<ruta a Valley Test Gain.vst3>` también prueba un plugin, incluido uno que falla a propósito.
- Para ir más rápido: `VALLEY_SELFTEST_SOLO=kick|caja|percu|grillo|muestras|arrastrar|calidad|pistas|fundidos|warp|cortar|manejar|caras|topobajo|granite|origin|insertados|chameleon` hace solo esa parte, y `VALLEY_PERFIL=<nombre>` usa datos aparte (hace falta si Alberto tiene su Valley S. abierta).
- **Prueba de estrés:** `--stress 90 --virtual [--seed N]`. Tiene que acabar en `STRESS OK`. Si falla, imprime la semilla y las pilas de todos los hilos; con la misma semilla se repite. `VALLEY_ESTRES_MAS=<cambio>` (p. ej. `grillo`) hace que ese cambio salga la mitad de las veces.
- **Rendimiento:** `--benchmark-gui informe.txt --virtual`, igual que Ayuda → Prueba de rendimiento. En el PC de Alberto, mejor con su tarjeta real (sin `--virtual`).
- `--profile-render <pistas> <segundos>` mide la velocidad de exportar.
- **Kickopotamus** (Bombo como instrumento): `VALLEY_SELFTEST_SOLO=kick` hace solo sus pruebas; `--demo-kick --virtual` lo abre sonando con su ventana. El motor se compara con el JavaScript de Bombo (`Tests/Kick/README.md`). Detalles en `docs/PARA_COLABORAR.md`.
- **Grillo** (caja de ritmos y sampler): `VALLEY_SELFTEST_SOLO=grillo` y `--demo-grillo --virtual`. El motor se compara con el JavaScript original (`Tests/Grillo/README.md`): si lo tocas, vuelve a pasar la comparación.
- **ORIGIN:** `python Tests/Origin/medir_motor.py "<exe>" <carpeta>` tiene que acabar en `== MOTOR DE ORIGIN BIEN ==` (con `Origin_motor_test` en vez del exe, solo el motor, sin compilar Valley). `VALLEY_SELFTEST_SOLO=origin` prueba el instrumento y su ventana; `insertados`, los efectos de la biblioteca dentro de su cadena (con `VALLEY_TEST_VST3`, también un VST3); y `--demo-origin2 [preset] --virtual` lo abre sonando.
- **Granite Keys** (ya no se ofrece, pero se abre): `python Tests/Origin/medir.py "<exe>" <carpeta>` tiene que acabar en `== GRANITE KEYS COMO LA REFERENCIA ==`. Lleva lo que queda del primer ORIGIN.
- **Chameleon** (sampler): `Chameleon_motor_test` tiene que acabar en `== MOTOR DE CHAMELEON BIEN ==`, y `VALLEY_SELFTEST_SOLO=chameleon` prueba el instrumento y su ventana (`Tests/Chameleon/README.md`).
- La CI de GitHub (`.github/workflows/build.yml`) compila en Windows y pasa autoprueba, estrés y rendimiento en `main` y en `propuesta/**`. El exe sale en Actions → ValleyS-Windows.
- Commits en español, explicando el porqué.

## Normas del código
- **La interfaz va solo en inglés** (decidido por Alberto el 28-12-2026; sin selector de idioma), con los términos del sector: Threshold, Cutoff, Decay, Tail, Choke, Dry/Wet, Key Track… Nada de traducciones literales. Comentarios, documentación, commits y pruebas siguen en castellano.
  - No se traducen los identificadores internos, para que se abran los proyectos ya guardados: ids de parámetros, familias de Percuspín (`CERRADO`…, se ven con `familyLabel`), categorías de Grillo (`BOMBO`…, con `sampleCategory`), rutas de las páginas, extensiones (`.bombo`, `.caja`, `.percu`), opciones de línea de comandos y carpetas (`Proyectos`, `Grabaciones`…).
  - En `Grillo.html`, `WORKLET_SRC` es el motor original y se queda en español. Los nombres de `GrilloTables.cpp` salen de la interfaz de la página con `make_tables.js`: se cambian en la página y se vuelve a generar.
- Los textos con acentos van con `txt ("…")`. `juce::String (const char*)` solo admite ASCII.
- Para formatear con acentos, usa `fmt (…)` (está en `Source/Common.h`). `juce::String::formatted` estropea los acentos.
- **En el hilo de audio:** nada de memoria nueva, nada de cerrojos ni ficheros.
  - No uses `edit.tempoSequence.toBeats/getBpmAt`: toman el cerrojo de la tarjeta. Usa `getInternalSequence()`.
- **Avisos:** `AlertWindow::showMessageBoxAsync` siempre con función de vuelta (`juce::ModalCallbackFunction::create ([] (int) {})`). Sin ella, en Windows abre un bucle modal: ya causó un cierre por fallo.
- **Punteros a cosas del motor:** los componentes que los guardan usan `te::Track::Ptr` o `te::Plugin::Ptr`, porque las pistas pueden desaparecer al deshacer.
  - Los medidores del máster van por el concentrador de `AudioEngine` (`addMasterLevelClient`): el `LevelMeasurer` muere al rehacer la reproducción.
- **Efectos propios** (`Source/Engine/Effects/`):
  - Lee los parámetros con `value(i)`: ya llegan suavizados, y con automatización cada 32 muestras.
  - Si un efecto tiene latencia, la declara en `latencyInSamples()` y debe ser un número entero de muestras.
  - Nunca recibe más muestras de las que preparó.

## Estado (28 de diciembre de 2026)
Hecho, con los detalles en `docs/PARA_COLABORAR.md`:
- **Resistencia:** prueba de estrés y protección contra plugins que fallan (SEH en Windows). Informes de fallo con la pila de llamadas y el .pdb al lado del exe.
- **Calidad:** compensación de latencia exacta, conversión de frecuencia sincBest al exportar y sobremuestreo sin aliasing. Exportación con LUFS, pico real, normalización y dither. Parámetros sin escalones. El principio de los renders sale exacto.
- **Rendimiento:** optimización de efectos y del sinte 4OSC, autoajuste del reparto de hilos, congelar pistas, monitor de CPU.
- **Kickopotamus:** Bombo (`Resources/Kick/Bombo.html`) como instrumento nativo: motor en C++ idéntico al original, su interfaz tal cual en una ventana y un hipopótamo que golpea con cada nota.
- **Grillo:** la caja de ritmos de Alberto (`Resources/Grillo/Grillo.html`) como instrumento nativo: motor en C++ comparado con el original (509 casos, el peor a −128,6 dB), su página en una ventana compacta (1422×760) y una vista propia en la fila. Suena en directo, al tempo y en la posición de Valley. Todos sus mandos se automatizan desde Valley: se crean al usarlos (`Source/Engine/ParameterCatalogue.h`), y el menú de la pista (`Source/UI/ParameterBox.h`) los ordena por submenús.
- **Suricaja (fases 1 a 3 de 4):** constructor de cajas de la familia de Bombo (`Resources/Caja/Suricaja.html`, presets de `Tests/Caja/build_presets.js`). Ya es instrumento de Valley: es Kickopotamus con la familia `caja` (`kick::Suricaja`), capas en `Source/Engine/Caja/`, comparado con la página (500 presets, el peor a −173 dB, `Tests/Caja/README.md`). Por nota calcula 5 niveles × 4 variantes; la variante sale de la semicorchea; CORTAR opcional. `VALLEY_SELFTEST_SOLO=caja` y `--demo-caja --virtual`. Detalles en `docs/SURICAJA.md`.
- **Percuspín (fases 1 a 3 de 4):** constructor de percusiones de la misma familia (`Resources/Percu/Percuspin.html`), ya instrumento de Valley (`percu::Percuspin`, `Source/Engine/Percu/`): kit de 8 pads con grupos de corte y un ritmo por pad, 500 sonidos y 50 kits (`Tests/Percu/build_presets.js`). Comparado con la página (826 casos, el peor a −134 dB, `Tests/Percu/README.md`). Al cambiar un pad solo se recalcula ese. `VALLEY_SELFTEST_SOLO=percu` y `--demo-percu --virtual`. Detalles en `docs/PERCUSPIN.md`.
- **Topobajo:** efecto propio que saca un bajo afinado de una batería (`Source/Engine/Effects/Topobajo.inc`): siete estilos, sin LFO (todo lo mueven los golpes), con nota fija o tono libre automatizable. `VALLEY_SELFTEST_SOLO=topobajo`. Detalles en `docs/TOPOBAJO.md`.
- **Estuario:** reverb híbrida de ChatGPT (`Source/Engine/Effects/Estuario.inc`, editor en `Source/UI/EstuarioView.inc`): convolución con un clip arrastrado (hasta 8 s) y cola algorítmica, en serie o en paralelo. El impulso se guarda con el proyecto. Sus pruebas van en los grupos `muestras` y `arrastrar`.
- **Audio del arreglo en los instrumentos:** un clip de audio (solo el trozo que se ve) se arrastra a Kickopotamus, Suricaja, Percuspín (al pad; capa MUESTRA, comparada con las páginas: 150 casos, el peor a −143 dB) o Grillo (al pad), en su módulo, su ventana o la cabecera de su pista. También archivos de Windows. Se guarda con el proyecto. Detalles en `docs/PARA_COLABORAR.md`.
- **Arreglo:** arrastrar pistas para reordenarlas o meterlas y sacarlas de un Track Stack. Fundidos y crossfades como en Ableton (`Source/Engine/Fades.h`): en la interfaz, los bordes de un clip son `fades::getLogicalRange`. Dividir (Ctrl+E) y unir (Ctrl+J) por tramos de tiempo (`Source/UI/TrackAreaEdit.cpp`).
- **Manejar la ventana:** el máster se elige como una pista (`AudioEngine::selectMaster`); la última pista sigue siendo la que se toca y se graba (`getSelectedTrack`), así que lo que borre o cambie «la pista elegida» debe mirar antes `isMasterSelected`. El teclado del ordenador (botón o M) suena también desde las ventanas de los instrumentos (`Source/UI/ComputerKeyboard.h`, y `webpage::keysScript` en las páginas). `VALLEY_SELFTEST_SOLO=manejar`.
- **Caras de los efectos** (`Source/UI/Faces/`): cada efecto nativo, con su propio dibujo, letra y mandos. Hechas todas (26, más el instrumento Granite; Estuario es de ChatGPT). Las de panel liso comparten `Panel.h`. Aspecto realista y sobrio: ocupan también la cabecera, los materiales se calculan píxel a píxel (`Pixels.h`) y las piezas de `Resources/Faces` salen de `Tests/Faces` (`README.md`). Una cara cubre todos los parámetros, se mueve con `faces::Link` (así el gesto se deshace: Tracktion no lo apunta) y se registra en `faces::create`. Las hace Claude: que ChatGPT no las toque a la vez. `VALLEY_SELFTEST_SOLO=caras` (con `VALLEY_PERFIL` deja capturas con sonido).
- **Granite:** instrumento granular con los parámetros de Granulator III y motor y panel propios (`Source/Engine/Granite/`, `Source/UI/Faces/GraniteFace.cpp`): 112 parámetros, muestra de hasta 60 s y captura de otra pista o de sí mismo. El efecto Granite y Granite Keys ya no se ofrecen, pero se siguen abriendo. `VALLEY_SELFTEST_SOLO=granite`. Faltan por confirmar varios recorridos. Detalles en `docs/GRANITE.md`.
- **ORIGIN (fases 1 a 5 de 6; la rama al día es `propuesta/chameleon`, y `propuesta/origin-2` se quedó en la fase 5):** el sintetizador nuevo de Alberto, instrumento propio. Nació como «ORIGIN 2» y por dentro sigue llamándose así (`valleyOrigin2`, `Source/*/Origin2/`): no se cambia, por los proyectos guardados. El primer ORIGIN se borró el 29-12-2026 por encargo suyo; al abrir un proyecto que lo use, Valley dice en qué pistas falta. Hecho: motor propio (`Source/Engine/Origin2/`, sin JUCE), tres osciladores que pueden ser tabla, granos o armónico, con unison, PM, FM, AM, Ring, Sync, Warp y Fold; sub, Drift y Variance; dos filtros con 113 modelos en catorce familias (`OriginModels.*` y `OriginKernels.cpp`; los catorce primeros, en `OriginFilter.*`), uno de ellos dibujado a mano, en serie, en paralelo o cada fuente por el suyo, y saturación aparte; 4 ENV, 8 LFO con editor de puntos y curvas (`OriginLfo.h`, `OriginLfoEditor.*`), secuenciador, Follower, matriz de 16 rutas con Curve y Via, siete efectos propios en dos carriles (`OriginFx.*`; siempre 30 muestras de retardo) y, entre ellos, hasta cuatro de la biblioteca o VST3 (`OriginInserts.cpp`, `OriginInsertPanel.*`, §15), 8 macros, A/B, Compare, 68 presets con buscador, etiquetas y favoritos, variaciones con semilla y candados (`OriginVariation.*`), muestras dentro del preset, y su ventana (`Source/UI/Origin2/`), con el LFO que se arrastra a cualquier mando, cada fuente en grande y el camino de la señal, cuyas letras también se arrastran. Medidas, decisiones y plan por fases en `docs/ORIGIN_2.md`.
- **Chameleon (en la rama `propuesta/chameleon`, que sale de la de ORIGIN):** el sampler (`Source/Engine/Chameleon/`, `Source/UI/Chameleon/`). Una muestra o un instrumento entero por zonas de teclas y fuerza; una carpeta se reparte sola; abre SFZ y SoundFont y baja 343 instrumentos libres desde su biblioteca. Decisiones, medidas y lo que falta en `docs/CHAMELEON.md`. Es de Claude, también la ventana.
- **Deshacer en los efectos e instrumentos nativos:** al deshacer, `Effect::valueTreePropertyChanged` devuelve también lo que suena (antes solo lo guardado). Las caras ya lo hacían con `faces::Link`.
- **Warp:** Tones propio con Grain Size, y en cada modo los mandos de Live. Faltan por confirmar con Live varios rangos (lista en `docs/PARA_COLABORAR.md`, §5).
- **En el PC de Alberto:** 150 pistas al 30 % de carga con búfer 896. A 128 con DirectSound hay cortes, pero el peor bloque estaba al 43 %: los pone el controlador, no el motor. Falta repetir la prueba con WASAPI exclusivo o ASIO.

Pendiente, por prioridad:
0. **ORIGIN:** que Alberto escuche las fases 2 a 5, los filtros nuevos (§14) y los efectos de la biblioteca dentro de su cadena (§15, hecho el 30-12-2026), también con sus VST3: nadie los ha oído, y solo se ha probado con el VST3 de prueba. Después, la fase 6 (validación final). Criterios en `docs/ORIGIN_2.md`, §7. Todo lo posterior a la fase 5 está solo en `propuesta/chameleon`. Unirla a `main`, cuando él lo diga.
0b. **Chameleon:** que Alberto pruebe lo arreglado el 30-12-2026 (`docs/CHAMELEON.md`, «Que haga caso») y el legato. Y los 87 instrumentos nuevos del mundo y experimentales, que nadie ha escuchado; quedan fuera los de signaturesounds.org y Freesound, si los baja él.
1. Que Alberto repita la prueba de rendimiento a 128 con WASAPI o ASIO.
2. Proceso por adelantado para las pistas que no se graban (como Reaper o Logic). Es lo que más pistas daría. Esfuerzo máximo, varias sesiones, por fases y con la prueba de estrés en cada paso.
3. Búfer automático: pequeño al grabar y grande al mezclar.
4. Que el informe de rendimiento separe los cortes del controlador de los del motor.
5. Mac sin compilar.
6. Arrastrar clips a los instrumentos: que Alberto lo pruebe a mano (medido con ratón simulado y la tarjeta virtual).
7. Grillo: que Alberto lo pruebe con su teclado MIDI y su tarjeta (medido solo con la tarjeta virtual).
8. Nombres de animales para los demás efectos (Alberto tiene que elegirlos; los identificadores internos no cambian).
9. Suricaja: que Alberto la escuche y la pruebe en Valley con su teclado; después, la fase 4 (guía).
10. Granite: que Alberto lo pruebe con su teclado y diga qué recorridos no coinciden con Granulator III.
11. Automatizar todos los parámetros de los instrumentos (acordado; por fases). Hecho: Grillo. Falta: Kickopotamus y Suricaja (cada golpe coge los valores de su comienzo; volumen y panorama, continuos) y Percuspín (igual, por pad). Reutilizar `ParameterCatalogue`: el menú ya sale solo.
12. Percuspín: que Alberto lo escuche y lo pruebe en Valley con su teclado (también ALEATORIO y CAOS); después, la fase 4 (guía).
13. Volumen y panorama de las pistas: al deshacer vuelve lo guardado, pero no lo que suena (medido). Son parámetros de Tracktion (`VolumeAndPanPlugin`), fuera de `fx::Effect`: haría falta un parche o escuchar su estado.
