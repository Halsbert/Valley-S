---
name: dsp-tiempo-real
description: Escribir o revisar DSP de Valley S. (motores de ORIGIN y Granite, efectos nativos, cualquier código que corra en el hilo de audio). Úsala al tocar Source/Engine, al añadir un oscilador, filtro, saturación, voz, envolvente o modulador, o cuando haya clics, aliasing, picos de CPU o cortes.
---

# DSP y tiempo real en Valley S.

A 48 kHz y 128 muestras hay 2,67 ms por bloque para **todo** el DAW. Si no sabes cuánto tarda algo, no va en el hilo de audio.

## 1. Antes de escribir
1. Mira qué hay ya: `Svf` y `DelayLine` (`Effects/Effects.cpp`), `fast::tanh` (`Effects/FastMath.h`), el motor de granos (`Granite/GraniteEngine.*`), los efectos nativos.
2. Mide el estado actual con la skill `pruebas-sonoras`. Sin un «antes» no hay forma de saber si mejora.
3. Si es un motor nuevo, en C++ puro, sin JUCE, como `GraniteEngine`: se compila y se mide solo en segundos.

## 2. En el hilo de audio, nunca
- Memoria: `new`, `make_unique`, `std::string`, `juce::String`, `push_back` o `resize` sin reserva, `std::function` con capturas. Tampoco **liberar**.
- Esperas: `mutex`, `CriticalSection`, `wait`. Un `SpinLock` solo con intento (`ScopedTryLock`) y con una salida digna si no se consigue.
- Archivos, consola, `DBG`, mensajes a la ventana.
- `edit.tempoSequence.toBeats/getBpmAt`: toman el cerrojo de la tarjeta. Usa `getInternalSequence()`.

**Dar datos preparados al audio** (muestra, tablas): se construyen enteros en otro hilo, se publican con un `std::atomic<const T*>` y se guarda el anterior hasta
que el audio diga que ya no lo usa. El modelo es `Granite::publish` / `wanted` / `using_`. Para eventos en orden, las colas de `choc` (`modules/3rd_party/choc`).
Si llega un preset nuevo antes de acabar el anterior, se cancela el viejo.

## 3. Voces
- Se reservan todas en `prepare`. Las robadas se apagan en unos 5 ms en voces de más (Granite tiene 4), nunca en seco.
- Orden para robar: las que ya se están soltando, la más floja de ellas; después, la más antigua. **Nunca la recién tocada**: con ataque lento es la más floja.
- Un tope de granos y de unison por instancia. Multiplica el peor caso antes de aceptarlo: voces × osciladores × unison × granos.
- La envolvente es un estado que avanza, no una función de la edad: así un reataque parte del nivel actual y no salta.

## 4. Sonido
- **Afinación:** fase en `double`; nada que mueva la media. La deriva va centrada en cero y separada del desafinado de unison.
- **Osciladores:** ninguna forma sin límite de banda. Tablas por octavas a 2x, con el interpolador de `Source/Engine/Origin2/OriginTables.h` (−81 dB la peor de 19 tablas); con cúbica, las brillantes se quedan en −52, y polyBLEP, en −49…−30.
- **Fase doblada** (PM, FM, Sync, Bend): los armónicos suben con lo deprisa que va la fase, no con la nota. Se elige la versión de la tabla por su peor momento, con memoria de 70 ms (si sigue
  a cada ciclo, el brillo tiembla), y se mezclan dos vecinas.
- **Quien modula también tiene saltos.** Una sierra en PM mueve la fase en una muestra lo que un seno en medio ciclo: tres polos suaves según la profundidad. En FM basta con la cuarta parte, porque va integrada.
- **FM por una integral que pierde** (5 Hz): si el modulador trae continua, la nota no se desafina.
- **Sync:** el salto se redondea con las dos ondas de verdad, la que se corta y la que empieza, con su Fold y su ventana dentro. Con la recta que las une (BLEP de siempre) no llega a −60.
- **Realimentación:** lo que vuelve se toma antes del Fold; en AM y Ring, con tope (1,22). Consigo mismo, la media de las dos últimas muestras.
- **Lo que distorsiona** (tanh, fold, FM fuerte) va a 2x con medias bandas IIR (3,25 muestras de retardo, plano hasta 18 kHz). Interpolar en recta y promediar no sirve: −28 dB y pierde agudos.
- **Drive:** la media exacta de la curva entre dos muestras, en medios pasos con pesos 1-3-3-1, y al doble que los osciladores (`Chain::filter`, en `OriginFilter.cpp`). Sin la media, −20 dB a
  fondo aun a 2x; con ella sola, −34; con todo, −66.
- **Dos curvas seguidas:** entre una y otra, un paso bajo (30 kHz). Lo que la primera deja por encima de lo que se oye, la segunda lo devuelve doblado: era lo peor del ladder con Drive.
- **Subir de frecuencia antes de saturar:** el filtro de subida tiene que quitar también lo que no se oye. Con 11 coeficientes, el reflejo de 28–48 kHz dejaba C8 en −57 dB; con 19, −71.
- **Saturación que respeta el grave:** sumar a lo limpio solo lo que añade la curva, filtrado entre dos cortes. No hay cruce de fase, la continua se queda fuera y Mix a cero es idéntico.
- **Retardo fijo:** cada etapa retrasa siempre lo mismo, encendida o no, y lo directo espera. Así nada salta al encender algo, y en paralelo se suma en fase.
- **Un comb que entra con la nota puesta** deja pasar lo suyo poco a poco (10 ms): si no, el corte vuelve en cada vuelta (−48 dBFS). La nota que empieza entonces, no: entra entera.
- **Techo de la salida:** que baje el volumen, no que recorte. Una curva fija por encima de −1 dBFS deja −27 dB de aliasing en cuanto una onda la toca.
- **Filtros:** de retardo cero (TPT o ZDF). Un Chamberlin se queda en 0,12 × la frecuencia de muestreo. Coeficientes con `tan (pi * fc / fs)`, y corte limitado a 0,49 × fs.
- **Continua:** una saturación asimétrica siempre la crea. Restar `tanh(bias)` solo arregla el reposo: hace falta un paso alto por debajo de 10 Hz.
- **Suma de voces lineal.** Una `tanh` común convierte un acorde en ruido (−32 dB con tres senos).
- **Sub directo:** si el resto pasa por algo con retardo, el sub pasa por el mismo.
- Todo lo que dependa del tiempo sale de `rate`: suena igual a 44,1, 48 y 96 kHz y con cualquier bloque.
- Un cambio de motor, de filtro, de orden de efectos o de tiempo de un delay se cruza en 5–20 ms: en seco, clic de −22 a −34 dBFS.
- **Mandos que mueven un nivel:** dos pasos de 2,5 ms seguidos, no uno de 4. Con uno solo, la salida hace esquina y se queda en −77 dBFS. Lo que entra poco a poco (un parcial, una voz de unison), con `smooth`.
- **Lo que mueve la fase** (profundidad de PM, proporción de Sync, Bend, Fold) no puede ir en rectas de 16 muestras ni tener esquinas (`w > 0 ? 4w : 2w`, `min (x, tope)`): en un barrido rápido deja
  ruido a −30…−60 dB. En `OriginOscillator.h`, `Curve` y `upTo`.
- **Un número medido sobre la marcha** (un pico, un volumen) que decide algo del sonido tiene que quedarse quieto si nada cambia, y no ir por ventanas a su aire: al barrer, tiembla. En `Hold`.
- **Un sí o no que cambia una cuenta** (estar en un círculo, por ejemplo) también es un salto, aunque ningún mando se mueva: se pasa de un valor a otro en 10 ms.

- **Un efecto que se enciende** entra con sus mandos ya en su sitio (una rampa desde cero es dividir por cero) y con lo que le entra también en rampa: el primer eco de una línea vacía es un clic.
- **Al apagarlo**, la ganancia va después de sus filtros, no antes: si no, queda un filtro a medias.
- **Subir de frecuencia antes de una curva:** lo que hay cerca de la mitad de la frecuencia de muestreo deja su imagen al lado, y la curva las mezcla. Que a la curva le llegue solo hasta unos 17 kHz: de −45 a −65 dB.
- **Nada depende de cómo se corte el bloque:** lo que se mira cada N muestras va sobre una rejilla del reloj del motor, no del bloque. Pruébalo con bloques de 1 y de 441.

## 5. Números
- Los estados de cada modelo, con su tamaño comprobado al compilar (`static_assert`): Formant guardaba seis en sitio de cinco y ensuciaba al vecino. AddressSanitizer no ve eso, porque es dentro de la misma estructura; se encontró releyendo.
- Memoria que casi nadie usa (líneas de retardo largas): `calloc` y sin tocarla. No ocupa hasta que suena (los Comb de ORIGIN 2 eran 4 MB por instrumento).
- Denominadores, `sqrt`, `log` y `acos`, protegidos. Realimentación con tope y sin NaN: un solo NaN deja muda la voz para siempre.
- Acumuladores largos y fases, en `double`. Los denormales ya los apaga el DAW; en un comparador aparte, no (cambian la cola de los efectos con realimentación).

## 6. Parámetros y proyectos guardados
- Los ids no cambian nunca. Lo nuevo, **al final**. Las opciones de un selector se guardan por su número: no se reordenan.
- Nada de `a[325]` ni `set (24, …)`: constantes con nombre (`OriginLayout.h`).
- Si algo cambia el sonido de un preset antiguo, el motor viejo se queda para los proyectos guardados y la conversión es a mano.
- Se leen con `value (i)`: ya llegan suavizados, y con automatización cada 32 muestras.

## 7. Antes de dar por bueno
1. `Tests/Origin/medir.py … --rapido` acaba en `== ORIGIN COMO LA REFERENCIA ==`, o el cambio está explicado. Si es ORIGIN 2, `medir_motor.py`, **con todos los grupos y después del último cambio**, suelto y dentro de Valley.
   Un clic se mide en varios momentos de la onda: en uno solo puede salir bien por suerte.
2. Sanitizadores (órdenes en `Tests/Origin/README.md`): RealtimeSanitizer, AddressSanitizer y UBSan, a cero.
3. Estrés: `--stress 90 --virtual`, y otra vez con `VALLEY_ESTRES_MAS=<lo que has tocado>`.
4. Coste antes y después, con media, p99 y máximo, a igualdad de voces.

Ideas tomadas de sonic-skills (kunitoki, dominio público) y krate-audio (Roland Zwaga, MIT), y de lo medido en `docs/ORIGIN_2.md`.
