# ORIGIN 2: diagnóstico, herramientas y plan

> **Desde el 29-12-2026 ORIGIN 2 se llama ORIGIN a secas**, y el primero está borrado (encargo de Alberto). Aquí se conserva «ORIGIN 2» porque el texto compara los dos; las
> medidas y los archivos del antiguo (§1 a §4) son historia, y siguen en Git (`cbd1338`). Queda una parte de su motor dentro de Granite Keys, que ya no se ofrece pero se sigue abriendo.

ORIGIN es el sintetizador nativo de Valley S. (`Source/Engine/Effects/Origin*.inc`, identificador `valleyOrigin`). Este documento es el
primer hito del encargo «ORIGIN • 2.0»: qué hay hoy, medido; qué herramientas se usan y cuáles no; y el plan por fases.

| | |
|---|---|
| Rama | `main`, desde el 30-12-2026 (antes, `propuesta/origin-2` y `propuesta/chameleon`) |
| Commit de partida | `a928dec` (main, 28-12-2026). La fase 1 parte de `9efd540`; la 2, de `c441a65`; la 3, de `5313383`, y la 4, de `be6b9a7` |
| Hecho | Hito previo: banco de medida, referencia del motor, ocho proyectos antiguos de prueba y arreglos del ORIGIN de siempre. **Fase 1:** el instrumento nuevo, **ORIGIN 2**, con su motor, su ventana y trece presets (§9). **Fase 2:** las fuentes: granos, armónico, unison, deriva, PM, FM, AM, Ring, Sync, Warp y Fold, y doce presets más (§10). **Fase 3:** dos filtros en serie, en paralelo o por fuente, saturación cálida y ocho presets (§11). **Fase 4:** Curve y Via en la matriz, secuenciador, Follower, LFO dibujados, siete efectos en dos carriles y siete presets (§12). **Fase 5:** el banco de escucha del encargo, buscador con etiquetas y favoritos, variaciones con semilla y candados, y muestras dentro del preset (§13). El ORIGIN de siempre no cambia |
| Último verificado | `dc879d0`, en `propuesta/chameleon`: [CI de Windows en verde](https://github.com/Halsbert/Valley-S/actions/runs/52675880646), con la autoprueba (también un VST3 que se cae a propósito dentro de ORIGIN), el estrés metiendo y quitando efectos, Granite Keys como su referencia y el motor dentro de todos los límites. En Linux, además, los sanitizadores de §15 |
| Siguiente tarea | Que Alberto escuche las fases 2 a 5, los modelos de filtro (§14) y los efectos de la biblioteca dentro de la cadena (§15); después, la fase 6 (validación final, §7) |

Las medidas son en Linux (Xeon a 2,1 GHz, 2 núcleos) a 48 kHz y bloques de 128, salvo donde se dice otra cosa; en Windows el sonido coincide. **No está medido en el PC de
Alberto, y nadie lo ha escuchado todavía:** lo que suena mejor o peor lo decide él.

---

## 1. En pocas palabras

**Lo que ya está bien y se conserva**
- Afinación: error máximo de 0,001 cents, de C1 a C8 y a 44,1, 48 y 96 kHz.
- Repetible: el mismo proyecto da siempre el mismo audio, bit a bit, con cualquier tamaño de bloque.
- Estable: 240 ajustes al azar sin NaN ni notas mudas, y 3 pruebas de estrés de 60 s apretando ORIGIN sin un fallo.
- Hilo de audio limpio: ni memoria, ni cerrojos, ni archivos (RealtimeSanitizer, 0 avisos; AddressSanitizer y UBSan, 0).
- Los motores Additive y Spectral, Legato, soltar notas, A/B guardado en el proyecto y afinación propia de cada nota.

**Lo que más limita** (el orden es una estimación por lo medido; falta escucharlo)
1. **El filtro no abre.** El mando llega a 16 kHz, pero a 48 kHz el filtro se queda en 6 kHz (12 kHz a 96 kHz). El modelo Cascade corta
   a la mitad de lo que dice y no pasa de 3,4 kHz.
2. **Aliasing en agudos.** Con tablas de onda propias, entre −29 y −12 dB; con FM, hasta −15 dB; con Sync, hasta −18 dB.
   El modo «4x» de la saturación no mejora al «2x».
3. **Clics** al robar una voz, en Mono, al cambiar de motor, de filtro o de preset y al mover el tiempo del Delay.
4. **Los acordes se ensucian.** La saturación de salida es común a todas las voces: tres senos puros ya dan −32 dB de intermodulación.
5. **Granos muy básicos:** siempre dos, sin Density, Spray, Freeze ni semilla, y el nivel ondula 2,6 dB.
6. **El LFO no sigue al proyecto:** empieza de cero en cada nota, sin modo libre ni enganche al transporte.
7. **Una muestra perdida no avisa:** suena en su lugar un sonido interno.
8. **La ventana:** 21 páginas, sin curva del filtro, sin teclado y sin escribir valores.

---

## 2. Mapa del motor actual

```mermaid
flowchart TB
  MIDI --> V["16 voces fijas"] --> C
  subgraph voz["Por voz"]
    direction TB
    C["OSC C"] -->|"«FM»: es fase"| A["OSC A"]
    B["OSC B"] --> MIX["Suma"]
    A --> MIX
    C --> MIX
    MIX --> RX["Reactor: 8 operadores a 2x"]
    RX --> AN["Analog, realimentación y ruido"]
    AN --> MT["Matter: 12 resonancias"]
    MT --> FA["Filter A: SVF o Cascade"]
    FA --> FB["Filter B: una resonancia (Vocal)"]
    FB --> DR["Warmth: tanh a 1x, 2x o 4x"]
  end
  DR --> SUM["Suma de voces y ancho"]
  SUM --> SP["Space: dos ecos fijos"]
  SP --> FX["Color, Time y Phase: 7 efectos"]
  FX --> BD["Body: 3 bandas"]
  V --> SUB["Sub: un seno por voz"] --> BD
  BD --> OUT["tanh de salida, común a todo"]
```

### Recorrido de una nota
Cada mensaje MIDI parte el bloque en su muestra exacta y `startVoice` pone la voz a cero (salvo en Legato). Los parámetros llegan suavizados
(`Effect::value`: rampa de 30 ms al mover un mando; con automatización, cada 32 muestras; los selectores cambian en seco) y se leen una vez por trozo.
En la cuarta columna, los dBFS son el clic medido; «rampa» es lo que dice el código.

| Bloque (dónde) | En qué trabaja | Cada cuánto se calcula | Si cambia con la nota puesta | Límite medido |
|---|---|---|---|---|
| Reparto de voces (`Origin.inc`, `event`) | 16 voces, la más floja se roba | Por nota | Corte en seco: −33 dBFS de clic | Con ataque lento roba la nota **más nueva** |
| Envolvente de volumen | Ataque lineal en ms; caída exponencial (queda un 1,8 % al llegar a Decay); Release hasta −60 dB | Por muestra | Sin clic: −60 dBFS o menos | Sin curvas ni Hold |
| Afinación | Semitonos + cents por nota (`keyTune`) + bend + Glide | Por muestra | Glide exponencial | 0,001 cents |
| LFO principal | Seno, en tiempos | Por muestra | — | Empieza de cero en cada nota |
| Matriz (`OriginMod.inc`) | 12 rutas; suma por destino limitada a ±1 | Cada 16 muestras, suavizada | Suavizada | Sin Curve, Via ni Bypass |
| Osciladores (`wave`) | 8 motores × hasta 16 voces de unison | Por muestra | Cambiar de motor: −26 dBFS; de unison: −39 | Aliasing (§3) |
| «FM C to A» | Es **modulación de fase**, hasta ±0,6 ciclos | Por muestra | Rampa de 30 ms | −15 dB de aliasing en G7 |
| Reactor (`OriginReactor*.inc`) | 8 operadores, 64 enlaces con signo, PM o FM | Dos veces por muestra, con un filtro muy simple | Rampa de 30 ms; la mezcla, de 5 | −28 dB en G7 |
| Realimentación | Salida de la saturación de la muestra anterior, hasta 0,85 | Por muestra | Rampa de 30 ms | Mete continua: −10,6 dB |
| Matter | 12 modos (cuerda, placa, membrana, aleación) | Coeficientes cada 32 muestras | Rampa de 30 ms | Ninguno encontrado |
| Filter A, «SVF» | Chamberlin; corte en Hz | Por muestra | Response: −24 dBFS; Model: −26 | Tope en 0,12 × frecuencia de muestreo |
| Filter A, «Cascade» y «Soft» | 4 o 2 polos con la realimentación una muestra tarde | Por muestra | — | Corta a 0,46 × lo que dice; no autooscila |
| Filter B | Una resonancia de banda que se suma con Vocal | Por muestra | Rampa de 30 ms; Routing B, en seco | Tope en 0,115 × frecuencia de muestreo |
| Warmth (`previousDrive` → `driven`) | Media de `tanh` en 1, 2 o 4 puntos interpolados en recta. De fábrica, 1 | Por muestra | Rampa de 30 ms; cambiar la calidad, −91 dBFS | 4x suena como 2x, y pierde 4,5 dB a 15 kHz (3,2 a 2x) |
| Continua | Solo se resta la del reposo (`biasDC`) | — | — | Con señal queda hasta −10,6 dB |
| Space | Dos ecos fijos, de 183 y 241 ms, con realimentación | Por muestra | Rampa de 30 ms | No es una reverb |
| Efectos (`OriginColour.inc`) | Tape, Ring, Bits, Chorus, Delay, Comb y Phaser | Por muestra | Delay Beats: −22 dBFS; Order: −48 | Sin EQ, compresor ni reverb |
| Body (`OriginBody.inc`) | Tres bandas de un polo, Drive y Fold a 2x | Por muestra | Rampa de 30 ms; Listen y Mix, cruzados | Sin continua |
| Salida | `tanh` por canal, con el Sub dentro | Por muestra | — | Intermodulación (§3) |

### Lo que se guarda en el proyecto
- **652 parámetros** con identificador fijo. La lista completa (número, id, recorrido, valor inicial y opciones) está en
  `Tests/Origin/parametros.tsv` y se comprueba en cada compilación: solo se puede añadir al final.
- `originFile` (**ruta absoluta** de la muestra: el audio no viaja con el proyecto), `originSoundName`, `originSideB` y `originAlternate` (el otro lado de A/B).
- `valleyGraniteKeys` es ORIGIN con otros valores de fábrica. Ya no se ofrece, pero se abre.
- Las opciones se guardan por su número: tampoco se pueden reordenar. Las de la matriz son estas:

| | |
|---|---|
| Origen (0–31) | Off, LFO 1–8, ENV 1–4, Macro 1–8, Velocity, Note, Pressure, CC74, Mod Wheel, Follower, Random, Amp ENV, Org X, Org Y, Org Z |
| Destino (0–31) | Cutoff, Resonance, Vocal, FM, Shape A–C, Level A–C, Pan, Pitch, Drive, Filter B, Warp A–C, LFO 1–8 Cycle, Matter, Contact, Hardness, FM Index, Reactor, Drive (Reactor), Fold |

- El código usa los números a pelo: 75 accesos del tipo `a[325]` en el motor, 385 `set (24, …)` en los presets (escritos dentro de
  `DeviceRack.cpp`) y 50 en la ventana.

---

## 3. Medidas

Se repiten con `Tests/Origin/medir.py` (ver `Tests/Origin/README.md`). El suelo de la medida está en −131 dB.

### Aliasing: lo que no es armónico de la nota, respecto a lo que sí (dB)

| | C3 | C5 | C6 | C7 | G7 |
|---|---|---|---|---|---|
| Wavetable (sierra propia) | −29 | −21 | −17 | −14 | −12 |
| FM C→A al máximo | −131 | −53 | −32 | −22 | −15 |
| Sync | −34 | −28 | −25 | −21 | −18 |
| Mirror | −38 | −32 | −29 | −26 | −24 |
| Reactor | −129 | −83 | −48 | −34 | −28 |
| Asym | −72 | −53 | −44 | −35 | −29 |
| Saw | −46 | −40 | −36 | −34 | −30 |
| Pulse | −48 | −42 | −38 | −38 | −30 |
| Saw + Warmth al máximo, 1x | −38 | −32 | −30 | −27 | −25 |
| Saw + Warmth al máximo, 2x | −48 | −42 | −39 | −37 | −34 |
| Saw + Warmth al máximo, 4x | −49 | −43 | −40 | −38 | −35 |
| Fold | −131 | −131 | −130 | −88 | −38 |
| Spectral | −97 | −96 | −78 | −76 | −74 |
| Additive | −114 | −118 | −120 | −89 | −80 |

### Filter A: corte real según lo que dice el mando

| Mando | 1 kHz | 4 kHz | 8 kHz | 16 kHz |
|---|---|---|---|---|
| Pico con resonancia, 44,1 kHz | 1,02 | 3,92 | 5,35 | 5,35 |
| Pico con resonancia, 48 kHz | 1,01 | 4,02 | 6,05 | 6,05 |
| Pico con resonancia, 96 kHz | 1,02 | 3,95 | 8,18 | 12,1 |
| Cascade, −3 dB, 48 kHz | 0,48 | 1,85 | 2,77 | 3,36 |

Un proyecto con el corte por encima de 5 kHz suena distinto a 44,1, 48 y 96 kHz. Los presets de fábrica no llegan: miden igual en las tres.

### Clics (pico por encima de 9 kHz, dBFS)
Graves: mover Delay Beats −22, cambiar Response −24, Mono con notas ligadas −24, cambiar de preset −26, de motor −26, de modelo de filtro −26,
arpegio −30, robar voz −33, Mono repetida −34, unison −39, orden de efectos −48.
Limpios: Legato −89, repetir nota en Poly −83, soltar −63, calidad de saturación −91.

### Otras
- **Acordes:** la `tanh` de salida deja −32 dB de intermodulación con 3 senos y −25 dB con 8. Una nota sola, −131.
- **Sub:** su tercer armónico está a −42 dB de fábrica y a −36 dB al 100 %.
- **Continua:** −17 dB con Asymmetry al máximo; −10,6 dB sumando Feedback. El preset Core sale con −0,088.
- **Velocity:** el volumen sigue siempre a la fuerza al 100 %; el mando «Velocity» solo mueve el corte.
- **Mismo golpe repetido:** idéntico en Sine; −33 dB de diferencia en Nerve, −42 en Stratum y −1 en Copper (el ruido y el azar siguen corriendo).
- **Presets:** de −27,0 LUFS (Caldera) a −11,4 (Tide) con la misma frase: casi 16 dB de diferencia de nivel entre ellos.
- **Spread** desafina cada nota una cantidad al azar que no vuelve a su sitio (hasta ±25 cents; −11 en la nota medida). Drift sí se queda centrado.
- **Memoria:** 7,4 MB por instancia. Cargar un preset, 3 ms.

### CPU (un núcleo = 100 %)
El servidor hace otras cosas a la vez y los tiempos bailan: se da la más tranquila de tres pasadas.

| Qué | Media | p99 |
|---|---|---|
| En reposo | 0,25 | 0,41 |
| 1, 4, 8 y 16 voces (tres osciladores) | 1,9 · 6,3 · 12,2 · 24,3 | 2,7 · 7,4 · 13,7 · 26,3 |
| 8 voces, los tres en Additive | 28,4 | 30,6 |
| 8 voces, los tres en Wavetable, con tabla propia | 14 (mediana) | — |
| 8 voces, los tres en Grains | 21,3 | 23,8 |
| 8 voces, unison de 7 y de 16 | 21,0 · 32,1 | 22,8 · 34,3 |
| 8 voces con Reactor | 25,8 | 28,3 |
| 8 voces, Grains con unison de 16 en los tres | **192** | 201 |
| Todo encendido, 16 voces | 78 | 83 |
| 8 voces a 96 kHz | 23,9 | 27,9 |

No hay tope de granos ni de unison: la combinación en negrita no cabe en tiempo real.
En la CI de Windows (EPYC 7763, una pasada), 1, 4, 8 y 16 voces: 1,6 · 5,4 · 10,4 · 21,1 %.

**Dentro del DAW,** con 8 instancias, la ventana abierta y bloque de 128, la carga en la CI depende de la máquina que toque: 47 % en un EPYC 9V45, 60 % en un 9V74 y
78–91 % en un 7763. En la última hubo 200 y 371 bloques tarde de 1896. **La prueba `--origin-test` no falla por eso:** acabó en `ORIGIN_OK`. Hay que leer `late=`.

---

## 4. La ventana y el flujo de trabajo

| Encargo (páginas 3 y 4) | Hoy |
|---|---|
| Synth como superficie principal | Página Main, más otras 20 (varias, en «More Modules») |
| Undo y Redo visibles | No. **Y deshacer no devolvía el sonido (arreglado, ver abajo)** |
| Teclado, ruedas y actividad MIDI | No. El teclado del ordenador sí suena con la ventana delante |
| Un solo medidor de salida | No hay ninguno |
| Curva del filtro y espectro | No: una cruz de Cutoff y Resonance |
| ENV y LFO editables a la vez | Se ven en Main; el LFO y las otras envolventes se editan en otras páginas |
| Arrastrar un LFO a Cutoff, con destinos iluminados y arco | Sí, en Main (12 destinos) y en Reactor (4). El arco se ve, pero no se arrastra |
| Silenciar, invertir, quitar o automatizar con el clic derecho | No: el clic derecho solo ofrece «Default Value» |
| Shift para ajuste fino | Solo al arrastrar un enlace del Reactor |
| Doble clic al valor inicial | Sí |
| Escribir valores | No (solo la cantidad de la ruta elegida) |
| Navegar con el teclado, foco visible | No |
| Recordar tamaño y posición | No: siempre se abre centrada |
| Init, favoritos, anterior y siguiente, presets del usuario | No. Hay búsqueda, etiquetas, A/B y guardar en archivo |
| Variaciones con semilla recuperable y bloqueos | «Randomize» sin semilla ni bloqueos |
| Recuperar una muestra perdida | No |
| Dibujar solo lo que cambia | No: repinta la página 30 veces por segundo (30 ms cada vez, sin tarjeta gráfica) |

### Arreglado en esta fase
- **Deshacer:** al pulsar Ctrl+Z volvía el valor guardado, pero no el que sonaba: el proyecto decía una cosa y se oía otra. Pasaba con los mandos,
  los presets, A/B, Randomize y las curvas dibujadas. El arreglo está en la clase base (`Effect::valueTreePropertyChanged`), así que sirve también para los
  demás efectos nativos. **Sigue pasando en el volumen y el panorama de las pistas**, que son de Tracktion y quedan fuera de este encargo.
- **Textos ilegibles:** desde la paleta oscura, los nombres de los mandos quedaron en gris claro y sus valores en verde claro, sobre marfil (contraste
  de 1,5:1). Ahora van en grafito.
- **«Release» ponía «Output»:** un error de traducción de Claude del 28-12-2026.

---

## 5. Herramientas

Regla adoptada: **nada de código GPL dentro de Valley S.** JUCE y Tracktion permiten la vía libre o la comercial, y el repositorio aún no ha elegido.
Con código GPL solo quedaría la primera. Se puede usar para comparar, en una carpeta aparte, que es lo que se ha hecho.

Las pruebas se han hecho fuera del repositorio. «Coste» es por muestra y voz en este servidor.

| Candidato y versión | Licencia | Mantenimiento y sistemas | Dependencias | Prueba y coste | Decisión |
|---|---|---|---|---|---|
| [hiir](https://github.com/unevens/hiir) `4589fed` | WTFPL | 2021, estable. Windows, Mac y Linux | Ninguna | Probado: 2x en 26 ns y 4x en 50 (con la `tanh` rápida de Valley) | **Se adopta el método** (medias bandas IIR), escrito dentro de Valley |
| [choc](https://github.com/Tracktion/choc) `80dac82` | ISC | Dic. 2026. Todos | Ninguna | Ya viene con Tracktion | **Se adopta** para las colas sin cerrojos entre ventana y audio |
| JUCE 9.0.5 (`Oversampling`, `LadderFilter`) | AGPLv3 o comercial | Oct. 2026. Todos | Ya está | Probado: IIR 2x igual que hiir, 36 ns; FIR, 49 muestras de retardo; el ladder pierde el corte por encima de 8 kHz | Solo como referencia |
| `Svf`, `fast::tanh` y granos de Granite | Propias | En uso | — | `Svf`: exacto hasta 16 kHz, 10 ns | **Se reutilizan** |
| [sst-filters](https://github.com/surge-synthesizer/sst-filters) `83ca02c` | **GPLv3** | Dic. 2026. Todos | sst-basic-blocks `8c81845` (GPLv3) y simde `587e10c` | Probado: mide bien; RK 308 ns por cada 4 voces y autooscila entre 39 y 67 cents bajo | Se descarta por licencia y coste. Sirve para comparar |
| [chowdsp_utils](https://github.com/Chowdhury-DSP/chowdsp_utils) `e97b826` | Por módulo: DSP **GPLv3**, utilidades BSD-3 | Dic. 2025. Todos | JUCE | Leído, sin probar | Se descarta: lo útil es GPL y lo demás ya está |
| [foleys_gui_magic](https://github.com/ffAudio/foleys_gui_magic) `d53d998` | BSD-3 | Ago. 2026. Todos | JUCE | Leído: exige `AudioProcessor`, y ORIGIN es un plugin de Tracktion | Se descarta |
| [pluginval](https://github.com/Tracktion/pluginval) `0b11c66` | GPLv3 (programa aparte) | Dic. 2026. Todos | — | No aplicable: ORIGIN no existe como VST3 | Se adopta el día que haya VST3 |
| [krate-audio](https://github.com/rolandzwaga/krate-audio) `4a499cb` | MIT | Dic. 2026. Todos | — | Probado: BLEP −63…−42 dB; ladder afinado, 118 ns | Referencia, e ideas para las pruebas |
| [DaisySP](https://github.com/electro-smith/DaisySP) `2c72eaf` | MIT | Sept. 2026. Placas y PC | — | Probado su ladder: 145 ns, 21 cents bajo | Se descarta |
| [ADAA](https://github.com/jatinchowdhury18/ADAA) `f61b46f` | BSD-3 | 2021 | — | Probado el método: −30 dB y −5 dB a 15 kHz | Se descarta: con 2x es mejor |
| [Signalsmith dsp](https://github.com/Signalsmith-Audio/dsp) `ca390d2`, [eurorack](https://github.com/pichenettes/eurorack) `f4cfa76` | MIT (eurorack: MIT o GPLv3 según la placa) | 2026 | — | Leídos, sin probar | No hacen falta por ahora |
| [rtcheck](https://github.com/Tracktion/rtcheck) `1439c05` | GPLv3 | Dic. 2026. Mac y Linux | — | Sin probar | Se usa **RealtimeSanitizer de Clang 20**, que ya funciona aquí |
| AddressSanitizer, UBSan, numpy y scipy | Libres | — | — | En uso | **Se adoptan** |
| Figma | De pago o cuenta | — | Cuenta de Alberto | Sin probar: el conector existe, pero no está puesto | No hace falta: el prototipo se hace en JUCE, con capturas reales |

Ninguna pide permisos ni acceso a cuentas, salvo Figma. No se ha pagado ni instalado nada en el ordenador de Alberto.

### Skills
El catálogo de Claude no tiene ninguna de audio (búsquedas: JUCE, DSP, audio en tiempo real, sintetizador), y ninguno de sus plugins es de audio. En GitHub hay
tres colecciones útiles; se han leído las partes de DSP, números, artefactos, pruebas y accesibilidad, y sus scripts se han mirado sin ejecutarlos: [sonic-skills](https://github.com/kunitoki/sonic-skills) `8b6dcfe` (dominio público),
[accessible-audio-plugin](https://github.com/fdrv161/accessible-audio-plugin) `5cfd5ec` (MIT) y las de krate-audio. Están pensadas para plugins sueltos, no para un
instrumento dentro de Tracktion, así que se han escrito tres propias con lo útil: `.claude/skills/dsp-tiempo-real`, `interfaz-sinte` y `pruebas-sonoras`.

Bloqueado: la búsqueda de código de GitHub (403 fuera de este repositorio) y dos repositorios que no se dejaron clonar
(`lesliecharlesmusic/plugin-workflow` y `wj4616/epiphany-analysis`). En su lugar, búsqueda web y los repositorios de arriba.

---

## 6. Decisiones para el motor nuevo

Resultados del laboratorio, a 48 kHz. En dB, lo que no es armónico:

| Saturación, Drive al máximo | C7 | C8 | A 15 kHz | Coste |
|---|---|---|---|---|
| La de ORIGIN, 1x | −45 | −22 | 0 | 20 ns |
| La de ORIGIN, 4x | −53 | −30 | −4,5 dB | 65 ns |
| Media banda IIR, 2x | −106 | −56 | 0 | 48 ns (26 con `fast::tanh`) |
| Media banda IIR, 4x | −129 | −118 | 0 | 95 ns (50) |
| Media banda IIR, 8x | −129 | −118 | 0 | 169 ns |

| Sierra | C2 | C5 | G7 | Coste |
|---|---|---|---|---|
| polyBLEP (la de ORIGIN) | −49 | −40 | −30 | 1,5 ns |
| polyBLEP a 2x | −70 | −61 | −54 | 6,8 ns |
| Tabla por octavas, interpolación cúbica | −78 | −121 | −131 | 8,3 ns |

| Ladder | Pico a 1 y a 16 kHz | Autooscila | Coste |
|---|---|---|---|
| El de ORIGIN (Cascade) | 0,89 · 5,2 kHz | No | 60 ns |
| Prototipo propio, retardo cero | 0,97 · 15,8 kHz | Sí, afinado (0 cents) | 51 ns |

1. **Los proyectos antiguos no cambian.** El ORIGIN actual (`valleyOrigin`) se queda tal cual, y el motor nuevo es otro instrumento, ORIGIN 2 (`valleyOrigin2`), con sus propios
   parámetros. Al principio el plan era meter el motor nuevo dentro del mismo instrumento. Siendo dos, los 652 parámetros antiguos no estorban en la automatización, se
   pueden comparar en dos pistas y nada de lo guardado se puede romper. Pasar un sonido de uno a otro se hará a mano, comparando antes.
2. **Motor en C++ puro, sin JUCE** (como el de Granite): se compila y se mide solo, en segundos, y se pasa por los sanitizadores.
3. **Tablas por octavas** para todas las formas, incluidas las del usuario, leídas con un interpolador de cuatro puntos hecho para ellas: con las tablas más brillantes mide −81 dB, y una
   cúbica se queda en −52. Se preparan en otro hilo y se comparten entre instancias.
4. **Todo lo que distorsiona, a 2x por voz** con medias bandas IIR; 4x para calidad alta y para exportar. 8x no aporta. El Sub directo pasa por el mismo retardo.
5. **Filtros:** el `Svf` de Valley y un ladder propio de retardo cero, con el nombre del modelo real.
6. **Voces:** 16, más 4 para apagar en 5 ms las robadas. Se roba primero la que se está soltando y luego la más antigua. Tope de granos y de unison por instancia.
7. **Salida limpia:** suma lineal, con un techo que baja el volumen solo por encima de −1 dBFS, y sin continua (paso alto a 5 Hz a la salida).
8. **Granos con el motor de Granite,** que ya tiene ventanas, límite de granos y muestras por niveles.
9. **Presets como datos** (un archivo con ids, no números dentro del código).
10. **La ventana, con las piezas de las caras de los efectos** (`Source/UI/Faces/`): satinado marfil, pantallas grafito y ámbar solo en lo que se edita. Cada zona se
    repinta cuando cambia lo suyo.

### Qué se toma de las referencias (página 8)
Ideas de funcionamiento sacadas de manuales y páginas oficiales. No se copia ninguna interfaz ni ningún preset, y ninguno de estos sintetizadores se ha probado ni
escuchado aquí.

| Idea | De quién | Tarea | Hoy en ORIGIN | En ORIGIN 2 | Fase |
|---|---|---|---|---|---|
| La cantidad se ajusta en el propio mando; la matriz queda para el detalle | [Current](https://manual.minimal.audio/current-manual/modulation/modulation-system), [Pigments](https://arturia.com/products/analog-classics/pigments/details) | Modular el corte y decidir cuánto | 2 acciones, la segunda lejos del mando | 2, las dos en el mando | 1 |
| Pasar por un modulador enciende lo que mueve | [Rift](https://manual.minimal.audio/rift-manual/modulation/modulation-system) | Saber qué hace un LFO | Abrir Routes y leer 12 filas | Pasar el ratón, sin clics | 1 |
| Macros siempre a la vista | [Absynth 6](https://native-instruments.com/ni-tech-manuals/absynth-6-user-guide/en/absynth-6-overview) | Mover el sonido desde cualquier página | Solo 4, y solo en Main | Fijas en la ventana, con segundo banco | 1 |
| Fase inicial y su azar, por oscilador | [Serum 2](https://static.xferrecords.com/Serum%202%20What's%20New.pdf) | Golpe siempre igual, o vivo | Un «Free Phase» para los tres | Dos mandos por fuente | 2 |
| La variación de cada voz, separada por parámetro, y la deriva aparte | [Diva](https://u-he.com/products/diva/) | Un acorde que respira sin perder el centro | Drift, y Spread, que desafina | Unison, deriva y ataque por separado, los tres hasta cero | 2 |
| Los graves aguantan aunque cambie el timbre | [Razor](https://www.native-instruments.com/en/products/komplete/synths/razor/errorsmith-on-razor/) | Distorsionar sin perder peso | El Sub entra en la `tanh` común | Sub directo y graves protegidos | 2 y 3 |
| Una precisión en directo y otra al exportar | [Diva](https://u-he.com/downloads/manuals/plugins/diva/Diva-manual-de-usuario.pdf) | Exportar mejor sin cargar el directo | Un selector a mano, y 4x no mejora | Automático: 2x en directo, 4x al exportar | 3 |
| Modular cuánto modula otro | [Phase Plant](https://kilohearts.com/docs/modulation) | Un LFO que crece con la rueda | No se puede | Columna Via | 4 |
| Envolventes largas, con muchos puntos, bucle y tempo | [Absynth 6](https://www.native-instruments.com/products/absynth) | Una textura de 30 s | ADSR | Envolvente de puntos | 4 |
| Variaciones que se alejan poco a poco del original, y vuelta atrás | [Synplant 2](https://www.soundonsound.com/reviews/sonic-charge-synplant-2) | Cinco versiones de un bajo sin tocar el sub | Randomize, sin cantidad ni semilla | Cantidad, semilla y bloqueos; volver, un clic | 5 |

Mirados sin sacar nada distinto: Vital y Falcon. Sin mirar todavía: Reaktor, Zebra 2, Generate y Omnisphere.

---

## 7. Plan por fases

Cada fase acaba subida a `main`, con la CI en verde, capturas y audio para escuchar. **Ninguna empieza sin el visto bueno de Alberto.** El tiempo es
el de Claude trabajando y es una estimación (la fase 2 iba a ser de 3 a 4 h y fueron 5).

| Fase | Qué se podrá hacer al acabar | Se da por buena si | Esfuerzo | Tiempo |
|---|---|---|---|---|
| **1. Sección vertical** (hecha, §9) | Tocar un sonido nuevo completo en una ventana como la de la maqueta: OSC A con tablas, filtro con su curva, ENV, LFO, arrastrar el LFO a Cutoff, teclado y ruedas, guardar y abrir | Classic idéntico. OSC A por debajo de −70 dB. Corte real a menos del 3 % hasta 16 kHz en 44,1, 48 y 96 kHz. Todos los clics por debajo de −80 dBFS. Un gesto, un paso de deshacer. Textos a 4,5:1 o más | Máximo | ~3 h |
| **2. Fuentes** (hecha, §10) | OSC B y C, granos (Position, Size, Density, Jitter, Spray, Pitch, Freeze y semilla), armónico, Sub directo, unison, deriva y ataque por separado, FM, PM, AM, Ring, Sync, Warp y Fold | FM afinada y por debajo de −60 dB hasta C7. Modo estable: golpe idéntico. Modo orgánico: media a menos de 1 cent en 20 s. Tope de CPU | Máximo | ~3 h |
| **3. Filtros y saturación** (hecha, §11) | Dos filtros en serie, paralelo o por oscilador; saturación cálida con Drive, Bias, Tone, Dynamics, Mix y Output | A 2x, menos de −55 dB en C8. Sin continua (−60 dB). Más cuerpo que filo: energía de 100–350 Hz frente a 3–8 kHz, a igual volumen | Máximo | ~4 h |
| **4. Modulación y efectos** (hecha, §12) | LFO libres o enganchados al transporte, por voz o globales; matriz con Curve, Via y Bypass; secuenciador por pasos; efectos (EQ, multibanda, reverb…) con orden libre y en paralelo | Bucles, saltos y cambios de tempo sin deriva. Quitar un origen no mueve los demás. Graves en mono intactos | Alto | ~3 h |
| **5. Presets y banco de escucha** (hecha, §13) | Init, favoritos, presets propios, variaciones con semilla y bloqueos, muestras que viajan con el proyecto y los seis sonidos del encargo con su MIDI y su WAV | Abrir en otra carpeta y recuperar la muestra. Presets a ±2 LU. Escucha de Alberto | Alto | ~3 h |
| **6. Validación final** | Matriz completa de frecuencias y bloques, 10 minutos sin cortes, vídeo e informe | Lo que pide la página 11, en la CI de Windows y en el PC de Alberto | Alto | ~2 h |

### Lo que hace falta de Alberto
- **Escuchar:** las fases 2 a 5, los modelos de filtro (§14) y los efectos de la biblioteca en la cadena (§15) están medidos, no oídos. Qué presets se quedan, si Warm es el punto de partida y si los efectos suenan como espera lo dice él.
- Si tiene algún proyecto con ORIGIN, una copia para las pruebas: los ocho de `Tests/Origin/proyectos` están hechos aquí, con el motor de hoy.
- Las grabaciones de Glass Insects y Slow Fault iban a ser suyas. Prefirió que se buscaran: son de VCSL, de dominio público (CC0). Si graba las suyas, se arrastran al oscilador y ya está.
- Mientras dure, que ChatGPT no toque los archivos de ORIGIN (`Source/UI/Origin*.inc`, `Source/Engine/Effects/Origin*`).

---

## 8. Lo que no está comprobado

De ORIGIN 2, además:
- **La presión y el Slide (CC 74) con un controlador de verdad**, y la ventana en Windows con el ratón de Alberto.
- **Lo fluida que va la ventana en su PC.** En la CI de Windows, que no tiene tarjeta gráfica y emula Direct2D con el procesador, cada fotograma cuesta de 14 a 32 ms, según la máquina que toque. Con tarjeta tiene que ser mucho
  menos, pero no está medido.
- **Los efectos, de oído.** Están medidos (§12); si la reverb es bonita, si el multibanda aprieta donde toca y si el Drive tiene el carácter que se busca, lo dice Alberto.
- **Cómo quedan frente a los de Valley.** Son otros, hechos para ir dentro del sonido (§12), y no se han comparado con Estuario ni con los demás.
- **Si los sesenta y ocho presets gustan,** y si las variaciones dan algo que apetezca usar. Se han medido y se han mirado sus espectrogramas; escucharlos, no se han escuchado.
- **La compensación de volumen de Bend y Asym, y el Auto de la saturación, de oído.** Igualan la energía; que se note parejo lo dice quien escucha.
- **Que la saturación suene cálida.** Está medido que añade cuerpo y no filo (§11). Si gusta, y si el punto de partida (Warm, 12 dB, hasta 2,5 kHz) es el bueno, lo dice Alberto.
- **Oír una muestra antes de soltarla.** Se oye al soltarla (si la canción está parada) y con el botón de escucha de su oscilador; mientras se arrastra, no: el trozo de un clip no existe hasta que se suelta.

Del resto:

- **CPU en el PC de Alberto** y con su tarjeta. Los porcentajes de arriba son de un servidor; en su PC deberían ser menores, pero hay que medirlo.
- **El sonido, de oído.** Claude no oye: mide. Tampoco se ha comparado con Serum 2, Vital, Diva ni los demás de la página 8.
- El teclado MIDI, el pedal, la rueda y la presión con un controlador de verdad. En el código están el MPE por canal y CC74, pero no la presión por nota.
- La ventana en Windows a 125, 150 y 200 %: las capturas son de Linux.
- Mac: no se compila.

---

## 9. Fase 1: lo que hay y lo que mide

**ORIGIN 2** sale en la biblioteca y en el menú de instrumentos, junto al ORIGIN de siempre.

| Archivo | Qué es |
|---|---|
| `Source/Engine/Origin2/OriginParams.*` | Los 206 parámetros, los orígenes y los destinos de la matriz. Lo guardado va por id; las opciones solo se añaden al final |
| `Source/Engine/Origin2/OriginTables.*` | Diecinueve tablas propias, de 65 ciclos, y el interpolador |
| `Source/Engine/Origin2/OriginEngine.*` | Voces, osciladores, filtros, envolventes, LFO, matriz y salida. Sin JUCE |
| `Source/Engine/Origin2/Origin2.*` | El instrumento: automatización, tablas en otro hilo, A/B, Compare, presets |
| `Source/UI/Origin2/` | La ventana, la vista de la fila y sus pruebas |
| `Resources/Origin/Origin2Presets.json` | Los presets, hechos con `Tests/Origin/presets_origin2.py` |

### Contra lo pedido
| Criterio | Antes (ORIGIN) | ORIGIN 2 | Pedido |
|---|---|---|---|
| Aliasing de las tablas, la peor de 19, de C2 a G7 | −29 a −12 dB | −81 dB | −70 |
| Corte real, los diez filtros, hasta 16 kHz, a 44,1, 48 y 96 kHz | Se queda en 6 kHz | Menos del 1 % de error | 3 % |
| Autooscilación del ladder | No llega | Afinada: 0,07 % de error, el peor | 3 % |
| Clics, por encima de 9 kHz, con un seno a −13,7 dBFS | −22 a −39 dBFS | −81 dBFS el peor (la fase 1 decía −80,6 mirando un solo momento de la onda; en cuatro eran −77, arreglado en la 2) | −80 |
| Mismo audio con cualquier bloque | Sí | Sí (bloques de 1 a 2048) | Sí |
| Que cada mando, origen y destino de la matriz cambie el sonido | Sin medir | 232 de 232 | Todos |
| Un gesto, un paso de deshacer | Con el arreglo de `2a10a47` | Sí, también conectar una ruta o cargar un preset | Sí |
| Contraste de los textos | 1,5:1 el peor, ya arreglado | 4,5:1 o más | 4,5:1 |
| CPU con 8 voces de tres osciladores (un núcleo) | 12,2 % | 3,9 % aquí; 4,1 % en la CI de Windows | — |
| Dibujar todo lo que se mueve, en Linux y sin tarjeta gráfica | 30 ms | 5 ms por fotograma | — |

El Drive a fondo (+36 dB) sigue siendo lo más sucio: con una sierra y según el filtro, entre −63 y −51 dB en C2 y entre −45 y −34 dB en G7, a 2x. A 4x (en Settings, también
solo para exportar) baja a −73…−61 y −59…−42.

### Decisiones que no salían en el plan
- **El Drive** satura con la media exacta de la curva entre dos muestras seguidas. Con `x/√(1+⅔x²)` esa media tiene una forma cerrada sin divisiones entre cero, y
  cuesta una raíz más por muestra. Sin ella, lo peor medido era −20 dB.
- **El techo de la salida** baja el volumen en vez de recortar. Hasta −1 dBFS no toca nada; por encima, cuatro senos a +12 dB salen a 0 dBFS con −119 dB de distorsión. La
  primera versión era una curva fija, y la prueba de aliasing dentro de Valley la pilló: −27 dB con un pulso estrecho.
- **Los moduladores** van cada 16 muestras de cada voz, y todo lo que mueven va en línea recta hasta el siguiente cálculo. Lo que sube y baja el nivel lleva además
  un suavizado de unos 10 ms, para que mover un mando no deje esquinas (desde la fase 2, en dos pasos: con uno solo quedaban).
- **Un LFO en Free es uno solo para todas las notas,** así que su Rate lo mueven las macros, los controles MIDI y la última nota tocada, pero no las ENV ni los demás LFO, que son
  de cada nota. La ayuda del botón lo dice.
- **Cada lado de A/B** guarda también su nombre y su preset de partida, para que Compare vuelva al suyo.
- **ENV y LFO están siempre a la vista,** también en Mod Matrix y en Settings, y con ellos las macros, la salida y el teclado.
- **La salida solo se lee en un sitio.** La maqueta la enseñaba dos veces.
- **FX no tiene pestaña todavía:** saldrá cuando haga algo (fase 4).
- **El teclado de la ventana elige su pista** antes de tocar, para que suene ese instrumento y no otro.

### Cómo se comprueba
    python Tests/Origin/medir_motor.py build/Origin_motor_test <carpeta>       # el motor suelto, tres minutos
    python Tests/Origin/medir_motor.py "<Valley S>" <carpeta>                  # el instrumento entero, con los mismos límites
    VALLEY_SELFTEST_SOLO=origin "<Valley S>" --selftest <carpeta>              # presets, proyectos, deshacer y los gestos de la ventana
    VALLEY_ESTRES_MAS=origin2 "<Valley S>" --stress 60 --virtual
    Tests/Origin/sanitizar.sh <compilación> <rtsan|asan> <carpeta>
    "<Valley S>" --demo-origin2 [preset] --virtual
    python Tests/Origin/demo_origin2.py "<Valley S>" <carpeta>                 # audio y MIDI para escuchar, y la comparación con el de siempre

---

## 10. Fase 2: las fuentes

Los tres osciladores pueden ser cualquiera de los tres motores, con su propio editor en grande (el icono de la esquina). Al cambiar de motor cambian los mandos en el mismo sitio, y al volver está
todo como se dejó.

| Archivo | Qué es |
|---|---|
| `Source/Engine/Origin2/OriginOscillator.*` | Una fuente de una voz: tabla, granos o parciales, con su unison, su modulación, su Warp y su Fold |
| `Source/Engine/Origin2/OriginTextures.*` | Ocho texturas propias para los granos, hechas con cuentas la primera vez que se piden, y el afinador de las muestras |
| `Source/Engine/Origin2/OriginSimd.h` | Lo de cuatro en cuatro |
| `Source/UI/Origin2/OriginSources.*` | El panel de cada fuente, pequeño y grande, y las pantallas de granos y parciales |

ORIGIN 2 pasa de 206 a 279 parámetros y de 47 a 87 destinos en la matriz. Lo guardado con la fase 1 se abre igual.

### Contra lo pedido
Motor suelto, 48 kHz, de C2 a C7, salvo donde se dice otra cosa.

| Criterio | ORIGIN de siempre | ORIGIN 2 | Pedido |
|---|---|---|---|
| Aliasing de FM, la peor | No tiene | −69 dB | −60 |
| Aliasing de PM, la peor | −22 dB (allí se llama FM) | −68 dB; −62 a 44,1 kHz | −60 |
| AM y Ring | — | −98 dB | −60 |
| Sync · Bend y Asym · Formant · Fold | −21 · −35 · — · −88 | −83 · −78 · −89 · −89 dB | −60 |
| Mezclas de modulación, Warp y Fold a la vez | — | −63 dB la peor de 156 | −60 |
| Cuatrocientas cadenas al azar de tres osciladores | — | Mediana −104 dB; tres pasan de −60 (la peor, −52) | — |
| Barridos: un LFO de 11 Hz que recorre medio mando. Lo que no se repite en cada vuelta es ruido del propio movimiento | Sin medir | PM −69, FM −74, consigo mismo −91, AM y Ring −101, Sync −68, Bend −69, Asym −70, Formant −57, Fold −63, Tilt −45 dB | — |
| Afinación con PM y FM | — | 0,0006 cents | 0,1 |
| Modo estable: un golpe y el siguiente | Idénticos en Sine; hasta −1 dB de diferencia en otros | Menos de −180 dBFS de diferencia | Idéntico |
| Modo orgánico: lo que se aparta la media en 20 s, con Drift al 100 % | — | 0,39 cents, y cada nota se pasea ±12 | 1 cent |
| Tope de CPU: lo peor que se ha encontrado, con 16 notas puestas | 192 % de un núcleo (granos con unison) | 34 % | Que lo haya |
| CPU con 8 voces de tres osciladores, sin nada nuevo | 12,2 % | 4,4 % (3,9 en la fase 1) | — |
| El peor clic de 88 cosas que se mueven o cambian con la nota puesta, cada una en cuatro momentos de la onda | −22 dBFS | −81 dBFS | −80 |
| Mandos, orígenes y destinos que no cambian nada | Sin medir | 0 de 351 | 0 |

Los trece presets y 120 ajustes al azar de la fase 1 suenan igual: la mayor diferencia, −119 dBFS, está al final de una cola que ahora se deja acabar.

### PM y FM no son lo mismo
- **PM** mueve la fase. A fondo la mueve dos vueltas a cada lado (índice 4π), las mismas en todo el teclado: el timbre no cambia de una nota a otra. Es lo que casi todos los sintetizadores
  digitales llaman FM, y lo que el ORIGIN de siempre llama «FM C to A».
- **FM** mueve la frecuencia de verdad. Con la misma cantidad, cuanto más grave es quien modula, más índice: el timbre cambia con el tono. Se calcula sumando la señal en una integral que pierde
  despacio (5 Hz). Así, si el modulador trae continua o su media no es cero, la nota no se desafina, que es lo que le pasa a la FM directa.
- **AM y Ring** llevan compensación de volumen: subir la cantidad cambia el timbre, no el nivel. **Bend y Asym** también, y es exacta: se sabe cuánto va a sonar cada ciclo doblado sin medirlo.
- **Sync** se engancha a la nota de otro oscilador o a la suya propia, y la cantidad es cuánto más deprisa va el enganchado (hasta cuatro octavas).

### Los círculos
Cada oscilador elige un solo origen: A, B, C, el Sub o él mismo. Si A escucha a B y B a A, no hay orden posible y uno de los dos tiene que ir tarde. Se resuelve así:
- Los que forman el círculo se calculan muestra a muestra, al doble de frecuencia, y el que va antes por orden de letra oye al otro con **una muestra** de retraso. Los que no forman parte van por bloques.
- El que se escucha a sí mismo usa la media de sus dos últimas muestras: es lo que evita el pitido agudo de la realimentación de fase.
- Lo que vuelve se toma **antes** del Fold, y en AM y Ring no pasa de 1,22. Sin eso, el círculo acaba en ruido o se apaga solo.
- A cantidades altas, un círculo puede volverse ruido, como en cualquier sintetizador con realimentación: entre el 5 y el 10 % de los círculos al azar pasan de −60 dB. Sin círculos, tres de novecientos.

### Qué hace falta para que no ensucie
- La fase doblada se lee en dos versiones vecinas de la tabla, elegidas por lo deprisa que va en su peor momento, no por la nota.
- El salto de Sync se redondea con la onda de verdad a los dos lados. Se sabe cuándo llega cada salto, y por eso no hace falta retardo.
- Quien modula en PM y FM pasa por tres polos suaves cuya frecuencia depende de la cantidad: a poca cantidad no se nota, y a mucha una sierra no puede saltar más de lo que cabe.
- Bend, el Fold y los parciales más altos ceden en las notas muy agudas, y llegan a su tope sin esquina. Lo que dibuja la ventana es lo que se pide, no lo que cede.
- Lo que mueve la fase va en curva de un cálculo al siguiente (cada 16 muestras), no en recta. En un barrido rápido, con rectas, los agudos temblaban: −33 dB en Formant y −62 en PM.

### Unison, deriva y variación, por separado
| Mando | Qué hace | A cero |
|---|---|---|
| Unison, Detune, Width (por oscilador) | Hasta 16 voces, repartidas igual a los dos lados: la media no se mueve (0,07 dB entre lados) y el volumen tampoco (±0,2 dB) | Una voz |
| Drift (común) | Cada voz se pasea despacio, centrada en su nota | Fija |
| Variance (común) | Cada golpe sale algo distinto: hasta ±3 dB, ±7 semitonos de corte, otro ataque y otra fase de salida. La afinación no se toca | El mismo golpe siempre |
| Phase y Phase Random (por oscilador) | Dónde empieza la onda, y cuánto de eso es al azar | Siempre igual |

En mono, una sierra con siete voces abiertas pierde 3 dB, como tiene que ser. El Sub va aparte, en mono, y con su propia fase de reinicio.

### Granos
- Hasta 32 a la vez por voz, con ventana suave, y el volumen no sube al apretarlos (de 25 a 200 por segundo cambia 1,6 dB).
- **Seed** repite la misma nube en cada golpe; con 0 es otra cada vez.
- El audio es una de las ocho texturas propias o una muestra del proyecto de hasta 60 s: se arrastra un clip o un archivo encima del oscilador. Se guarda con el proyecto y se afina sola.
- El unison, el Sync y el Warp no se usan con granos: sus mandos salen apagados.

### Harmonic
- De 1 a 128 parciales, con Tilt en dB por octava (se aparta 0,006 dB de lo que dice), Odd/Even, Focus alrededor de Position y Stretch para separarlos de su sitio.
- Position y Focus hacen de formante sin filtro.

### Tope de CPU
Cada voz tiene un coste, según el motor, el unison y lo aguda que sea. Cuando no caben más, se apaga la que se está soltando o la más floja, en 5 ms. La ventana lo dice: «3 of 9 voices». Lo peor que se
ha encontrado cuesta 8 veces lo que ocho voces normales: un 34 % de un núcleo de este servidor.

### Fallos que han salido por el camino
**De la fase 1:** una nota en la primera muestra de la canción, recién abierto el proyecto, cruzaba durante 3 ms desde otro modelo de filtro, y su golpe salía distinto de los demás. Y los clics se medían en un solo
momento de la onda, el bueno: en otros llegaban a −77 dBFS. Arreglado, y las dos cosas se miran ahora.

**De Valley:** con la rueda o las flechas, Tracktion partía el gesto en varios pasos de deshacer a los 350 ms: Ctrl+Z devolvía el sonido, pero el proyecto se quedaba con el valor de después. Pasaba en las caras de
**todos** los efectos. Ahora un gesto es un paso, dure lo que dure (`Link`, en `Source/UI/Faces/Face.cpp`).

### Lo que no llega a más
- Bend y Asym conservan el volumen a medio recorrido (de −2,8 a +0,5 dB en las 19 tablas). A fondo, dos tablas de picos muy finos bajan hasta 17 dB: subirlas más pasaría del techo.
- Con las muestras no hay preescucha antes de soltar (§8).

---

## 11. Fase 3: dos filtros y saturación

Parte de `5313383`. Lo que hay detrás de los osciladores es nuevo: dos filtros, por dónde va cada fuente y una saturación aparte del Drive.

| Archivo | Qué es |
|---|---|
| `Source/Engine/Origin2/OriginFilter.*` | La cadena de una voz: los dos filtros, sus Drive y la saturación. Sin JUCE |
| `Source/UI/Origin2/OriginFilters.*` | Su panel: el camino de la señal, los mandos del sitio elegido y la pantalla de la saturación |

ORIGIN 2 pasa de 279 a 300 parámetros y de 87 a 100 destinos. Lo guardado antes se abre igual, con lo nuevo apagado. El Cutoff de siempre se llama ahora «Filter 1 Cutoff», con el mismo id.

### Contra lo pedido
Motor suelto, 48 kHz, a 2x, de C2 a C8, salvo donde se dice otra cosa.

| Criterio | Fase 2 | Ahora | Pedido |
|---|---|---|---|
| Aliasing en C8 con una sierra y el Drive a fondo (36 dB): el peor de siete modelos | −37 dB (de tres) | −66 dB | −55 |
| Lo mismo con el ladder resonando (2 kHz, Res 80) | −1 dB: más silbido que nota | −58 dB | −55 |
| Dos ladder seguidos, a fondo · dos filtros y la saturación, todo a fondo | — | −74 · −66 dB | −55 |
| La saturación sola, a fondo: Warm · Soft Clip · Fold | — | −68 · −70 · −60 dB, la peor nota | −55 |
| Continua, con el Bias a fondo | — | −148 dB | −60 |
| Cuerpo (100–350 Hz) frente a filo (3–8 kHz), a igual volumen, respecto a saturar todas las frecuencias | — | Warm, de +5 a +13 dB más, según la fuente | Más cuerpo que filo |
| Dos filtros en serie y en paralelo, frente a multiplicar o sumar sus curvas | — | 0,36 y 0,15 dB | — |
| Cuatro fuentes, cada una por un sitio: juntas y sumadas por separado | — | −112 dB de diferencia | — |
| Encender algo con su Mix a cero | — | Idéntico, bit a bit | — |
| Lo directo y lo filtrado llegan a la vez | — | −68 dB de diferencia hasta 18 kHz | — |
| Retardo que declara | 9 muestras | 9, con lo que sea encendido y a 2x o 4x | Que no salte |
| El peor clic de 128 cosas que se mueven o cambian con la nota puesta | −81 dBFS | −81 dBFS | −80 |
| Mandos, orígenes y destinos que no cambian nada | 0 de 351 | 0 de 385 | 0 |
| Barridos: lo que no se repite en cada vuelta de un LFO de 11 Hz | Cutoff −91 dB | Cutoff −91 (ladder con Drive, −82), Drive −97, saturación −78, Morph −69, vocal −69, Comb −57 dB | — |
| Seiscientos ajustes al azar | — | Sin NaN ni notas mudas | — |
| Los 25 presets que ya había | — | A 0,06 LU y 0,5 dB de pico de como sonaban | Iguales |
| CPU con 8 voces de tres osciladores y un ladder (un núcleo del servidor) | 3,1 % | **5,0 %** | — |

En los 25 presets, la zona que más se mueve de las que se oyen lo hace 1,7 dB (Acid Thread, de 3 a 5 kHz); en los demás, 1,3 como mucho (Glass Lead, por encima de 12 kHz).

### La ruta de antes y la de ahora
La misma sierra con el Drive a 36 dB, en G7 y en C8. La referencia es el motor de la fase 2 a 192 kHz y 4x, que son 16x.

| | Antes, 2x | Antes, 4x | Antes, 16x | **Ahora, 2x** | Ahora, 4x |
|---|---|---|---|---|---|
| SVF LP12 abierto | −45 · −42 | −59 · −57 | −96 · −89 | **−75 · −71** | −95 · −89 |
| Ladder LP24 abierto | −40 · −37 | −46 · −44 | −65 · −61 | **−85 · −78** | −106 · −102 |
| Ladder LP24 a 2 kHz, Res 80 | −15 · −1 | −20 · −9 | −34 · −30 | **−67 · −58** | −86 · −79 |
| Ladder HP24, abajo | −44 · −40 | −57 · −55 | −84 · −85 | **−74 · −70** | −95 · −88 |

Con el ladder, a 2x queda más limpio que el de antes a 16x. El sonido no cambia: respecto a esa referencia, donde el ladder satura se parece unos 15 dB más que el de antes, y en lo demás, lo mismo. El nivel
se mueve menos de 0,15 dB; solo el Ladder HP24 con el Drive a fondo, 0,65.

### De dónde salía el silbido, y cómo se ha quitado
- **La cadena va al doble que los osciladores** (192 kHz con la tarjeta a 48). Sube con un filtro de 19 coeficientes, plano hasta 20 kHz. Con uno corto, lo que hay entre 28 y 48 kHz no se oye, pero su reflejo
  llegaba al Drive y volvía: solo eso dejaba C8 en −57.
- **El Drive** toma la media exacta de su curva en medios pasos, y suma cuatro con pesos 1-3-3-1.
- **Lo que más pesa: el ladder satura otra vez.** Lo que el Drive le mandaba por encima de lo que se oye volvía doblado. Entre los dos va ahora un paso bajo de 30 kHz.
- **El ladder**, en una pasada: cada etapa suma la media exacta de su curva, y la de la entrada se calcula ya con la muestra nueva. Dos pasadas dan lo mismo.
- Cada etapa retrasa siempre lo mismo, encendida o no. Lo directo espera también. Por eso encender un filtro no mueve nada de sitio y lo que va en paralelo se suma en fase.

### Por dónde va cada fuente
- Cada oscilador y el Sub eligen: Filter 1, Filter 2, los dos (en paralelo) o Direct. En serie, lo que sale del 1 entra en el 2; en paralelo, se suman.
- En la ventana, cada sitio lleva las letras de lo que le entra. Se arrastran de uno a otro (con Shift, a los dos), y si el filtro estaba apagado, se enciende. Al tocar un oscilador se marca su recorrido hasta la salida.
- Cambiar de camino, de modelo o de serie a paralelo se cruza en 10 ms.
- De serie solo está encendido el filtro 1 y todo va en serie, como antes: el segundo se enciende cuando hace falta.

### Modelos nuevos
Se añaden al final de la lista, y usan un mando más. Se quedan porque cada uno hace algo que los otros diez no pueden:
- **SVF Morph 12:** de paso bajo a paso alto pasando por paso banda. A 0, 50 y 100 % es el LP12, el BP12 y el HP12, bit a bit.
- **Formant:** las tres primeras resonancias de A, E, I, O y U (Peterson y Barney, 1952). Cutoff mueve la garganta entera; con él en 1 kHz, los formantes son los de una voz de hombre. Al elegirlo con el corte abierto, el corte va ahí.
- **Comb + y Comb −:** una línea de retardo afinada: con Key Track al 100 %, a menos de 0,5 cents de C2 a C7, también con Damp. El segundo solo da armónicos impares, como un tubo cerrado. Con un golpe corto de aire hacen de cuerda pulsada (preset Wire Pluck).

### La saturación
Va detrás de los filtros, en cada voz: **sale lo limpio más lo que la curva añade, y eso, solo entre Protect y Tone.** Los graves y los agudos de la fuente no pasan por ella, así que no hay cruce de fase que cuidar.

| Curva | Qué hace, a 24 dB y a igual volumen | |
|---|---|---|
| **Warm** (la de serie) | Asimétrica: armónicos pares e impares. En una sierra de La1, +0,9 dB de cuerpo; saturándolo todo, −4,0 | Es el punto de partida |
| Soft Clip | La misma curva, simétrica: solo impares. +0,1 dB de cuerpo | Sin armónicos pares |
| Fold | Dobla la onda. Mueve la fundamental hasta 3,3 dB | La opción extrema, a propósito |

- **El lado del Bias importa.** Hacia uno, las sierras ganan cuerpo; hacia el otro, lo pierden. Warm trae un poco del bueno. El cuerpo no sube siempre: en una sierra que ya es toda grave, baja 0,8 dB.
- **Auto** iguala el volumen y enseña el ajuste («−13,1 dB»); se puede quitar. De 12 a 36 dB de Drive, el volumen se mueve 2,3 LU en el peor caso.
- **Dynamics:** a 0 % satura siempre igual; a 100 %, según lo fuerte que suena la nota. Del más flojo al más fuerte, el tercer armónico cambia 0 dB o 31.
- La continua del Bias se queda en el paso alto de Protect. La fundamental de los graves se mueve 1,4 dB como mucho (Warm y Soft Clip), y los picos no suben más de 3,8 dB.
- En notas por encima de La4, el Fold cede: cada doblez trae agudos nuevos que ya no cabrían.

### Fallos que han salido por el camino
- **De la fase 2:** un oscilador granular con Ring sobre sí mismo podía dejar la voz muda para siempre (NaN), y con Ring al 100 % sobre sí mismo no sonaba. Arreglado; sale en los ajustes al azar.
- **Al releer el código, con todo en verde:** Formant guarda seis números y tenía sitio para cinco, así que al cambiar de modelo ensuciaba el otro filtro (−79 dB); y la primera nota de la canción con un Comb
  entraba suavizada. Las dos cosas tienen ahora su prueba, y las dos fallaban antes de arreglarlas.
- **Memoria:** las líneas de los Comb pedían 4 MB por instrumento aunque no se usaran. Ahora se piden sin tocarlas y no ocupan hasta que suenan.

### Lo que no llega a más
- **Cuesta más.** Con un oscilador y un ladder, casi el doble; con tres osciladores, 1,6 veces. Juntar las voces de cuatro en cuatro, y no de dos en dos, haría el ladder 1,5 veces más rápido (medido suelto):
  no se ha hecho, porque con una sola voz no ayuda.
- El Fold a fondo se queda en −60 dB en C3 y C8: pasa, pero es lo más sucio.
- El Comb no baja de 32 Hz.

## 12. Fase 4: modulación y efectos

Parte de `be6b9a7`.

| Archivo | Qué es |
|---|---|
| `Source/Engine/Origin2/OriginFx.*` | Los siete efectos y sus dos carriles. Sin JUCE |
| `Source/UI/Origin2/OriginEffects.*` | La página Effects: el camino, la pantalla de cada efecto y sus mandos |
| `Tests/Origin/medir_fase4.py` | Sus medidas: matriz, transporte, secuenciador, Follower, LFO, efectos, colas y graves. Las lleva `medir_motor.py` |

ORIGIN 2 pasa de 300 a 458 parámetros, de 100 a 121 destinos y de 27 a 29 orígenes. Lo guardado antes se abre igual, con lo nuevo apagado.

### Contra lo pedido
Motor suelto a 48 kHz, salvo donde se dice otra cosa. Dentro de Valley da lo mismo.

| Criterio | Ahora | Pedido |
|---|---|---|
| Saltos, bucles, cambios de tempo y doce horas de canción: LFO y secuenciador, frente a haber estado siempre ahí | −103 dBFS de diferencia, el peor | Sin deriva |
| Lo mismo dentro de Valley, exportando con dos cambios de tempo: 54 cortes | En su sitio; entre el primero y el último, 1,2 ms | Sin deriva |
| Quitar el origen de una ruta, su destino o apagarla | Las demás no se mueven: −115 dBFS | No mueve los demás |
| 21 rutas con Curve y Via, frente a la cuenta | −115 dBFS, la peor | — |
| Subgrave (por debajo de 60 Hz) tras cada efecto estéreo, con sus mandos a lo ancho | Los lados, a −28 dB o menos; en mono cambia 0,4 dB como mucho | Intacto |
| Los cuatro estéreo a la vez | Los lados, a −27 dB; en mono, 0,5 dB | — |
| Retardo que declara | 39 muestras, con cualquier cosa encendida, en cualquier orden y carril | Compensada |
| Carril A más carril B iguales | El doble, bit a bit | — |
| El peor clic de 59 cosas de los efectos y los moduladores con la nota puesta (encender, apagar, mover de sitio y de carril, cada mando) | −82 dBFS | −80 |
| Drive: lo que no es de la nota, con una sierra de C2 a C7 y a fondo | −65 dB, el peor de cuatro tipos | −55 (el de la saturación) |
| Volumen con Drive de 6 a 36 dB | Se mueve 1,6 LU como mucho | — |
| EQ: siete curvas frente a la de libro | A menos de 0,01 dB | — |
| Multiband sin comprimir | Plano, a menos de 0,01 dB | — |
| Delay: nueve tiempos · Reverb: seis duraciones, a 44,1, 48 y 96 kHz | 0,007 ms · a menos del 6 % | — |
| Mandos, orígenes y destinos que no cambian nada | 0 de 566 | 0 |
| Seiscientos ajustes al azar | Sin NaN ni notas mudas | — |
| Los 33 presets que ya había | Iguales (−140 dBFS), 30 muestras más tarde. En Gate Chords y Rust Gate la puerta cae hasta 0,5 ms después; el nivel, el mismo | Iguales |
| CPU, con una nota (un núcleo del servidor) | 1,0 %; con los siete efectos, **3,8 %** (Multiband 0,8; Drive 0,7; Reverb 0,6; los demás, 0,1 a 0,3). Ocho voces de tres osciladores, 5,0 %, como antes | — |

### La matriz
- **Cada fila:** Bypass, Source, Amount, Curve, Via y Destination. **Curve** dobla el origen (a los dos lados del cero por igual). **Via** es otro origen que la multiplica, siempre de 0 a 1: con la rueda en Via, el vibrato solo
  entra al subirla. Un origen de dos lados, como Via, va de 0 (abajo) a 1 (arriba); el secuenciador deja pasar lo que tenga por encima de cero.
- El menú separa los orígenes **de cada nota** de los que son **de todas**. Un LFO o el secuenciador cambian de grupo según empiecen con la nota o sigan a la canción.
- **Ciclos:** no hay ninguno que rechazar. Lo único que puede apuntarse a sí mismo es un LFO a su propio Rate, y funciona: usa el valor de 0,7 ms antes. Los osciladores en círculo son de la fase 2 (§10).
- Los efectos son uno para todas las notas. Un origen de cada nota (su ENV, su LFO) los mueve con la **última**; al acabar, las ENV quedan a cero.

### Moduladores nuevos
- **SEQ:** 16 pasos que se dibujan, con largo, división, Glide y Swing. Con la nota o con la canción. Un paso nunca salta en seco: tarda el 2 % de lo que dura.
- **Follower:** sigue lo que suena antes de los efectos. Sirve para que el eco o la reverb se aparten mientras se toca (Nightbus Keys, Comet Tail).
- **LFO:** se editan encima (abajo, «El editor de LFO»); **Smooth**; y **Once**, que da una vuelta y se queda.

### El editor de LFO
Añadido después, a petición de Alberto, que echaba de menos el de Serum 2. La forma son hasta 128 puntos libres (`OriginLfo.h`, sin JUCE: la usan igual el motor, la ventana y las pruebas); la pantalla, en
`Source/UI/Origin2/OriginLfoEditor.*`, vale en su hueco y en grande.

- **Puntos:** doble clic los pone y los quita. Dos en el mismo sitio son un salto en seco. Al tocar un seno o una sierra se convierte en dibujo con los puntos justos (el seno, con cuatro curvas: a un 4 % como mucho del de verdad).
- **Curvas:** un tirador en mitad de cada tramo. Hacia arriba abomba siempre hacia arriba; con Alt, todos a la vez. Partir un tramo no cambia la forma: la curva se reparte.
- **Rejilla:** columnas y filas por separado (**Grid** y **Rows**, también en el panel pequeño). Los puntos van libres; con **Snap** se pegan a ella. Alt hace lo contrario; Shift, fino. Se recuerda para la próxima vez.
- **Varios a la vez:** se eligen de un barrido y se mueven juntos. Copiar, pegar (también en otro LFO), duplicar, borrar y las flechas.
- **Pinceles:** a mano, escalón, rampas, pico y puerta, uno por columna. **Formas:** veinte de fábrica, y las propias, en `Documentos/Valley S/ORIGIN/LFO Shapes`.
- **Punto de bucle:** la primera vuelta va entera, como una envolvente, y después repite desde ahí. Solo si el LFO empieza con la nota.
- **Delay y Rise,** por nota: espera, y entra poco a poco.
- **Medido:** rectas, curvas y saltos, a 0,003 de 2 de su forma; con punto de bucle, 0,017 (en los saltos); con Delay y Rise, 0,005. Los 40 presets suenan igual (−125 dBFS). Veinte mil ediciones al azar, sin una forma rota.
- **No está:** los modos de caos y el dibujo en un plano XY de Serum 2, ni la velocidad por encima de 40 Hz.

### Los efectos
Drive, EQ, Multiband, Chorus, Phaser, Delay y Reverb, después de la suma de las voces. Se arrastran a cualquier sitio de la fila y a cualquiera de los dos carriles: el B parte de la misma señal y se suma con su nivel.

- **¿Por qué no los de Valley?** Son plugins de la pista: no caben dentro de un preset, y cada uno añade su propia latencia. Estos viajan con el sonido. Los de la pista siguen ahí para después.
- **Siempre tardan 30 muestras**, las que Drive necesita para no ensuciar; el carril sin Drive las espera. Así, mover o encender algo no desplaza la nota y los dos carriles se suman en fase.
- **Encender, apagar o mover de sitio** se cruza en 14 ms. Con **Tails**, el eco y la reverb acaban de sonar al apagarlos.
- **Mono Below** (120 Hz de serie): Chorus y Phaser no tocan nada por debajo, y Delay y Reverb lo dejan en el centro. A 82 Hz (Mi1), que está cerca de ese límite, algo llega a los lados.
- **Drive** es como la saturación de las voces (§11): sale lo limpio más lo que añade la curva, solo entre Protect y Tone. La diferencia es que aquí se saturan juntas todas las notas, y eso crea intermodulación: es lo que se busca, o no.
- Lo que mueve la matriz en Volume va delante de los efectos, y el mando, detrás: una puerta corta la nota y deja sonar la cola.

### Fallos que han salido por el camino
- **Al medir:** encender Drive con la nota puesta daba NaN; Chorus entraba con un clic de −33 dBFS; al mover de carril el Delay, −40; Drive dejaba −17 dB de suciedad (las imágenes de lo que entra por encima de 24 kHz se
  mezclaban con la nota); y Chorus y Phaser mandaban el subgrave a los lados.
- **De la fase 3:** el volumen que mueve la matriz dependía de cómo se cortaran los bloques (hasta −24 dBFS de diferencia). Ahora va sobre una rejilla de 32 muestras.
- **Al releer el código, con todo en verde:** con la reverb en el carril B, apagarla cortaba la cola aunque estuviera Tails. Tiene su prueba, y fallaba.

### Lo que no llega a más
- La reverb es algorítmica, con ocho líneas. Para espacios de verdad está Estuario, en la pista.
- El Delay no pasa de 4 segundos: una división más larga a un tempo lento se queda ahí.
- El EQ tiene un corte de graves, dos estantes y dos campanas; no hay corte de agudos aparte.
- En Drive, con una sierra muy aguda, el mando cede: a partir de cierto brillo, cada vuelta más trae agudos que ya no cabrían.

---

## 13. Fase 5: presets y banco de escucha

### Contra lo pedido

| Medido | Sale | Límite |
|---|---|---|
| **Basalt Motion:** la fundamental al barrer Macro 1 de punta a punta | Se mueve 2,5 dB; el mayor escalón de volumen, 0,5 dB | 3 dB |
| **Low Pressure,** tres estados: limpio, cálido y extremo | Solo cambian la saturación y el volumen que los iguala (−15,6, −15,5 y −15,3 LUFS); en mono no pierden nada | 2 LU; 0,1 LU |
| **Split Current:** cada nota, frente a la anterior | Igual (−145 dB). Con la anchura a fondo, los lados a −10 dB y el grave pierde 0,15 dB en mono | −40 dB; 0,5 dB |
| **Glass Insects:** la misma semilla, dos veces (sin eco ni reverb) | Igual (−146 dB); con otra, otro dibujo. En silencio, el 63 % del tiempo | −60 dB |
| **Slow Fault:** del golpe de piano a la masa | Sin clics; treinta segundos sin moverse más de 4,2 dB, y la cola se va sin escalones | 9 dB |
| **Warm Circuit:** el mismo acorde dos veces | Sin Drift ni Variance, igual; con ellos, cada vez distinto | −50 dB; −25 dB |
| **192 variaciones** de los 48 presets, con cantidades de 20 a 100 % | La que más se aleja en volumen de su original, 5,3 dB; ninguna muda ni por encima de 0 dBFS; 188 suenan distintas | 7,5 dB; 0 dBFS |
| La misma semilla | Exactamente la misma | Igual |
| Los 40 presets que ya había | Iguales (−125 dBFS) | Iguales |

El grupo `banco` mide los seis sonidos, y `variaciones`, lo demás (`Tests/Origin/medir_banco.py`). La demostración es `demo_origin2.py … 5`: los sonidos con su MIDI, en WAV de 24 bits a 48 kHz, y las parejas A/B al mismo volumen.

### Lo que hay
- **Grabaciones de fábrica:** *Glass Taps* (24 golpecitos de vasos y metal, 6 s) y *Piano C1* (10 s). Salen de VCSL (CC0) con `Tests/Origin/muestras_libres.py`, y van dentro del programa en FLAC (1,1 MB). Las otras ocho texturas siguen siendo cuentas.
- **Muestras dentro del preset:** al guardar un `.origin`, las suyas van dentro, en FLAC de 24 bits. En otro ordenador pasan al almacén de Valley y suena igual. Si al guardar falta alguna, se dice; si falta al abrir, la pantalla lo pone y con un clic se busca.
  Lo que trae el archivo se mira antes de usarlo (frecuencia, duración, ganancia, nombre): puede ser de cualquiera.
- **Buscador** (`Source/UI/Origin2/OriginBrowser.*`): por nombre, categoría o etiqueta. Las etiquetas salen de los mandos de cada sonido (Granular, Sub, Mono, Reverb…), así que valen también para los propios. Estrella para los favoritos, que se guardan en los ajustes de
  Valley, no en el proyecto. Las flechas de la barra pasan por lo que se haya encontrado.
- **Variaciones** (`Source/Engine/Origin2/OriginVariation.*`, sin JUCE): cantidad, semilla que se puede escribir y siete candados. De serie, Sub, Tuning y Level puestos.
  - Siempre salen del original, no de la variación anterior: por eso la semilla lo recupera. Si se retoca una, la siguiente parte de lo retocado.
  - El azar de cada mando sale de la semilla y de su nombre: poner un candado no cambia lo que les pasa a los demás.
  - Cada una se toca un momento sin que se oiga. Si se aleja más de 5 dB, se repite con menos cantidad; sin el candado Level, se ajusta Output. Tarda unos 60 ms (300 la que más), en el servidor.
  - No toca lo que está apagado, el tipo de motor, las rutas de las macros ni las de la rueda.
- **Escuchar una muestra tal cual:** el botón de su pantalla. También suena una vez al soltarla, si la canción está parada.

### Lo que no llega a más
- Arrastrar una muestra solo la mete en los granos: hacer una tabla de ondas con ella no está.
- Los presets propios con muestras dentro se buscan por su nombre, no por etiquetas: leerlos enteros cada vez que se abre el buscador lo haría lento.
- Una variación con un ataque de más de un segundo se compara con lo que suena en ese segundo.

---

## 14. Los modelos de filtro

Encargo de Alberto del 29-12-2026: «en serum hay muchísimos más tipos de filtros. quiero que estén todos e incluso más». Había 14 modelos y ahora hay **113, en catorce familias**.

### Contra lo pedido
A la izquierda, lo que ofrece el menú de Serum 2 ([guía de EDMProd](https://www.edmprod.com/serum-2-filters/), consultada el 30-12-2026); a la derecha, lo que hace ese papel aquí.
**Se cubre cada familia; no se copia ninguna curva:** los nombres, las cuentas y los puntos de partida son propios, y **no se ha comparado el sonido con el de Serum 2** (no hay uno aquí con el que medirlo).

| En Serum 2 | En ORIGIN |
|---|---|
| Low, High, Band, Peak, Notch | SVF, de 6 a 48 dB por octava (Serum llega a 24) |
| MG Low, MG Ladder, MG Dirty | Ladder, en diez formas, y Ladder Dirty |
| Acid Ladder, EMS Ladder, French LP | Acid Lowpass 18 y Diode Lowpass 24 |
| German LP, Exp MM, Exp BPF | OTA, en cuatro formas, OTA SVF Morph y OTA SVF Bandpass |
| Multi (dos filtros en uno, y los que pasan de una forma a otra) | Dual, quince parejas, y Morphing |
| Comb, Comb 2, combs distorsionados | Comb, Twin Comb y Dirty Comb |
| Flanger y Phaser, con y sin paso bajo o alto | Igual, y Phaser Stages, de 2 a 12 etapas |
| Low, Band y High EQ, Add Bass | EQ (también Tilt) y Low Boost |
| Ring Mod, SampHold (los dos) | Ring Mod, Ring Mod Wide, y Sample & Hold con menos bits |
| Combs, Allpasses, Reverb, Diffusor | Los mismos cuatro |
| Formant, Bandreject, Scream, Wsp, DJ Mixer | Formant (hombre, mujer, niño y Talk), Band Reject, Scream, CMOS Morph y DJ Filter |
| PZ SVF, el que se dibuja | Drawn: hasta cuatro puntos, dibujados dos veces |
| — | **De más:** Chord (cuatro cuerdas afinadas en un acorde), Modal (cuerda, tubo, barra, campana, parche y plancha), Frequency Shifter, Barber Pole, Low Pass Gate, Sallen-Key |

### Cómo se usa
- El menú va por familias, y las flechas pasan al anterior y al siguiente. Al elegir un modelo, el corte, la resonancia y Morph solo se mueven si donde están no se oiría nada; al volver al de antes, vuelve también lo que había.
- **Morph hace una cosa distinta en cada modelo,** y lo dice: su nombre, su unidad y su ayuda cambian con él (Vowel, Offset en octavas, Interval en semitonos, Gain, Stages, Chord, Body, Bits, Mouth…). Se escribe igual: «Minor 9», «A-E», «+7 st».
- **Fat,** en los Ladder, los SVF y los OTA: a cero suenan como antes. Hacia arriba, en los Ladder devuelve los graves que se lleva la resonancia; en los limpios, la sujeta cuando la señal es fuerte.
- **Drawn:** los puntos se arrastran en la pantalla; doble clic pone o quita uno, y con el botón derecho se elige qué es. Está dibujado dos veces, A y B, y Morph va de una a otra. Se guarda en el preset y en el proyecto.
- La pantalla dibuja lo que suena. En los que no tienen curva (los que cambian las frecuencias o son salas) no se inventa una: enseña dónde están sus bandas, sus cuerdas o su nota.

### Lo medido
Grupos `modelos` a `coste` de `medir_motor.py` (`Tests/Origin/medir_filtros.py`), en el servidor: el motor suelto y, menos el coste, también el instrumento dentro de Valley.

| Medido | Sale | Límite |
|---|---|---|
| Los **48 presets de antes** | Iguales, bit a bit | Iguales |
| Los 104 modelos con curva: lo que suena, frente a lo que se dibuja | El peor, a 0,57 dB, en 399 122 armónicos | 1 dB |
| La pendiente de 23 modelos | La que dicen (SVF 48: 49,6 dB por octava; Diode, 22,6; Acid, 16,8) | 1,5 dB por octava; 3 desde 18 |
| Afinación al autooscilar, de C2 a C8 y a 44,1, 48 y 96 kHz | 6 cents la peor | 20 cents |
| Cuerdas y cuerpos (Comb, Twin, Chord, Modal) | 2,8 cents | 6 cents |
| Frequency Shifter: la banda que no toca | De −55 a −100 dB, de E1 a A8 | −44 dB |
| Cambiar de modelo con la nota puesta, 170 cambios | Sin clics | −80 dBFS por encima de 9 kHz |
| Mover cada mando, 339 casos | Sin clics, y los tres mandos hacen algo en los 113 | 60 dB por debajo de lo que suena |
| Aliasing con 18 dB de Drive, el peor modelo | −76 dB | −50 dB |
| Recién elegido, frente a no tener filtro | De −12 a +5 dB | De −20 a +6 dB |
| Coste | De 0,8 (SVF) a 12,4 unidades (Chord), como dice la tabla del motor (una unidad, un 0,051 % de un núcleo por voz en el servidor) | Un factor de 1,6 |

### Cómo está hecho
- **Los catorce primeros no se han tocado:** siguen por su camino (`OriginFilter.cpp`). Los demás salen de `OriginModels.*` (la tabla y lo que se dibuja) y de `OriginKernels.cpp` (lo que suena). En cada uno, el ajuste, el sonido y el dibujo usan los mismos números.
- **Analógicos** (Diode, Acid, OTA, CMOS, Sallen-Key, Scream, Ladder Dirty): el circuito resuelto sin retardo, y en todo lo que satura, la media exacta entre muestras. La afinación se corrige con lo medido, no con la fórmula.
- **Frequency Shifter y Barber Pole:** dos redes de seis polos separan las bandas laterales. Barber Pole las gira y las realimenta.
- **Salas** (Combs, Allpasses, Reverb, Diffusor): a media frecuencia, estéreo, con hasta cuatro líneas por voz. **Cada nota lleva la suya y se va con ella:** duran lo que dure el Release.
- **Modal:** ocho modos y seis cuerpos; de uno a otro se pasa moviendo sus afinaciones y sus duraciones.
- **Memoria:** las líneas de retardo se reservan enteras al preparar (16 MB de direcciones por instancia; solo ocupa lo que se usa).

### Fallos que han salido por el camino
- **La otra banda del Frequency Shifter estaba a −30 dB en agudos:** la red se ajustaba con la tangente, que la desplaza. Sin ella, −55 lo peor.
- **Ladder Dirty se volvía caótico** con notas graves: la realimentación tenía demasiado recorrido.
- **Un chasquido al entrar en Modal,** porque la nota entera llegaba de golpe a unos cuerpos parados: ahora entra en 10 ms.
- **Una ráfaga al pasar de Barber Pole a Sample & Hold:** Morph iba en línea recta de lo que significaba en uno a lo que significa en el otro. Al cambiar de modelo entra directo, y el que se va conserva el suyo.
- **«Major» escrito a mano daba «Major 9».**
- **Dentro de Valley, los de 48 dB por octava se quedaban en 43.** No era el filtro: al salir de cualquier efecto o instrumento propio, la limpieza de Tracktion ponía a cero todo lo que no llegara a −108 dBFS, y eso deja un resto de
  distorsión y rompe las colas al apagarse. Ahora solo quita lo que no llega a −180. Vale para **todos** los efectos de Valley, no solo para ORIGIN.
- **En Linux, cada variación dejaba 16 MB sin devolver:** la memoria de las líneas salía del montón. Ahora se pide al sistema y vuelve entera. En Windows no pasaba, por cómo reserva, pero va igual.

### Lo que no llega a más
- **Escucharlos:** están medidos y dibujados, y nadie los ha oído.
- **Un estado guardado con Morph fuera de cero en un Ladder o un SVF suena distinto:** antes ahí no hacía nada y no se veía. No pasa en ningún preset de fábrica.
- Los analógicos siguen el comportamiento conocido de cada circuito; no están medidos contra un aparato de verdad.
- El tercer y el cuarto punto de Drawn no se automatizan por separado: los mueven Cutoff y Morph.
- Los presets propios guardados con un modelo nuevo no se abren en una versión anterior de Valley.

## 15. Efectos de la biblioteca dentro de la cadena

Encargo de Alberto del 29-12-2026: «quiero una cosa loca en ORIGIN: que en la cadena de efectos puedas insertar un efecto de la biblioteca (el que yo desee, es posible)».
Entran **los 27 efectos de Valley y cualquier VST3 que sea un efecto**, hasta cuatro a la vez, junto a los siete propios.

### Cómo se usa
- **Add Effect,** en la página Effects: el mismo menú que el de la pista. El nuevo entra el último y queda elegido. Se arrastra a cualquier sitio y a cualquiera de los dos carriles; con el botón derecho se apaga, se cambia de carril, se
  cambia por otro (Replace) o se quita (también con Supr).
- **Se ve con su propia cara,** la misma que en la pista. Un VST3 no tiene cara nuestra: enseña la lista de sus mandos, con buscador, y un botón abre su ventana. Al tocar algo en esa ventana, la lista lo pone a la vista.
- **Se modula como lo demás:** un LFO, una envolvente, el secuenciador o un macro se sueltan encima de cualquier mando, en la cara o en la lista. Hasta ocho mandos de fuera a la vez. La cara enseña por dónde va; el valor puesto no cambia.
- Cada uno tiene su piloto y su **Mix**, con lo limpio y lo procesado alineados.
- **Van con el sonido:** en el preset (también la muestra de Estuario y el estado de un VST3), en A/B, en Compare, en el proyecto y al duplicar la pista. En el buscador salen por su nombre. Sus mandos se automatizan desde el arreglo («ORIGIN / Auto Filter: Frequency»).
- Si un preset lleva un VST3 que no está instalado, lo dice, el sonido pasa sin tocar y sus ajustes se guardan para cuando esté.

### Lo medido
En el servidor. El motor suelto, con efectos de mentira que hacen una cuenta exacta (grupo `insertados` de `medir_motor.py`); lo demás, dentro de Valley (`VALLEY_SELFTEST_SOLO=insertados`).

| Medido | Sale | Límite |
|---|---|---|
| Los 48 presets de antes, sin nada metido | Iguales, bit a bit | Iguales |
| Los 27 de Valley, dentro y sueltos, con el mismo sonido | El que más cambia, a −126 dB | −100 dB |
| Uno que retrasa, en cualquier sitio, apagado o a medias | Todo sale en su sitio, a la muestra | −200 dB |
| Los dos carriles, cada uno con su retraso | En fase: −194 dB | −150 dB |
| Meter, cambiar, quitar y mover con la nota puesta | −102 dBFS lo peor por encima de 9 kHz | −80 dBFS |
| Un macro en un mando, frente a ponerlo a mano | Igual (−240 dB) | −74 dB |
| Un VST3: exportar, con el retardo compensado | En su sitio (−180 dB) | −100 dB |
| Guardar y abrir, preset, deshacer | Suena igual (−240 dB) | −100 dB |
| Lo que cuestan | Lo mismo que en la pista: Spectra, 5,9 % de un núcleo; Topobajo, 3,5; Estuario, 3,1 (2,1 en la pista); los demás, de 0,1 a 1,2 | Solo informa |
| Dibujar la página con el que más cuesta (Mutation) | 8 ms, sin tarjeta gráfica | 60 ms |
| Sanitizadores (Linux) | AddressSanitizer y UBSan, 0 avisos: el motor suelto, la autoprueba y dos estreses de 90 s metiendo y quitando efectos sin parar. RealtimeSanitizer, 0 con los 27 de Valley dentro; con un VST3, solo los cerrojos que Tracktion y JUCE usan ya con cualquiera en una pista | 0 propios |

### Cómo está hecho
- **El motor no sabe qué son** (`Guest` y `GuestList`, en `OriginFx.h`, sin JUCE): son cuatro sitios más de la cadena, con su piloto, su Mix y su carril, y ocho destinos más en la matriz.
- **`OriginInserts.cpp`** pone detrás de cada uno un plugin de Tracktion de verdad, que ORIGIN guarda en su estado (`<ORIGININSERT slot="0"><PLUGIN …/>`): así tiene su ventana, su deshacer y la protección si falla.
  `Source/Engine/GuestHost.h` es por donde el resto de Valley los encuentra (automatización, ventanas, congelar).
- **Los de Valley se tocan en los mismos trozos de 32 muestras que la cadena,** sin retraso añadido. Los VST3, en trozos seguidos de 64, porque muchos no llevan bien los bloques que cambian de tamaño: son 64 muestras más de retardo.
- **El retardo de ORIGIN es el suyo (39 muestras) más el de todos los que lleve,** estén en el carril que estén y encendidos o no: así solo cambia al meter o quitar uno, y nunca mientras se toca.
- **Un cambio de la lista** se prepara entero fuera del audio y se le entrega con un atómico. Si cambia el retardo, la cadena se calla unos milisegundos, se llena y vuelve; si no, se cruza.
- **La matriz no toca el valor del usuario:** en los de Valley suma antes del suavizado (`Effect::push`); en los VST3 hizo falta un parche (`VALLEY_MOVED`, en `docs/TRACKTION.md`).

### Fallos que han salido por el camino
- **El mando de un VST3 se iba con la modulación:** Tracktion vuelve a leerlo del plugin y daba por puesto a mano lo que movía la matriz.
- **Los avisos de un VST3 al cargarse** contaban como cambios del usuario, y un preset recién abierto salía «Edited».
- **Una caja ya quitada seguía debajo del ratón:** un LFO que esperaba encima de la reverb no la abría.
- **Los medidores de las caras temblaban con los graves:** en 32 muestras no cabe la onda entera de una nota de 49 Hz. En bloques de menos de 256 el pico se sostiene un momento (3,9 dB de vaivén, con un límite de 6). También se nota en las
  pistas con un búfer pequeño. Solo cambia lo que se enseña.
- **Al sacar una toma a otra pista,** el VST3 de la copia salía con los ajustes de fábrica: ahora se le piden antes de copiar. Vale para cualquier instrumento, no solo para ORIGIN.

### Lo que no llega a más
- **Escucharlo:** está medido, y nadie lo ha oído. Con VST3 de verdad tampoco se ha probado: solo con el de prueba. Que Alberto meta los suyos.
- **El retardo de un VST3 se compensa al reproducir y al exportar, pero al tocar en directo se nota:** el suyo y 64 muestras (1,3 ms). La página dice cuánto suma.
- Dentro no hay sidechain de otra pista: Compressor, Glue Compressor y Morph escuchan lo que les llega.
- Un instrumento no entra, ni un ORIGIN dentro de otro.
- Un preset con efectos de fuera, abierto en una versión anterior de Valley, suena sin ellos.
