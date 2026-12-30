# Chameleon, el sampler

Encargo de Alberto del 29-12-2026: un sampler como el de Logic (Sampler y Quick Sampler), para tocar una muestra o montar instrumentos con muchas. Rama `propuesta/chameleon`, que sale de la de ORIGIN. `main`, cuando él lo diga.

## Qué hace
- **Quick:** una muestra. Se suelta, busca su nota y se toca. Classic, One-Shot o Slice (cortes por golpes o en partes iguales, uno por tecla desde C1). Principio, final, bucle con cruce y del revés.
- **Instrument:** zonas de teclas y de fuerza, con su nota original, afinación, ganancia, panorama, bucle y grupo. Se suelta una carpeta y se reparte sola.
- **Reparto:** lee la nota, la capa y la toma del nombre («Steinway_Sus_F#3_vl2_rr1.wav»), y escucha unas cuantas muestras para saber qué octava usa quien les puso nombre (en unas librerías C4 es 60 y en otras C3). Sin nota en el nombre, la busca en el sonido; si no la hay, hace un kit desde C1. Si la carpeta tiene varias articulaciones, pone la que más archivos tiene y deja elegir otra.
- **Sonido:** tres envolventes, seis filtros, dos LFO, matriz de ocho rutas con Via, Mono, Legato (también entre muestras distintas) y Glide.

## Decisiones
- **Motor propio** (`Source/Engine/Chameleon/`, sin JUCE), no el de ORIGIN: un piano con pedal necesita muchas voces, y las de ORIGIN cuestan unas cuatro o cinco veces más. No añade retardo. Su filtro es un SVF lineal, más sencillo que los de ORIGIN, y sin Drive.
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
- **Biblioteca:** 343 instrumentos libres: 179 de VCSL, 75 de VSCO 2 CE, Splendid Grand Piano, Virtuosity Drums y, desde el 30-12-2026, 87 del mundo y experimentales (más abajo). Todos CC0 o de dominio público, menos el gamelán (Artistic License 2.0). Se baja cada uno de su GitHub al pulsarlo, a Documentos/Valley S/Chameleon, de una versión fija. El catálogo sale de `Tests/Chameleon/catalogo.py`. Fuera quedan los cuatro del salterio de VCSL: su SFZ pide archivos que no están.
- **Varias articulaciones en una carpeta:** se elige una, o todas con teclas para cambiar.
- **Instrumentos guardados:** un `.chameleon` con todos los mandos y, a su lado, una carpeta con las muestras que iban en el proyecto.
- Los pianos grandes ocupan mucha memoria: el Steinway de VCSL son 543 MB en el disco y más en memoria.

## Del mundo y experimentales (30-12-2026)
Pedido por Alberto: más étnicos, sobre todo **de viento y raros**, y más experimentales. Son 87, unos 3,1 GB si se bajan todos, en cuatro familias nuevas (World Winds, World Strings, World Percussion y Experimental), a las que también se han pasado los que ya había (didgeridoo, ocarinas, dan tranh, mbira…). Los pone en el catálogo `Tests/Chameleon/mundo.py`.
- **De dónde:** Karoryfer Samples, FreePats, Simone Piervergili, pattingthestar, Botskiz, Dr. Narayan Bhagawan Raikar, Sonic Pi/Freesound y el gamelán de la Casa da Música de Oporto.
- **SoundFont:** varios vientos asiáticos solo vienen en `.sf2`, así que Chameleon ahora los abre (`ChameleonSf2.*`), también los de Alberto: arrastrados o con Open Samples. Se sacan a Documentos/Valley S/Chameleon/SoundFonts en WAV y un SFZ por instrumento. No hace los filtros ni los LFO del SoundFont, ni los comprimidos (`.sf3`).
- **Mapas propios:** a los que eran muestras sueltas (gamelán, tabla, botellas, ambientes de Sonic Pi) se les ha hecho el SFZ, que va dentro del catálogo. Y a los que sonaban desafinados o en otra octava que la tecla (ganjo, bansuri, flauta de bambú, kora, erhu, cithara, shehnai, cítara húngara, birimbao de boca), se les ha corregido con lo medido en cada muestra.
- **Gamelán:** sus dos escalas no caben en las doce teclas. **Pelog en las blancas** (Do a Si, del 1 al 7) y **slendro en las negras** (1, 2, 3, 5 y 6), con su afinación de verdad. Hay teclas sin sonido porque esa nota no existe o no está grabada. Los gongs cambian de golpe con la fuerza; en el kenong, las notas apagadas están dos octavas por debajo.
- **Medido:** las 6705 direcciones existen; y los 87, bajados con el código de Valley desde un servidor local, abiertos y tocados en diez teclas cada uno: ninguno falta, se cuelga ni se pasa de 0 dB con una nota. **Nadie los ha escuchado.**
- **Suenan más sencillos que en su programa** los de Karoryfer con muchos mandos MIDI (Squynth, Sxnth, Tubaborg, String Cyborgs, Cowsynth, Caveman Cosmonaut): no se hacen sus filtros ni sus LFO por zona, pero están los de Chameleon.
- **Fuera:** los 16 paquetes de signaturesounds.org (la red de este servidor no llega), caracola, shofar, tubos de PVC y duduk (en Freesound, que pide cuenta), Open Samples (su licencia no deja redistribuir), Mellotron, Kudu Shofar y GTown Church (sin licencia), MF Tin Whistle (no comercial), la cithara rasgueada (necesita retardos por mando MIDI), y el guzheng, el xiao y la suona de XSXB (el primero, mal recortado; los otros dos son una flauta dulce y un oboe retocados).

## Que haga caso (30-12-2026)
Alberto lo probó y dijo: «tengo la sensación que no me hace ni caso en general», que de la biblioteca no se podía volver, que Start y End no cambiaban nada y que quería legato. Esto era:

| Lo que pasaba | Ahora |
|---|---|
| Su teclado tocaba la pista elegida, que podía ser otra | Tocar cualquier cosa de su ventana elige su pista |
| Casi todos los instrumentos de la biblioteca traen su envolvente (259 de los 260 SFZ mirados), y ahí **Attack y Release no hacían nada** | Los mandos se ponen donde dice el instrumento y, al moverlos, se mueven todas sus zonas a la vez. En un proyecto de antes suena igual al abrirlo, y desde ahí responden |
| La onda enseñaba una zona y se tocaba otra: el corte no se oía | **Follow Keys:** la última zona tocada es la que se ve y se cambia. **Edit → All Zones:** lo que se cambia en una, en todas (el mismo rato, los mismos dB) |
| Los tiradores solo se cogían a 4 puntos | A 9, más anchos, con el tiempo a la vista. Y **Start y End, también en número** |
| Moverse por el mapa no sonaba | Una zona, la onda o el botón ▶ suenan mientras se aguantan, solos y en su nota. Otro clic en el mismo sitio pasa a la toma de debajo |
| Mandos que no hacían nada sin decirlo (Glide en Poly, Decay con Sustain a 100, un LFO sin ruta…) | Se ven apagados y, al tocarlos, dicen por qué. Cutoff y los demás del filtro lo encienden solos |
| Con la nota puesta, mover la envolvente o el final no se oía hasta la siguiente | Se oye en la que suena, sin chasquidos |
| De la biblioteca se salía con el mismo botón, sin que se supiera | **Back**, Escape, una pestaña o dos clics en un instrumento. Al cargar uno, suena; y hay un teclado para probarlo sin salir |

La prueba «cada mando de la ventana cambia lo que suena o dice por qué no» los recorre todos (97 movimientos, en Poly y en Legato).

### Legato
- **Si la nota nueva cae en la misma muestra** y le queda sonido, sigue la misma y solo cambia de tono. Si se le va a acabar (menos de 2 s y sin bucle), vuelve a entrar.
- **Si cae en otra,** se cruzan: la nueva entra por donde ya ha acabado su ataque (`Sample::settled`, medido al cargarla), con las envolventes y los LFO por donde iban. **Leg X-Fade** es lo que dura el cruce, y **Leg Attack**, cuánto ataque se deja oír.
- **Con Glide,** las dos se deslizan juntas, y se busca dentro de un ciclo dónde coinciden sus ondas: el cruce no hace hueco.
- Medido con los violines de VSCO 2 CE (`Tests/Chameleon/demo_legato.py`): en cada unión el volumen baja 1,7 dB de mediana; en Mono, 25.
- No son transiciones grabadas, como en las librerías de cuerda grandes: es una muestra que se convierte en otra. Si un SFZ trae las suyas (`trigger=legato`), suenan.

## Pendiente
0. **Las que quedan fuera** (arriba, «Del mundo y experimentales»): los de signaturesounds.org y los de Freesound, si Alberto los baja y los pasa.
1. Que Alberto lo escuche y lo pruebe con su teclado y su tarjeta, y que baje algún instrumento (la descarga de verdad, por HTTPS, solo se puede probar en Windows; aquí, con un servidor local).
2. El editor de LFO de ORIGIN aquí dentro. Los efectos de ORIGIN no: la pista ya tiene los suyos.
3. Leer del disco las librerías muy grandes, en vez de cargarlas enteras.
