---
name: pruebas-sonoras
description: Medir y comparar sonido en Valley S. con pruebas que se repiten (aliasing, filtros, clics, continua, nivel, presets, CPU, proyectos antiguos). Úsala antes y después de cualquier cambio de DSP, al preparar demos o comparaciones A/B, y antes de afirmar que algo suena mejor.
---

# Pruebas sonoras en Valley S.

Medir no es escuchar. Las medidas dicen si algo está roto o es distinto; **si suena mejor lo decide Alberto**. No digas que algo supera a otro sintetizador sin haber medido los dos.

## 1. Herramientas
- `Tests/Origin/medir.py` + `--origin-probe`: toca ORIGIN de verdad, sin tarjeta, y analiza el audio. Con `--rapido`, compara con la referencia.
- Motores copiados de una página (Kickopotamus, Suricaja, Percuspín, Grillo): su comparador en `Tests/*/README.md`.
- `--selftest`, `--stress`, `--benchmark-gui`: todo el DAW. `--origin-test --virtual 128`: ORIGIN dentro del DAW (no falla si hay bloques tarde: lee `late=`).

## 2. Qué medir según lo que cambie

| Cambio | Medida | Señal de prueba |
|---|---|---|
| Oscilador, FM, Sync, Fold | Energía que no es armónica, en C3, C5, C6, C7 y G7 | Nota quieta, sin filtro, ventana Kaiser, 65536 muestras |
| Saturación | Lo mismo, más respuesta a 10, 15 y 18 kHz, retardo y nivel | Seno agudo y acorde (intermodulación) |
| Filtro | −3 dB y pico frente a lo que dice el mando, a 44,1, 48 y 96 kHz | Ruido blanco |
| Voces, envolventes, cambios de modo | Pico por encima de 9 kHz alrededor del cambio, frente a la calma anterior | Seno grave |
| Lo que lleve bias o realimentación | Media de la señal frente a su nivel | Ciclos enteros |
| Presets y proyectos | LUFS, bandas (20–100, 100–350, 350–3k, 3–8k, 8–20k), anchura, cola | La misma frase siempre |
| Coste | Media, mediana, p99 y máximo del bloque, sin los primeros | 1, 8 y 16 voces; el peor caso posible |

Siempre además: mismo resultado con bloques de 64, 128, 256, 441 y 512; sin NaN ni notas mudas con ajustes al azar.

## 3. Reglas
- **Lo esperado, con número.** «Ha cambiado» no es una prueba: pasa igual con una regresión. Pon la banda, los dB y la tolerancia.
- Antes de creerte una medida, comprueba que el medidor falla cuando debe (mete un clic, un NaN, una reserva de memoria).
- Compara a **igual volumen**: iguala en LUFS y di el ajuste aplicado. Lo que suena más fuerte parece mejor.
- En mono también: el grave no se puede perder al sumar.
- Semilla fija en todo lo que lleve azar.
- Windows y Linux no dan los mismos bits: compara en dB (0,5 de margen), no bit a bit. En el mismo ordenador, bit a bit.
- Los tiempos de un servidor varían mucho: varias pasadas y la mejor. No los presentes como los del PC de Alberto.
- **No se quita, se afloja ni se salta una comprobación para que pase.** La referencia solo se cambia (`--guardar`) cuando el cambio de sonido es a propósito, y el commit lo explica.

## 4. Demos para escuchar
- WAV de 24 bits a 48 kHz, la misma secuencia MIDI en A y en B, igualadas, con nombres claros (`basalt-motion_A_classic.wav`).
- Solo material propio o libre. Nada de presets ni muestras de otros sintetizadores.
- Al entregarlas, di qué hay que escuchar y en qué segundo. Y qué queda por escuchar: monitores, auriculares y mono.

## 5. Cómo contarlo
Separa tres cosas: lo medido (con ordenador, frecuencia, bloque y número), lo que se deduce y lo que falta por comprobar. Si algo solo compila, no está terminado.

Ideas tomadas de testing-dsp-analysis de krate-audio (Roland Zwaga, MIT) y sonic-skills (kunitoki, dominio público).
