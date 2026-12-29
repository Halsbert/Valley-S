---
name: interfaz-sinte
description: Diseñar, escribir o revisar la ventana de un instrumento o efecto de Valley S. en JUCE (ORIGIN, Granite, caras de los efectos). Úsala al añadir mandos, pantallas, curvas, matrices, arrastrar y soltar, teclado, presets, deshacer, escalado o accesibilidad, y al revisar capturas.
---

# Ventanas de instrumentos en Valley S.

La ventana, la fila de dispositivos y la automatización editan **la misma instancia**. Nada se guarda en la ventana: si se cierra, no se pierde nada y las notas siguen.

## 1. Piezas que ya existen
- `Source/UI/Faces/`: `Link` (parámetro ↔ mando), `Dial`, `Picker`, materiales píxel a píxel (`Pixels.h`), panel liso (`Panel.h`). Úsalas antes de dibujar otra perilla.
- Paleta y letras: `Colours::` y `Fonts::` en `Source/Common.h`. Teclado del ordenador: `Source/UI/ComputerKeyboard.h`.

## 2. Cada mando
- **Nombre, valor con unidad y recorrido real.** El nombre dice lo que hace de verdad (si es modulación de fase, no pone «FM»; el filtro lleva el nombre de su modelo).
- Arrastrar, Shift para ajuste fino, doble clic al valor inicial, rueda, y **escribir el valor** con su unidad («1.2k», «-3 dB», «1/8T»).
- Clic derecho: valor inicial, automatizar y, si tiene modulación, silenciar, invertir y quitar.
- **Un gesto = un paso de deshacer.** `beginNewTransaction` al empezar, y `audio.begin/endParameterGesture` alrededor. Si mueve varios parámetros, una sola transacción.
- Deshacer tiene que devolver lo que suena **y** lo que se guarda: `medir.py … deshacer` lo comprueba.
- La rueda y las flechas son un gesto largo: Tracktion abre un paso nuevo a los 350 ms y el proyecto se queda con el valor de después. `faces::Link` ya lo impide; si no lo usas, `te::Edit::UndoTransactionInhibitor`.
- Se refleja lo que cambie desde fuera (automatización, deshacer, otra ventana), salvo mientras se arrastra.

## 3. Modulación a la vista
- Al arrastrar un origen se iluminan los destinos válidos. Al soltar aparece el arco (en los dos sentidos si el origen es bipolar) y se ajusta desde el propio arco.
- Elegir un origen enseña sus destinos; elegir un destino, sus orígenes. El valor base y el modulado se dibujan distintos.
- Arrastrar y editar la tabla crean la misma ruta. Quitar una no mueve las demás.

## 4. Pantallas
- Cada curva responde a su parámetro o a la señal. Nada de adornos que parezcan medidores.
- La curva **calculada** del filtro y el espectro **medido** se distinguen a simple vista. Ejes con escala.
- El audio publica datos con atómicos; la ventana los lee. El audio nunca espera a la ventana.
- Se repinta solo la zona que ha cambiado, y nada si la ventana no se ve. El fondo y los materiales, en una imagen guardada por tamaño y escala.
- Presupuesto: menos de 4 ms por fotograma en este servidor, sin tarjeta gráfica (la ventana antigua gasta 30).

## 5. Que se lea
- Texto sobre fondo: 4,5:1 o más. Se comprueba en la captura, no a ojo: al cambiar la paleta, ORIGIN se quedó en 1,5:1 y nadie lo vio.
- Ámbar solo para lo que se está editando. El color nunca es la única pista.
- 100, 125, 150 y 200 %. En pequeño se quitan primero los gráficos secundarios; nunca se cortan etiquetas ni mandos.
- Textos en inglés con los términos del sector (lista en `CLAUDE.md`), con `txt ("…")`. Ojo con traducir al revés: «Salida» de una envolvente es Release, no Output.

## 6. Teclado y foco
- Orden de tabulación con sentido, foco visible, flechas para cambiar el valor, Intro para escribirlo, Escape para salir, Shift+F10 para el menú.
- El espacio sigue siendo reproducir y parar, menos en un campo de texto. Al escribir, el teclado musical se calla; al terminar, vuelve.
- Notas sin colgarse: al perder el foco, cambiar de página, cambiar de octava o cerrar con teclas pulsadas, se sueltan todas.
- Cada control, con `setTitle` y su valor con unidad («Cutoff, 1.2 kHz»). Lo dibujado que sea solo adorno, fuera de la accesibilidad.

## 7. La ventana
- Recuerda tamaño y posición por pantalla, y vuelve al escritorio si se ha quedado fuera.
- Guarda `te::Plugin::Ptr`, no punteros sueltos: la pista puede desaparecer al deshacer. Al volver de un selector de archivos, `SafePointer`.
- `AlertWindow::showMessageBoxAsync`, siempre con función de vuelta.

## 8. Antes de dar por bueno
1. Capturas reales de todas las páginas con sonido (`--origin-probe` con `captures`) a 100 y 200 %, y mirarlas una por una.
2. Contraste medido, textos sin cortar, valores con unidad.
3. `--demo-origin --virtual`: tocar mientras se edita, cambiar de página y cerrar con una nota puesta.
4. Coste de pintar, y a cero con la ventana cerrada.
5. Lo que no se haya probado en Windows, con ratón o teclado de verdad, se dice.

Ideas de accesibilidad tomadas de accessible-audio-plugin (fdrv161, MIT).
