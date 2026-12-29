# Chameleon, el sampler

Encargo de Alberto del 29-12-2026: un sampler como el de Logic (Sampler y Quick Sampler), para tocar una muestra o montar instrumentos con muchas. Rama `propuesta/chameleon`, que sale de la de ORIGIN 2. `main`, cuando él lo diga.

## Qué hace
- **Quick:** una muestra. Se suelta, busca su nota y se toca. Classic, One-Shot o Slice (cortes por golpes o en partes iguales, uno por tecla desde C1). Principio, final, bucle con cruce y del revés.
- **Instrument:** zonas de teclas y de fuerza, con su nota original, afinación, ganancia, panorama, bucle y grupo. Se suelta una carpeta y se reparte sola.
- **Reparto:** lee la nota, la capa y la toma del nombre («Steinway_Sus_F#3_vl2_rr1.wav»), y escucha unas cuantas muestras para saber qué octava usa quien les puso nombre (en unas librerías C4 es 60 y en otras C3). Sin nota en el nombre, la busca en el sonido; si no la hay, hace un kit desde C1. Si la carpeta tiene varias articulaciones, pone la que más archivos tiene y deja elegir otra.
- **Sonido:** tres envolventes, seis filtros, dos LFO, matriz de ocho rutas con Via, Mono, Legato y Glide.

## Decisiones
- **Motor propio** (`Source/Engine/Chameleon/`, sin JUCE), no el de ORIGIN 2: un piano con pedal necesita muchas voces, y las de ORIGIN 2 cuestan unas cuatro o cinco veces más. No añade retardo. Su filtro es un SVF lineal, más sencillo que los de ORIGIN 2, y sin Drive.
- **El motor solo sabe de zonas.** La vista rápida es un mapa de una zona, y los cortes, de una por corte.
- **Un mapa no cambia:** se hace otro y se cambia entero. Las voces siguen con lo suyo, y una muestra no se borra mientras alguna la lea (`Sample::inUse`).
- **Lo corto (hasta 120 s en total) viaja con el proyecto**; una librería se queda en su carpeta y se guarda la ruta. En el menú: copiarla dentro, o buscar las que falten.
- **Todo en memoria**, sin leer del disco al tocar. Las de 16 bits se quedan en 16; las de 24 ocupan el doble.
- Al subir una muestra más de una octava se usa una versión a mitad de frecuencia. Con Transpose muy arriba puede faltar esa versión y oírse algo de aliasing.

## Medido (servidor de Linux)
- En su nota, la muestra sale igual bit a bit. Transportada, el ruido queda por debajo de −96 dB.
- 64 voces en estéreo: 10–14 % de un núcleo; con filtro de 24 dB, 15–18 %.
- Piano Knight de VCSL (90 muestras) y vibráfono: bien repartidos y afinados. El piano se carga en unos 2,5 s.
- Repartidas bien también, de VCSL y VSCO 2 CE: arpa, copas de cristal, caja, violines, tuba y contrabajo.
- Gestos, con ratón simulado. **Nada escuchado todavía.**

## SFZ, biblioteca e instrumentos guardados (fase 2)
- **SFZ:** teclas, fuerza, cruces, tomas, bucles (también el que trae el WAV), afinación, envolvente de volumen, grupos, sonidos de soltar, cambios de articulación por tecla, `#include`, `#define` y mandos MIDI donde están de serie. No hace: filtros por zona, curvas de fuerza, anchura ni lo que se mueve con un mando MIDI. Lo que no hace, lo dice al abrirlo. De los 258 SFZ de VCSL y VSCO 2 CE, ninguno pide nada que falte.
- **Biblioteca:** 256 instrumentos libres (179 de VCSL, 75 de VSCO 2 CE, Splendid Grand Piano y Virtuosity Drums; todos CC0 o de dominio público). Se baja cada uno de su GitHub al pulsarlo, a Documentos/Valley S/Chameleon, de una versión fija. El catálogo sale de `Tests/Chameleon/catalogo.py`. Fuera quedan los cuatro del salterio de VCSL: su SFZ pide archivos que no están.
- **Varias articulaciones en una carpeta:** se elige una, o todas con teclas para cambiar.
- **Instrumentos guardados:** un `.chameleon` con todos los mandos y, a su lado, una carpeta con las muestras que iban en el proyecto.
- Los pianos grandes ocupan mucha memoria: el Steinway de VCSL son 543 MB en el disco y más en memoria.

## Pendiente
1. Que Alberto lo escuche y lo pruebe con su teclado y su tarjeta, y que baje algún instrumento (la descarga de verdad, por HTTPS, solo se puede probar en Windows; aquí, con un servidor local).
2. El editor de LFO de ORIGIN 2 aquí dentro. Los efectos de ORIGIN 2 no: la pista ya tiene los suyos.
3. Leer del disco las librerías muy grandes, en vez de cargarlas enteras.
