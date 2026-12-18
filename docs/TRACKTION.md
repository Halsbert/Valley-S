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

No es un parche (es API normal de Tracktion): `Edit::proxiesDisabled` como rol del Edit, para que Complex Pro no genere proxies.

## Comprobación automática
- Local y CI: el paso de configuración de CMake verifica versión y parches.
- CI: además, la autoprueba (`--selftest`) debe acabar en «== TODO BIEN ==»; si no, la CI falla.

## Cómo actualizar Tracktion
1. `cd libs/tracktion_engine && git fetch && git checkout <nuevo commit>`.
2. Cambia `VALLEY_TRACKTION_COMMIT` en `cmake/PatchTracktion.cmake` y la línea de arriba.
3. Configura y compila. Si un parche falla, ajusta el texto buscado en `PatchTracktion.cmake`.
4. Pasa la autoprueba y la prueba de rendimiento (`--benchmark`) y compara con la versión anterior.
5. Commit del submódulo + los dos archivos, juntos.
