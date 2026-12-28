# Suricaja · plan

Cajas, palmadas, rimshots y cross-sticks con capas, como Kickopotamus con los bombos.
Nombre: **suricata + caja**. Es solo una propuesta: no hay nada programado.

---

## 1. Qué es

Un instrumento para diseñar cajas, sobre todo de música electrónica de graves: techno, drum & bass, neuro, dubstep. Funciona como Kickopotamus:

- Cada nota toca una caja entera, sintetizada por capas, sin muestras grabadas.
- Tiene estilos con presets, ALEATORIO, CAOS, rack de efectos y la misma ventana.
- Una pista lleva una caja muy trabajada; no es un kit.

Respecto a Kickopotamus, cambia esto:

- **Velocidad:** cambia también el timbre, no solo el volumen.
- **Variación:** dos golpes seguidos nunca son idénticos, para que un redoble no suene a metralleta.
- **Colas:** las colas se solapan, como en una caja de verdad.
- **Estilos:** de techno a drum & bass, neuro y dubstep, no solo de techno duro.

## 2. Cómo se hace

Sigue la receta que ya funcionó con Kickopotamus y Grillo:

1. **Una página suelta, `Suricaja.html`**, copia de la de Bombo, con las capas nuevas en JavaScript. Funciona sola en
   el navegador y exporta WAV, así que la puedes escuchar antes de que entre en Valley.
2. **El motor pasado a C++**, comparado muestra a muestra con la página. El objetivo es el mismo que con Bombo:
   diferencias por debajo de −120 dB.
3. **El instrumento en Valley**, con la página en una ventana, igual que Kickopotamus.

Lo que se aprovecha de Bombo, sin cambiarlo:

- los bloques COLOR y CAPA de cada capa;
- las capas GOLPE y REALCE, que aquí se llaman TONO y AIRE;
- los nueve efectos del rack;
- los modos de distorsión, el sistema de presets y la ventana.

Bombo y Kickopotamus no se tocan.

## 3. Las capas

Hasta 10 capas por caja, como en Bombo. Cuatro tipos son nuevos y dos vienen de Bombo. «t» son tiempos de negra.
La nota de la caja (**NOTA**) va de C2 a C5, unos 65 a 523 Hz; en Bombo va de G0 a C3.

### PARCHE · el cuerpo (nueva)

El tono del parche. Tiene cuatro modelos:

- **808:** dos resonadores que suenan al golpearlos.
- **909:** dos osciladores con caída de tono.
- **MEMBRANA:** los modos de vibración de un parche redondo, en las proporciones de una membrana ideal (1; 1,59;
  2,14; 2,30; 2,65; 2,92; 3,16; 3,50…).
- **FM:** sonido digital y metálico.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| MODELO | 808, 909, MEMBRANA, FM | Tipo de cuerpo |
| BARRIDO | 0–24 st | Desde cuántos semitonos por encima cae el tono al golpear |
| T.BARRIDO | 1–80 ms | Lo que tarda en bajar |
| CAÍDA | 20–1500 ms | Lo que dura el parche |
| CURVA | 0,3–5 | Forma de la caída, como en GOLPE |
| ARMÓNICOS | 0–1 | Cuánto suenan los modos de arriba (en 808 y 909, el segundo oscilador) |
| SEPARACIÓN | 1,2–3 | En 808 y 909, la distancia entre los dos tonos. En MEMBRANA, estira o encoge los modos: más metálico o más hueco |
| POSICIÓN | 0–1 | (MEMBRANA) Dónde se golpea: en el centro, redondo y grave; hacia el borde, fino y con armónicos |
| APAGAR | 0–1 | Los modos de arriba se apagan antes, como un parche con cinta o gel |
| DUREZA | 0–1 | De baqueta blanda (golpe suave) a dura (golpe brillante) |
| ÍNDICE | 0–10 | (FM) Cuánta modulación: de seno limpio a ruido metálico |
| RAZÓN | 0,5–8 | (FM) Relación entre la moduladora y la portadora |
| T.ÍNDICE | 1–300 ms | (FM) Lo que tarda en limpiarse |

### BORDONERA · los bordones (nueva)

El «chss» de la caja. Tiene tres tipos:

- **ANALÓGICA:** ruido filtrado, el de las 808 y 909.
- **BORDONES:** los alambres golpean el parche de abajo y zumban siguiendo al cuerpo.
- **CRUJIDO:** chasquidos sueltos, para cajas lo-fi y con polvo.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| TIPO | ANALÓGICA, BORDONES, CRUJIDO | Clase de ruido |
| COLOR | 800–12 000 Hz | Centro del ruido: de sordo a brillante |
| ANCHO | 0,2–4 oct | Ancho de banda del ruido |
| CAÍDA | 20–1500 ms | Lo que dura |
| CURVA | 0,3–5 | Forma de la caída |
| RETARDO | 0–10 ms | Lo que tarda en sonar después del golpe |
| TENSIÓN | 0–1 | De bordones flojos (largos y zumbones) a tensos (cortos y secos) |
| ZUMBIDO | 0–1 | Cuánto sigue al PARCHE: el «bzz» de una caja real |
| DENSIDAD | 0–1 | (CRUJIDO) De chasquidos sueltos a ruido continuo |
| ESTÉREO | 0–1 | Apertura estéreo |
| VARIACIÓN | 1–64 | Grano del ruido, como en Bombo |

### BAQUETA · el golpe (nueva, a partir del TRANSITORIO de Bombo)

El primer instante del golpe. Tiene seis tipos:

- **CLIC.**
- **MADERA:** la baqueta en el parche.
- **RIMSHOT:** aro y parche a la vez; es el crack.
- **ARO:** cross-stick, el «toc» seco del liquid y del dubstep deep.
- **ZAP:** un barrido rapidísimo, de electro.
- **RUIDO.**

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| TIPO | CLIC, MADERA, RIMSHOT, ARO, ZAP, RUIDO | Clase de golpe |
| FREC | 200–12 000 Hz | Tono de la parte afinada |
| BARRIDO | 0–48 st | Caída de tono |
| CAÍDA | 1–200 ms | Lo que dura la parte afinada |
| RESONAR | 0–1 | Cuánto resuena el aro (RIMSHOT) o la madera (ARO) |
| DUREZA | 0–1 | Saturación interna |
| RUIDO | 0–1 | Ruido mezclado con la parte afinada |
| TONO | 300–16 000 Hz | Centro del ruido |
| CAÍDA R. | 0,5–100 ms | Lo que dura el ruido |
| ANCHO | 0–1 | Apertura estéreo del ruido |

### PALMADA · las palmas (nueva)

Varias palmadas casi a la vez y una cola. Tiene cuatro tipos:

- **808** y **909**.
- **MANOS:** cada palmada con su propia resonancia.
- **GRUPO:** muchas manos, palmas de estadio.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| TIPO | 808, 909, MANOS, GRUPO | Clase de palmada |
| PALMADAS | 1–8 | Cuántas palmadas hay en cada golpe |
| SEPARACIÓN | 2–40 ms | Distancia entre palmadas |
| DESORDEN | 0–1 | Ni todas a la vez ni todas iguales: humaniza tiempos, volumen y tono |
| CAÍDA | 2–40 ms | Lo que dura cada palmada |
| TONO | 400–5000 Hz | Centro de las palmadas |
| RESO | 0–1 | Resonancia: sonido más hueco |
| COLA | 0–1 | Volumen de la cola |
| CAÍDA COLA | 30–1500 ms | Lo que dura la cola |
| ANCHO | 0–1 | Pone cada palmada en un punto distinto del estéreo |
| VARIACIÓN | 1–64 | Grano |

### TONO · seno afinado (el GOLPE de Bombo, tal cual)

Un seno que cae de tono. Sirve para cajas afinadas de trap, el cuerpo de un tom o un «boing» electrónico. Lleva los
mismos mandos que en Bombo: BARRIDO, TIEMPO, CHASQUIDO, T.CHASQ, FASE, ATAQUE, MANTENER, CAÍDA, CURVA y FORMA.

### AIRE · lo de alrededor (el REALCE de Bombo, tal cual)

Tiene los cinco tipos de Bombo: AIRE, SALA, SCHRANZ, SOPLO y METAL, con los mismos mandos. Sirve para colas de
ruido, una sala propia, texturas rotas y metales.

### MUESTRA · tu audio

Igual que en Kickopotamus. Se arrastra un clip del arreglo o un archivo de Windows al módulo o a la ventana, y entra como
una capa más. Los detalles están en `docs/PARA_COLABORAR.md`, «Audio del arreglo en los instrumentos».

### Mandos comunes de todas las capas

- **COLOR**, igual que en Bombo: ÉNFASIS, CANTIDAD, MODO, DRIVE, MEZCLA, P.ALTO y P.BAJO.
- **CAPA**, igual que en Bombo: VOL, TONO, ESTIRAR, DESPLAZAR, FUNDIDO ENT, RECORTE, FUNDIDO SAL y FORMA.
  Además lleva un mando nuevo:

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| VEL | 0–2 | Cuánto depende la capa de la velocidad. Con 0, suena igual siempre; con 1, normal; con 2, casi solo en los golpes fuertes (por ejemplo, el crack de un RIMSHOT que aparece al apretar) |

## 4. Rack de efectos

Los nueve efectos de Bombo, tal cual:

- DISTORSIÓN
- ECUALIZADOR
- MID / SIDE
- MOLDEADOR
- TRANSITORIOS
- FINALIZADOR
- MULTIBANDA
- FILTRO
- SALA (con su puerta da la caja con reverb cortada de los 80)

Y uno nuevo:

| Efecto | Para qué sirve |
|---|---|
| ECO | Retardo al tempo (de 1/16 a 1/2, con puntillo y tresillo), con realimentación, filtros y ancho: el eco del dub, del dubstep y de los fills |

## 5. TOQUE: dinámica y variación (pestaña nueva del editor)

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| RANGO | 0–40 dB | Diferencia de volumen entre el golpe más flojo y el más fuerte |
| CURVA | −1 a +1 | Cómo se reparte la velocidad: con −1 cuesta llegar a fuerte; con +1, casi todo suena fuerte |
| BRILLO | 0–1 | Cuánto más brillantes suenan los golpes fuertes |
| TENSIÓN | 0–3 st | Cuánto suben de tono los golpes fuertes, como un parche real |
| VARIACIÓN | 0–1 | Cuánto cambia cada golpe: el tono (±10 cents como mucho), las caídas, el grano del ruido y los tiempos de las palmadas |

En el transporte de la ventana hay tres controles nuevos. Ninguno se exporta.

- **VEL:** la velocidad con la que suena la escucha.
- **REDOBLE:** toca ocho golpes en semicorcheas, de flojo a fuerte, para oír la dinámica y la variación.
- **BOMBO:** con BUCLE puesto, la caja suena con el ritmo de su estilo, y con BOMBO también suena un bombo sencillo
  (el GOLPE de Bombo con un clic), para oírla en contexto. El HAT de Bombo se mantiene. Ritmos (en la página):
  - TECHNO y HARD: bombo a negras, caja en el 2 y el 4;
  - DRUM & BASS, NEURO, JUMP UP y JUNGLE: bombo en el 1 y en el «y» del 3, caja en el 2 y el 4;
  - DUBSTEP, RIDDIM y HALFTIME: medio tiempo, bombo en el 1 y caja en el 3;
  - EXPERIMENTAL y LIBRE: bombo en el 1 y el 3, caja en el 2 y el 4.

## 6. Cómo responde a las notas en Valley

- **La nota:** cada nota toca la caja entera.
- **Colas:** se solapan, así que los redobles suenan naturales. Con **CORTAR** encendido, una nota corta la anterior
  con un fundido de 5 ms, como en Kickopotamus.
- **Velocidad:** el volumen cambia de forma continua, según RANGO y CURVA. El timbre (BRILLO, TENSIÓN y el VEL de cada
  capa) va por niveles: se calculan 5 y suena el más cercano.
- **Variación:** se calculan 4 variantes de cada golpe. Cuál suena depende de dónde cae la nota en el compás. Así
  la canción suena siempre igual, al reproducir y al exportar.
- **TECLADO:** como en Kickopotamus. La nota afina la caja, pero solo en las capas con la P encendida.
- **Tempo:** el del proyecto.
- **Exportar y congelar:** dan la caja exacta.
- **Deshacer:** los cambios de preset entran en el deshacer de Valley.
- **Cálculo:** se hace en segundo plano. Cada cambio supone 5 niveles × 4 variantes, 20 golpes. Primero se calcula
  el nivel medio, para que suene enseguida. Objetivo sin medir: tenerlos todos en menos de medio segundo.
- **Coste:** tocar es copiar muestras, así que casi no gasta CPU. La memoria sube a unos pocos MB por instancia, y
  también se medirá.

## 7. Ventana y módulo

**Ventana.** Es la de Bombo adaptada, con la misma placa, las mismas teclas y la misma LCD. Cambia esto:

- las capas nuevas y la pestaña TOQUE;
- VEL, REDOBLE y BOMBO en el transporte;
- NOTA con el rango de una caja;
- una suricata en la LCD que se asoma con cada golpe, más o menos según la velocidad.

**Módulo en la cadena.** Como el de Kickopotamus: LCD con la suricata, ◄ ► y presets por estilo, TECLADO, CORTAR y
el botón para abrir la ventana.

**Navegador.** Instrumentos → «Suricaja · Cajas».

**Diseño visual.** No hay diseño nuevo, porque es el de Bombo. La suricata la dibujo yo, como el hipopótamo, salvo
que prefieras pedírsela a ChatGPT.

## 8. Estilos y presets

Hay LIBRE y 10 estilos. Cada estilo tiene 50 presets (10 familias × 5), generados con sus reglas y equilibrados
solos, como en Bombo. ALEATORIO y CAOS siguen las reglas del estilo elegido.

| Estilo | Carácter | Familias (ejemplos) |
|---|---|---|
| TECHNO | 909, rimshots y palmadas secas, salas oscuras | 909, RIM INDUSTRIAL, PALMADA SECA, METAL, TÚNEL |
| HARD | Hard techno y hardstyle: palmadas y cajas enormes, con distorsión y reverb | HARD TECHNO, HARDSTYLE, RAW, SCHRANZ, GABBER |
| DRUM & BASS | Cajas agudas, secas y con pegada, para rollers y liquid | ROLLER, LIQUID, MINIMAL, SÓLIDA, CLAP |
| NEURO | Neurofunk: cajas procesadas, metálicas y comprimidas al límite | NEURO, METAL, LÁSER, PRENSADA, TECH |
| JUMP UP | Cajas gordas y directas con palmada encima | CLÁSICA, PALMADA, GORDA, CHASQUIDO, SALA |
| JUNGLE | Breaks: cajas acústicas afinadas hacia arriba, sucias | AMEN, THINK, RAGGA, POLVO, PICCOLO |
| DUBSTEP | Deep y de la vieja escuela: caja con mucha sala y ECO | DEEP, DUB, SALA, ARO, 2010 |
| RIDDIM | Riddim y brostep: cajas enormes, distorsionadas y con puerta | RIDDIM, BRO, CAÑÓN, PUERTA, ROTA |
| HALFTIME | Halftime y midtempo: lentas, pesadas y con cola | HALFTIME, MIDTEMPO, TRAP, OSCURA, CINE |
| EXPERIMENTAL | FM, glitch, bits y metales | FM, GLITCH, BITS, CHATARRA, LÁSER |

Las reglas las escribo yo, pero que un preset suene bien lo decide tu oído. Por eso, después de la fase 1, hay una
ronda de escucha.

## 9. Pruebas

- **Comparación** de la página con el C++, como en Bombo y Grillo: todos los presets, a 5 velocidades y con 4
  variantes. El objetivo es quedar por debajo de −120 dB. La CI la repite en cada subida.
- **Autoprueba** `VALLEY_SELFTEST_SOLO=caja`. Comprueba:
  - las notas y la velocidad;
  - las variantes, que deben salir siempre iguales;
  - los solapes y CORTAR;
  - TECLADO;
  - que exportar dé lo mismo que reproducir;
  - guardar, abrir y deshacer;
  - los proyectos dañados, como se hizo con Grillo.
- **Estrés** con `VALLEY_ESTRES_MAS=caja`.
- **Medidas:** tiempo de cálculo por golpe, memoria por instancia y velocidad de exportar.
- **Lo que no se puede probar solo:** cómo suena y cómo responde a tu teclado MIDI.

## 10. Fases

| Fase | Qué | Esfuerzo | Tiempo de trabajo mío | Parada |
|---|---|---|---|---|
| 1 | `Suricaja.html`: capas nuevas, TOQUE, ECO, estilos, presets y ventana adaptada | Máximo: decide cómo suena | 3–4 h | La escuchas en el navegador y me dices qué cambiar |
| 2 | Motor en C++ y comparación con la página | Alto | 1–2 h | — |
| 3 | Instrumento en Valley: notas, velocidad, variantes, voces, ventana, módulo, navegador, autoprueba y estrés | Alto | 1–2 h | La pruebas en Valley con tu teclado |
| 4 | Guía como la de Kickopotamus y documentación | Bajo | 30 min | — |

En total son unas 6–8 h, en 2 o 3 sesiones, sin contar tus escuchas. Es una estimación.

**Estado (23 de diciembre de 2026):** fases 1, 2 y 3 hechas. Falta que la escuches y la pruebes en Valley con tu
teclado; después, la fase 4.

- **Fase 1:** la página está en `Resources/Caja/Suricaja.html`, con 500 presets (10 estilos × 50) que salen de
  `node Tests/Caja/build_presets.js Resources/Caja/Suricaja.html --hilos 10`.
  **Ojo:** la semilla sale del nombre del arquetipo y los nombres pasaron al inglés el 28-12-2026: volver a construirlos da otros sonidos. Los presets que van en la página son los de antes, sin tocar.
- **Fase 2:** el motor en C++ es el de Kickopotamus más lo que añade Suricaja: las cuatro capas en
  `Source/Engine/Caja/CajaEngines.cpp`, y el ECO y el TOQUE en `Source/Engine/Kick/`. Los 500 presets, con
  niveles, variantes, 44,1 y 96 kHz, transpuestos y en bucle, salen iguales que en la página: el peor caso, a
  −173 dB. Lo pasa la CI (`Tests/Caja/README.md`). Bombo sigue igual (peor caso, −134,7 dB).
- **Fase 3:** Suricaja es el mismo instrumento que Kickopotamus (`Kickopotamus.h`, familia `caja`):
  - en el navegador, «Suricaja · Cajas», y en el menú de instrumentos del rack;
  - su módulo lleva la suricata, los presets por estilo, TECLADO, CORTAR y ABRIR SURICAJA;
  - su ventana es la página con `Resources/Caja/CajaBridge.js`, y GOLPE, BUCLE (con el ritmo del estilo, el bombo
    y el charles) y REDOBLE suenan por Valley;
  - los niveles son 0,2, 0,4, 0,6, 0,8 y 1. El volumen se corrige con RANGO, así que no tiene escalones;
  - con el transporte en marcha o al exportar, la variante sale de la semicorchea donde cae la nota (revuelta, para
    que no se repita). Tocando con el transporte parado, van una detrás de otra;
  - hay 16 voces que se solapan; con CORTAR, la nueva corta las anteriores con el fundido final;
  - medido en el PC de Alberto con la tarjeta virtual (`--demo-caja --virtual`): los 20 golpes de una nota, en
    865 ms con 4 hilos y 10,9 MB. Mientras se calculan, suena el golpe más parecido que ya esté listo;
  - autoprueba `VALLEY_SELFTEST_SOLO=caja`: golpes exactos con su nivel y su variante, colas solapadas, CORTAR,
    bloques de 512, 256 y 441, TECLADO, guardar y reabrir. Estrés de 90 s con `VALLEY_ESTRES_MAS=suricaja`: bien.
- **Sin medir:** con tu teclado MIDI y tu tarjeta, y cuánto se oye el salto de timbre entre niveles.

## 11. Límites (lo que no se promete)

- **Lo acústico:** sonará a caja sintetizada creíble, no a una grabación. Para eso está la capa MUESTRA.
- **Escobillas:** quedan fuera, porque necesitan otro modelo.
- **Velocidad por niveles:** de entrada son 5. Si se oyen los saltos de timbre, se suben, a cambio de más memoria.
- **Caja al revés:** la nota tiene que ir antes, porque un golpe no puede empezar antes de que llegue su nota.
- **El sonido de los presets:** que sea bueno depende de las rondas de escucha, no de las pruebas.

## 12. Después: Percuspín

Las percusiones aprovecharán todo esto:

- nuevos modelos de cuerpo: madera, metal, campana y sacudida (shaker);
- el **modo kit**: cada nota, un sonido distinto, con grupos de corte (charles abierto y cerrado).

Se planteará cuando Suricaja esté terminada.

## 13. Decisiones que te tocan

1. **El nombre:** Suricaja.
2. **Los 10 estilos** de la tabla (centrados en techno, drum & bass y dubstep): puedes quitar, añadir o cambiar.
3. **Empezar por la página suelta** (fase 1) para escucharla antes de pasarla a C++. Es lo que recomiendo.
