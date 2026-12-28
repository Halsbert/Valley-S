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
- **Lo que distorsiona** (tanh, fold, FM fuerte) va a 2x con medias bandas IIR (3,25 muestras de retardo, plano hasta 18 kHz). Interpolar en recta y promediar no sirve: −28 dB y pierde agudos.
- **Drive:** la media exacta de la curva entre dos muestras (`Push`, en `OriginEngine.cpp`). Sin ella, −20 dB a fondo aun a 2x; con ella, −34 lo peor.
- **Techo de la salida:** que baje el volumen, no que recorte. Una curva fija por encima de −1 dBFS deja −27 dB de aliasing en cuanto una onda la toca.
- **Filtros:** de retardo cero (TPT o ZDF). Un Chamberlin se queda en 0,12 × la frecuencia de muestreo. Coeficientes con `tan (pi * fc / fs)`, y corte limitado a 0,49 × fs.
- **Continua:** una saturación asimétrica siempre la crea. Restar `tanh(bias)` solo arregla el reposo: hace falta un paso alto por debajo de 10 Hz.
- **Suma de voces lineal.** Una `tanh` común convierte un acorde en ruido (−32 dB con tres senos).
- **Sub directo:** si el resto pasa por algo con retardo, el sub pasa por el mismo.
- Todo lo que dependa del tiempo sale de `rate`: suena igual a 44,1, 48 y 96 kHz y con cualquier bloque.
- Un cambio de motor, de filtro, de orden de efectos o de tiempo de un delay se cruza en 5–20 ms: en seco, clic de −22 a −34 dBFS.

## 5. Números
- Denominadores, `sqrt`, `log` y `acos`, protegidos. Realimentación con tope y sin NaN: un solo NaN deja muda la voz para siempre.
- Acumuladores largos y fases, en `double`. Los denormales ya los apaga el DAW; en un comparador aparte, no (cambian la cola de los efectos con realimentación).

## 6. Parámetros y proyectos guardados
- Los ids no cambian nunca. Lo nuevo, **al final**. Las opciones de un selector se guardan por su número: no se reordenan.
- Nada de `a[325]` ni `set (24, …)`: constantes con nombre (`OriginLayout.h`).
- Si algo cambia el sonido de un preset antiguo, el motor viejo se queda para los proyectos guardados y la conversión es a mano.
- Se leen con `value (i)`: ya llegan suavizados, y con automatización cada 32 muestras.

## 7. Antes de dar por bueno
1. `Tests/Origin/medir.py … --rapido` acaba en `== ORIGIN COMO LA REFERENCIA ==`, o el cambio está explicado. Si es ORIGIN 2, `medir_motor.py`, **con todos los grupos y después del último cambio**, suelto y dentro de Valley.
2. Sanitizadores (órdenes en `Tests/Origin/README.md`): RealtimeSanitizer, AddressSanitizer y UBSan, a cero.
3. Estrés: `--stress 90 --virtual`, y otra vez con `VALLEY_ESTRES_MAS=<lo que has tocado>`.
4. Coste antes y después, con media, p99 y máximo, a igualdad de voces.

Ideas tomadas de sonic-skills (kunitoki, dominio público) y krate-audio (Roland Zwaga, MIT), y de lo medido en `docs/ORIGIN_2.md`.
