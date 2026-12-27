# Granite

Instrumento granular con los parámetros de Granulator III (Robert Henke y Ableton): los mismos mandos, los mismos
moduladores en cada uno y los mismos nombres. El motor, el sonido de fábrica y la cara son propios.

Sustituye a dos cosas que había antes: el efecto Granite y Granite Keys. Ya no salen en los menús, pero los proyectos que
los llevan se siguen abriendo igual.

## Qué hay
- **Once mandos** (Position, Scan, Grain Size, Shape, Variation, Transpose, Spread, LFO Freq, LFO Amt, Flt Freq y Volume) y
  **65 moduladores**: cada mando tiene los suyos (tabla `hasMod` en `GraniteParams.h`). En total, 112 parámetros, todos automatizables.
- **Classic** (dos granos que se cruzan), **Loop** (un bucle con fundido) y **Cloud** (hasta 20 granos por lado).
- 8 voces, Mono con Glide, Hold, dos envolventes, LFO (Hz, nota o Ratio, ocho formas), y nueve filtros dobles.
- MPE: Note PB, Slide (CC 74) y Press, por nota.
- **Muestra** de hasta 60 s: un clip del arreglo o un archivo de Windows, soltado en el panel o en la cabecera de la pista.
  Se normaliza a 0 dB, como en el original, y se guarda con el proyecto.
- **Capturar:** los últimos 1 a 8 segundos de otra pista (tal como suena, con sus efectos) o del propio Granite pasan a ser la
  muestra. Cancelar vuelve a la de antes. Sin Guardar, la captura se pierde al cerrar.

## Código
- `Source/Engine/Granite/GraniteEngine.*`: el motor, sin JUCE. Cada grano se lee con interpolación cúbica en una de cinco versiones
  de la muestra (una por octava, para que al subir de tono no haya aliasing). Las modulaciones van cada 16 muestras, con el
  reloj del motor y no con los bloques de la tarjeta; con el LFO en Ratio, cada 4.
- `Granite.*`: el instrumento: parámetros, muestra, cambio de muestra sin cerrojos y captura.
- `Source/UI/Faces/GraniteFace.cpp`: el panel. Tres vistas (Muestra, Moduladores y Matriz); con Auto encendido, coger un mando trae la suya.
  Debajo de la pantalla salen los moduladores del mando elegido, y en Matriz están todos a la vez.

## Probar
- `VALLEY_SELFTEST_SOLO=granite`: motor, muestra y captura. Medido: reconstruye la muestra a −127 dB, error de afinación de 0,00
  cents, aliasing a −87 dB, los nueve filtros a menos de 0,003 dB de su fórmula, y el mismo sonido con cualquier búfer (−112 dB).
  Ocho notas gastan un 2,4 % de un hilo en Classic y un 9,4 % en Cloud con densidad 20.
- `VALLEY_CARAS=Granite VALLEY_SELFTEST_SOLO=caras`: el panel (con `VALLEY_PERFIL` deja capturas).
- `VALLEY_ESTRES_MAS=granite` en la prueba de estrés.

## Sin confirmar con Granulator III
La lista de parámetros y cómo se comportan salen de la documentación de su autor. No se ha comparado con el dispositivo abierto en
Live, así que estos números son los que parecían más razonables:
- **Recorridos:** Scan 0–4x, Grain Size 2–2000 ms, Transpose ±48 st, Spread 0–12 st, LFO 0,01–20 Hz, Ratio 0,05–16, Volume −60 a
  12 dB, Density 1–20, Tune ±1 st, Glide 0–2 s, Res 0,3–10, Width ±48 st.
- **Cantidades de los moduladores:** ±200, y las de Transpose y Volume (Vel y LFO) en semitonos y dB, hasta ±48.
- **Variation:** hasta 2 s en Position, ±24 st en Transpose y ±36 dB en Volume.
- **Envolventes:** ataque de 0,1 ms a 30 s; caída y salida, de 1 ms a 60 s.
- **Valores de entrada** de casi todos los mandos.
- **Las curvas** (cómo reparte cada mando su recorrido, y cuánto mueve cada modulador al 100).

**Diferencia conocida:** el original deja elegir en qué punto de la pista se captura (antes o después de los efectos o del mezclador). Aquí
siempre es la salida de la pista.
