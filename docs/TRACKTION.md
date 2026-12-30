# Tracktion Engine en Valley S.

## Versión fijada
- Submódulo: `libs/tracktion_engine` → commit `a0d03c5d7f2c6c24c7c25f6e8ead39e7cccf2d99`.
- El mismo valor está en `cmake/PatchTracktion.cmake` (`VALLEY_TRACKTION_COMMIT`).
- Al configurar, CMake comprueba que el submódulo está en ese commit. Si no, **la compilación se para** (salvo `-DVALLEY_ALLOW_OTHER_TRACKTION=ON`).

## Parches (cmake/PatchTracktion.cmake)
Se aplican solos al configurar; si ya están, no hacen nada. Si un texto que buscan no aparece, CMake se para con un error que dice qué parte falla.

| Archivo | Qué cambia | Por qué |
|---|---|---|
| `playback/graph/tracktion_WaveNode.cpp` | Con un modo de warp propio, el audio pasa por el lector de Valley S. (`Source/Engine/Stretch/TracktionStretchHook.h`), que hace warp, tempo y tono en un paso. Marca `VALLEY_STRETCH_HOOK 2`. | Modos Beats, Texture y Complex Pro. |
| `timestretch/tracktion_TimeStretch.h` | Campo de texto extra en `ElastiqueProOptions` con los ajustes del modo. | Guardar Preservar, Grano, Formantes… en el clip. |
| `timestretch/tracktion_TimeStretch.cpp` | Lee y escribe ese campo (formato `2/…`, 6 valores). | Compatible con proyectos antiguos (`1/…`). |
| `plugins/external/tracktion_ExternalPlugin.h/.cpp` | `VALLEY_PLUGIN_GUARD 2`: `prepareToPlay` y `processBlock` de cada VST3 pasan por `valleyGuard` (SEH en Windows, `Source/UI/NativeWindows.cpp`). Si el plugin falla, queda marcado (`hasCrashed`, `getCrashCode`), deja de procesar y no se destruye (se pierde a propósito). | Un plugin que se cuelga ya no cierra Valley S. |
| Los mismos y `plugins/external/tracktion_ExternalAutomatableParameter.h` | `VALLEY_MOVED 1`: `ExternalPlugin::valleyMove` suma algo a un mando desde el hilo de audio sin cambiar el valor del usuario, y lo que llega de vuelta del plugin mientras tanto solo cuenta si es un gesto en su ventana. | La matriz de ORIGIN mueve los mandos de los VST3 que lleva dentro; sin esto, el valor del usuario se iba con lo movido. |
| `model/edit/tracktion_EditUtilities.cpp` | `VALLEY_GUEST 1`: `getTrackContainingPlugin` sube por el estado: un plugin que va dentro de otro es de la pista de ese. | Los efectos de la cadena de ORIGIN: sin pista, Tracktion no graba su automatización. |
| `plugins/effects/tracktion_FourOscPlugin.h/.cpp` + `utilities/tracktion_Oscillators.cpp` | `VALLEY_4OSC 1`: lee el parámetro directo cuando no se está suavizando, guarda los coeficientes del filtro y las tablas de onda viven mientras exista alguna. | Menos CPU por voz y sin rehacer tablas al reconstruir la reproducción. |
| `utilities/tracktion_CrashTracer.h` | `VALLEY_NO_CRASH_TRACER 1`: las macros `CRASH_TRACER` quedan vacías. | Usaban un cerrojo global: bloques de audio de hasta 1 s con muchos hilos. |
| `playback/graph/tracktion_EditNodeBuilder.cpp` | `VALLEY_SRC 2`: al exportar, conversión de frecuencia `sincBest`; los clips con modo propio sin tempo ni tono automáticos no pasan por el estirador. | Exportar 44,1 → 48 kHz con el peor componente a −130 dB. |
| `playback/graph/tracktion_NodeRenderContext.cpp` | `VALLEY_RENDER_OFFSET 1`: al escribir un bloque, respeta el desplazamiento de la vista (la latencia que se descarta al empezar). | Con un efecto con latencia, el primer bloque de cada exportación o pista congelada salía desplazado y dependía del búfer. |
| `playback/graph/tracktion_WaveNode.cpp` | `VALLEY_SRC_PASS 1`: si el clip no se estira y la frecuencia coincide, lectura directa (sin convertir). | Que la conversión de calidad no cueste nada cuando no hace falta. |
| `model/tracks/tracktion_TrackOutput.cpp` | `VALLEY_TRACK_OUTPUT 1`: la salida de una pista a otra guarda también el identificador («track 3 (id 1034)») y es él quien manda. | Se guardaba solo la posición: tras reordenar pistas, deshacer podía dejar la salida en otra pista (o sacarla de su Track Stack). |
| `utilities/tracktion_AudioFadeCurve.h` | `VALLEY_FADE_CURVE 1`: tipos de fundido de `0x10000` a `0x1ffff` con inclinación y pendiente libres. | Las curvas de fundido de los clips se arrastran como en Ableton Live. |

No es un parche (es API normal de Tracktion): `Edit::proxiesDisabled` como rol del Edit, para que Complex Pro no genere proxies.

## Visto y sin tocar
- **La caché de archivos usa un cerrojo en cada lectura** (`AudioFileCache::CachedFile::read`), también en directo. En la prueba de estrés del servidor, con 2 núcleos, sale de vez en cuando un bloque de unos 2 s: al pararlo
  (`VALLEY_STRESS_STOP_ON_SLOW_BLOCK=1`), los hilos de audio daban vueltas esperando ese cerrojo, y lo tenía el hilo principal, que estaba renderizando el mismo clip (soltarlo en Suricaja). Lo que se deduce, sin medirlo: los hilos de
  audio van en tiempo real y, con los dos núcleos ocupados, no dejan turno al que tiene que soltarlo. Con más núcleos que hilos de audio no debería pasar. En el PC de Alberto no se ha visto.

## Comprobación automática
- Local y CI: el paso de configuración de CMake verifica versión y parches.
- CI: además, la autoprueba (`--selftest`) debe acabar en «== TODO BIEN ==»; si no, la CI falla.

## Cómo actualizar Tracktion
1. `cd libs/tracktion_engine && git fetch && git checkout <nuevo commit>`.
2. Cambia `VALLEY_TRACKTION_COMMIT` en `cmake/PatchTracktion.cmake` y la línea de arriba.
3. Configura y compila. Si un parche falla, ajusta el texto buscado en `PatchTracktion.cmake`.
4. Pasa la autoprueba y la prueba de rendimiento (`--benchmark`) y compara con la versión anterior.
5. Commit del submódulo + los dos archivos, juntos.
