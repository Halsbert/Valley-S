# Percuspín · plan

Charles, platos, shakers, panderetas, congas, cencerros, claves y metales con capas, como Kickopotamus con los bombos y
Suricaja con las cajas. Nombre: **puercoespín + percusión**.

**Estado (24 de diciembre de 2026):** fases 1, 2 y 3 hechas: Percuspín es un instrumento de Valley. Falta que Alberto lo
escuche y lo pruebe con su teclado; después, la fase 4 (guía). Lo medido y lo que no está en los §13 y §14.

---

## 1. Qué es

Un instrumento para diseñar percusiones de música electrónica de graves, con los mismos estilos que Suricaja. Funciona
como Suricaja:

- Cada sonido se sintetiza por capas, sin muestras grabadas.
- La velocidad cambia el timbre, y dos golpes seguidos nunca son idénticos (pestaña TOQUE).
- Tiene estilos con presets, ALEATORIO, CAOS, rack de efectos y la misma ventana.

Respecto a Suricaja, cambia esto:

- **Es un kit:** una pista lleva hasta 8 sonidos, cada uno en su nota y con sus capas, su rack y su TOQUE.
- **Grupos de corte:** el charles cerrado corta al abierto, como en una batería de verdad.
- **Ritmo:** BUCLE toca el kit entero con el ritmo del estilo, con acentos y redobles de charles.
- **Cuatro capas nuevas** para lo que no es parche: METAL, SACUDIDA, CAMPANA y MADERA.

## 2. Cómo se hace

La misma receta que con Suricaja:

1. **Una página suelta, `Resources/Percu/Percuspin.html`**, copia de la de Suricaja. Así hereda sus capas, TOQUE, ECO y
   todo lo de Bombo. Funciona sola en el navegador y exporta WAV, así que la puedes escuchar antes de que entre en
   Valley.
2. **El motor pasado a C++**, comparado muestra a muestra con la página (objetivo: por debajo de −120 dB).
3. **El instrumento en Valley**, con la página en una ventana.

**Recomendación:** pasar Suricaja y Percuspín a C++ y a Valley **a la vez**. Percuspín lleva todas las capas de
Suricaja, así que el motor y la comparación se hacen una sola vez. Lo malo es que Suricaja tarda más en llegar a
Valley.

Bombo, Kickopotamus y Suricaja no se tocan.

## 3. Las capas

Hasta 10 capas por sonido. Están las seis de Suricaja (PARCHE, BORDONERA, BAQUETA, PALMADA, TONO y AIRE) y cuatro
nuevas. Las congas, los bongós y los toms salen del PARCHE de Suricaja; para ellos, la BAQUETA gana un tipo nuevo,
**MANO**: la palma, de golpe abierto a slap.

### METAL · charles y platos (nueva)

Tiene cuatro modelos:

- **808:** seis osciladores cuadrados desafinados entre sí, por filtros de banda: el charles y el plato de la 808.
  Las frecuencias de la máquina las compruebo con una fuente antes de usarlas.
- **ANILLO:** osciladores multiplicados entre sí: un metal más denso y oscuro.
- **FM:** dos operadores con una razón inarmónica: el metal digital de las DX, de fino a chatarra.
- **PLATO:** muchos modos inarmónicos, excitados con un golpe de ruido, que se apagan antes cuanto más agudos son.
  Es lo que da un ride y un crash más creíbles.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| MODELO | 808, ANILLO, FM, PLATO | Tipo de metal |
| AFINAR | 0,25–4× | Sube o baja todo el metal |
| INARMONÍA | 0–1 | Cuánto se apartan los parciales de una serie armónica: de campanita a ruido metálico |
| COLOR | 2000–16 000 Hz | Centro del filtro de banda |
| ANCHO | 0,2–4 oct | Ancho del filtro |
| P.ALTO | 1000–12 000 Hz | Quita los graves del metal |
| CAÍDA | 10–6000 ms | Lo que dura: de charles cerrado a crash |
| CURVA | 0,3–5 | Forma de la caída |
| CHISPA | 0–1 | El ataque: de suave a con clic de baqueta |
| RUIDO | 0–1 | Ruido mezclado con el metal: más «tss» y menos «ting» |
| LAVADO | 0–1 | (PLATO) Cuánto se abren los agudos después del golpe: el «wash» de un crash |
| CÚPULA | 0–1 | (PLATO) El tono de la campana del ride |
| ÍNDICE | 0–20 | (FM) Cuánta modulación |
| RAZÓN | 1–4 | (FM) Relación entre la moduladora y la portadora |
| ESTÉREO | 0–1 | Apertura estéreo |
| VARIACIÓN | 1–64 | Grano del ruido, como en Bombo |

### SACUDIDA · shakers y panderetas (nueva)

Granos que chocan dentro de una cáscara, con el modelo de Perry Cook (PhISEM). Tiene cinco tipos:

- **SHAKER:** granos finos en un tubo.
- **MARACA:** granos más gordos y un sonido más hueco.
- **CABASA:** cuentas de metal sobre madera, seca y aguda.
- **PANDERETA:** la sacudida con sonajas de metal.
- **CASCABELES:** muchas campanitas.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| TIPO | SHAKER, MARACA, CABASA, PANDERETA, CASCABELES | Clase de sacudida |
| GRANOS | 1–256 | De chasquidos sueltos a un «chss» continuo |
| ENERGÍA | 0–1 | Fuerza de la sacudida |
| ATAQUE | 0–60 ms | Lo que tarda en arrancar: el «swish» de un shaker |
| CAÍDA | 10–1000 ms | Lo que tarda en pararse |
| GESTO | UNA, IDA Y VUELTA | Una sacudida o dos, adelante y atrás |
| SEPARACIÓN | 1/32–1/8 t | (IDA Y VUELTA) Distancia entre las dos, al tempo |
| RESONANCIA | 1000–12 000 Hz | Tono de la cáscara |
| HUECO | 0–1 | De ruido a casi afinado |
| SONAJAS | 0–1 | (PANDERETA y CASCABELES) Volumen del metal |
| TONO SONAJAS | 2000–12 000 Hz | Afinación de las sonajas |
| ESTÉREO | 0–1 | Apertura estéreo |
| VARIACIÓN | 1–64 | Grano |

### CAMPANA · cencerros y campanas (nueva)

Tiene cuatro modelos. Todos siguen la nota.

- **808:** dos osciladores cuadrados por un filtro de banda, con caída en dos tramos: el cencerro de la 808.
- **CENCERRO:** pocos modos inarmónicos y cortos: uno de verdad.
- **CAMPANA:** los parciales de una campana de iglesia, con cola larga.
- **FM:** la campana digital de las DX.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| MODELO | 808, CENCERRO, CAMPANA, FM | Tipo de campana |
| SEPARACIÓN | 1,1–3 | En 808, la distancia entre los dos tonos; en los demás, estira o encoge los modos |
| ARMÓNICOS | 0–1 | Cuánto suenan los modos de arriba |
| COLOR | 300–8000 Hz | (808) Centro del filtro |
| CAÍDA | 20–4000 ms | Lo que dura |
| CURVA | 0,3–5 | Forma de la caída |
| DUREZA | 0–1 | De mazo blando a duro |
| ÍNDICE | 0–10 | (FM) Cuánta modulación |
| RAZÓN | 0,5–8 | (FM) Relación entre la moduladora y la portadora |
| T.ÍNDICE | 1–1000 ms | (FM) Lo que tarda en limpiarse |
| ESTÉREO | 0–1 | Apertura estéreo |

### MADERA · claves, cajas chinas y láminas (nueva)

Tiene tres modelos. Todos siguen la nota.

- **808:** un filtro resonante que suena al golpearlo: las claves de la 808.
- **CAJA CHINA:** dos o tres modos huecos y secos, para woodblocks y temple blocks.
- **LÁMINA:** una lámina de madera, libre (modos 1; 2,76; 5,40; 8,93) o afinada como la de una marimba (1; 4; 10),
  con o sin tubo resonador debajo.

| Parámetro | Rango | Para qué sirve |
|---|---|---|
| MODELO | 808, CAJA CHINA, LÁMINA | Tipo de madera |
| AFINACIÓN | LIBRE, MARIMBA | (LÁMINA) Proporción de los modos |
| CAÍDA | 5–1500 ms | Lo que dura |
| DUREZA | 0–1 | De mazo blando a duro |
| RESONAR | 0–1 | Cuánto duran los modos de arriba |
| HUECO | 0–1 | (CAJA CHINA) Cuánto cuerpo tiene |
| TUBO | 0–1 | (LÁMINA) Un resonador debajo que refuerza la nota |
| ESTÉREO | 0–1 | Apertura estéreo |

### Mandos comunes

COLOR y CAPA, como en Suricaja, con VEL incluido.

## 4. Rack de efectos

Los diez de Suricaja (los nueve de Bombo más ECO), en cada sonido del kit.

## 5. El kit

- **8 sonidos.** Cada uno tiene sus capas, su rack y su TOQUE, y un nombre.
- **NOTA:** de C1 a G1 (36 a 43), como los pads de una caja de ritmos. Se puede cambiar la de cada sonido.
- **GRUPO:** ninguno, A, B, C o D. Un sonido corta a los de su grupo con un fundido de 5 ms. Así, el charles cerrado
  corta al abierto.
- **VOL, PAN y AFINAR** de cada sonido, para mezclar el kit sin tocar sus capas.
- **M y S** en cada sonido, para silenciarlo o dejarlo solo en el BUCLE.
- **TOQUE:** como en Suricaja, pero cada sonido con el suyo. CORTAR también es de cada sonido.

**Ritmo de BUCLE.** Cada estilo trae un ritmo para cada familia de sonido, de un compás. Va en semicorcheas o en
tresillos (los charles del dubstep y del halftime), con acentos y redobles de charles. Para oír el kit en contexto,
el transporte tiene **BOMBO** y **CAJA**. CAJA es una caja de Suricaja del mismo estilo. Ninguno se exporta.

## 6. Cómo responde a las notas en Valley

Como Suricaja:

- Cada nota toca su sonido.
- El volumen sigue la velocidad de forma continua, y el timbre va por niveles.
- Cada golpe tiene 4 variantes, elegidas según dónde cae la nota en el compás.
- Exportar y congelar dan exactamente lo que suena.

Lo nuevo:

- **Grupos de corte**, entre sonidos del mismo grupo.
- **Cálculo por sonido:** al cambiar un sonido, solo se recalcula ese.

## 7. Ventana y módulo

**Ventana.** Es la de Suricaja, con estos cambios:

- **Barra del kit:** está encima de las capas, con los 8 sonidos (nombre, nota, grupo, M y S). Al pulsar uno se
  edita ese. Las teclas 1 a 8 los tocan.
- **Transporte:** VEL, REDOBLE, BOMBO y CAJA. El HAT de Bombo se quita, porque el kit ya lleva charles.
- **Pantalla:** un puercoespín que eriza las púas con cada golpe, más o menos según la velocidad.
- **Exportar:**
  - el sonido elegido;
  - el kit, en un zip con un WAV por sonido;
  - 2 compases con el ritmo;
  - el kit entero en un archivo `.percu`.

**Módulo en la cadena.** Como el de Suricaja: LCD con el puercoespín, ◄ ► y kits por estilo, y el botón para abrir la
ventana.

**Navegador.** Instrumentos → «Percuspín · Percusiones».

**Diseño visual.** La barra del kit sigue el estilo de la fila de capas. El puercoespín lo dibujo yo, salvo que
prefieras pedírselo a ChatGPT.

## 8. Estilos y presets

Hay LIBRE y los mismos 10 estilos que Suricaja. Cada estilo tiene:

- **50 sonidos**, repartidos entre las familias que pegan con él;
- **5 kits** hechos con esos sonidos.

Todos se generan con las reglas del estilo y se equilibran solos. Los botones de azar:

- **ALEATORIO** (`R`): sonidos nuevos en los 8 pads, cada uno de su misma familia. Los ritmos y la mezcla se quedan.
- **CAOS** (`C`): sonidos nuevos y, además, ritmos inventados (`B.genPats`). Cada familia toca a su manera: los
  charles y los shakers llevan el pulso, el abierto va a contratiempo, el crash marca el principio y las percusiones
  llenan los huecos sin pisar la caja casi nunca. El cerrado calla donde suena el abierto. A algunos sonidos (el 40 %)
  les cambia también la afinación, el largo y los efectos.
- **Dado de cada pad** (`Mayús+R`, el del pad elegido): otro sonido solo para ese pad.
- **Candado de cada pad:** ninguno de los tres lo toca. Las capas también tienen el suyo.

**Familias de sonido:** CERRADO, ABIERTO, RIDE, CRASH, SHAKER, PANDERETA, PARCHES (congas, bongós y toms), CAMPANA,
MADERA y PERC (golpes afinados y metales).

| Estilo | Lo que más lleva |
|---|---|
| TECHNO | Charles y ride de 909, percs afinadas, cencerro y toms |
| HARD | Charles y rides distorsionados, crash y metales |
| DRUM & BASS | Shaker, charles, ride, congas y bongós |
| NEURO | Metales FM y en anillo, charles procesados y percs |
| JUMP UP | Charles secos, shaker, crash y percs |
| JUNGLE | Ride y charles de break, pandereta y bongós |
| DUBSTEP | Charles en tresillos, shaker, crash y cencerro |
| RIDDIM | Metales, charles secos e impactos |
| HALFTIME | Charles con redobles, shaker, toms y percs |
| EXPERIMENTAL | FM, glitch, campanas raras y chatarra |

Las reglas las escribo yo, pero que un sonido funcione lo decide tu oído. Por eso, después de la fase 1, hay una ronda
de escucha.

## 9. Pruebas

- **En la página:** el informe de todos los presets que ya tiene Suricaja: sin NaN ni recortes, con bandas, cresta y
  colas. Además se comprueban los grupos de corte y que exportar el kit dé lo mismo que suena.
- **Comparación** de la página con el C++: todos los sonidos, a 5 velocidades y con 4 variantes. Objetivo: por debajo
  de −120 dB.
- **Autoprueba** `VALLEY_SELFTEST_SOLO=percu`. Comprueba:
  - las notas, los grupos de corte y la velocidad;
  - que exportar dé lo mismo que reproducir;
  - guardar, abrir y deshacer;
  - los proyectos dañados.
- **Estrés** con `VALLEY_ESTRES_MAS=percu`.
- **Medidas:** el tiempo de cálculo de un kit y la memoria por instancia.
- **Lo que no se puede probar solo:** cómo suena y cómo responde a tu teclado MIDI.

## 10. Fases

| Fase | Qué | Esfuerzo | Tiempo de trabajo mío | Parada |
|---|---|---|---|---|
| 1 | `Percuspin.html`: capas nuevas, kit, ritmos, estilos, presets y ventana | Máximo: decide cómo suena | 1,5–2,5 h | La escuchas en el navegador y me dices qué cambiar |
| 2 | Motor en C++ de Suricaja y Percuspín, comparado con las páginas | Alto | 1,5–2,5 h | — |
| 3 | Los dos instrumentos en Valley: notas, velocidad, variantes, grupos de corte, ventana, módulo, navegador, autoprueba y estrés | Alto | 2–3 h | Los pruebas en Valley con tu teclado |
| 4 | Guías de Suricaja y Percuspín | Bajo | 45 min | — |

Son estimaciones. La fase 1 de Suricaja la calculé en 3–4 h y llevó 1 h. Esta es más grande, porque tiene cuatro capas
nuevas y el kit.

## 11. Límites (lo que no se promete)

- **Platos:** son lo más difícil de sintetizar. Sonarán a 808, a 909 o a plato sintético creíble, no a uno grabado.
  Para eso hará falta la capa MUESTRA.
- **Memoria en Valley:** un kit de 8 sonidos, con 5 niveles y 4 variantes, son 160 golpes calculados. Con platos de 2 s
  serían unos 120 MB. Si se mide algo parecido, se acortan las colas largas o se calculan menos niveles en esos sonidos.
- **Salidas:** una sola salida estéreo para todo el kit. Las salidas separadas por sonido quedan para más adelante.
- **Efectos del kit:** cada sonido lleva su rack; no hay una reverb compartida por todo el kit.
- **Charles con pedal continuo:** no. Abierto y cerrado son dos sonidos con corte.

## 12. Decisiones que te tocan

1. **El nombre:** Percuspín.
2. **El tamaño del kit:** 8 sonidos. Podrían ser 12 o 16, a cambio de una ventana más cargada y más memoria.
3. **Los estilos:** los mismos 10 de Suricaja.
4. **Pasar Suricaja y Percuspín a C++ y a Valley a la vez.** Es lo que recomiendo.

## 13. Fase 1: lo hecho, lo medido y lo que no

**Abrirla:** doble clic en `Resources/Percu/Percuspin.html` (Chrome o Edge). No necesita internet. Sube ESCUCHA
antes de nada: sale a 0,80.

**Qué hay:**

- Las cuatro capas nuevas (METAL, SACUDIDA, CAMPANA y MADERA) y MANO en la BAQUETA, con sus vistas en la pantalla.
- El kit de 8 pads: nota, grupo de corte, VOL, PAN, AFINAR, M y S. Teclas 1–8 para tocarlos, Mayús+1–8 para elegirlos.
- Un ritmo por pad, con acentos (X, x, o) y redobles (r, t), editable en la barra del kit.
- BOMBO y CAJA de acompañamiento. La caja es el primer preset de Suricaja del mismo estilo.
- 500 sonidos (10 estilos × 10 arquetipos × la base y 4 modificadores) y 50 kits (5 por estilo).
- MIDI opcional (Ajustes → MIDI): cada pad responde a su nota y a la velocidad.
- Exportar el sonido, sus capas, el kit (ZIP con un WAV por pad), 2 compases del bucle y el archivo `.percu`. También
  abre las `.caja` de Suricaja en el pad elegido.

**Ojo al regenerar los presets:** la semilla sale del nombre del arquetipo y los nombres pasaron al inglés el 28-12-2026: volver a construirlos da otros sonidos. Los que van en la página son los de antes, sin tocar.

**Regenerar los presets:** `node Tests/Percu/build_presets.js Resources/Percu/Percuspin.html --hilos 10 --informe
informe.tsv`. Tarda unos 3 min en el PC de Alberto.

**Medido** (en el PC de Alberto, navegador integrado de Claude, 6 motores):

- Los 500 sonidos: sin NaN, sin recortes y dentro de los límites de graves y agudos de su familia. El golpe flojo
  (velocidad 40) y una variante de cada uno, también sin NaN.
- Los 50 kits cargados uno tras otro: sin errores, NaN ni recortes. Los 8 pads suenan entre 0,85 y 1,7 s después de
  cargar el kit; todas las variantes y golpes flojos están listos entre 3,7 y 7,6 s (los de NEURO son los más lentos).
- Calcular un sonido: de 0,1 s (un charles) a 0,8 s (un crash de 2 s). Lo que más pesa son los efectos
  (compresor multibanda, sala y distorsión), no las capas: en un metal de NEURO, 63 ms de capas y 370 ms de efectos.
- Exportar: el sonido, 0,1 s; el kit, 0,65 s; los 2 compases del bucle, 3,1 s.
- Los grupos de corte: el charles cerrado corta al abierto en el mismo instante del golpe.
- Los 492 ritmos: compases de 12, 16 o 24 pasos, todos válidos.

**Comprobado con una fuente** (los valores de la 808):

- Werner, Abel y Smith, «The TR-808 cymbal: a physically-informed, circuit-bendable, digital model», ICMC-SMC 2014
  (https://speech.di.uoa.gr/ICMC-SMC-2014/images/VOL_2/1453.pdf): los seis osciladores (205,3; 304,4; 369,6;
  522,7 Hz y la pareja del cencerro, ajustada a 540 y 800 Hz), el ciclo de trabajo del 47,98 % y los filtros de banda
  hacia 3440 y 7100 Hz.
- También consultadas: Sound On Sound (https://www.soundonsound.com/techniques/synthesizing-cowbells-claves) y
  https://scrapbox.io/0b5vr/TR-808.
- Las claves a 2500 Hz salen de una sola fuente (la de scrapbox): tómalo como probable, no como comprobado.

**Sin comprobar** (de diseño o de memoria; suenan plausibles, pero no están medidos):

- Las constantes de PhISEM (el modelo de Perry Cook) para cada tipo de SACUDIDA.
- El centro del filtro del cencerro de la 808 (2600 Hz).
- Las proporciones de los modos del CENCERRO, la CAJA CHINA y las sonajas de la PANDERETA y los CASCABELES.

**Límites que ya se ven:**

- A 1920×1080 la página mide 1105 px de alto: hay que desplazarla un poco. La ventana de Valley se diseña en la fase 3.
- Cada sonido calcula su cola entera (hasta 6 s en un crash) y los efectos la recorren toda. Se puede acelerar
  calculando primero las capas y recortando antes de los efectos; queda para el motor en C++ (fase 2).
- Cómo suena y si los ritmos encajan con cada estilo lo decide tu oído: es la parada de esta fase.

## 14. Fases 2 y 3: lo hecho, lo medido y lo que no

**Cómo se usa en Valley:** Biblioteca → Instrumentos → «Percuspín · Percusiones», o Cambiar en el instrumento de la pista.
Los pads van en las notas de C2 a G2 (36 a 43; cada uno se puede cambiar).

**Qué hay:**

- **Motor en C++** (`Source/Engine/Percu/PercuEngines.cpp`), comparado con la página (`Tests/Percu/README.md`).
- **Instrumento** (`Percuspin.*`): cada nota toca su pad, con 5 niveles × 4 variantes calculados en segundo plano y el volumen
  siguiendo la velocidad. Los grupos se cortan con 5 ms, y CORTAR es de cada pad. Al cambiar un pad solo se calcula ese;
  VOL, PAN, M, S, la nota y el grupo no calculan nada.
- **Módulo** (`UI/PercuView.cpp`): el puercoespín, el sonido del pad elegido, los 8 pads (clic: elegir y tocar) y los kits.
- **Ventana** (`UI/PercuEditor.cpp`, `PercuBridge.js`): la página, con el sonido por la pista y el tempo del proyecto. BUCLE,
  GOLPE, REDOBLE, TECLADO, BOMBO y CAJA suenan desde Valley.
- **Audio a cada pad:** un clip del arreglo se suelta en un pad del módulo o de la ventana, y entra como capa MUESTRA. Fuera
  de los pads, o en la cabecera de la pista, va al pad elegido.

**Medido** (PC de Alberto, tarjeta virtual o exportando):

- La página y el C++: 826 casos, el peor a −134,3 dB.
- El instrumento contra el motor suelto (notas, niveles, mezcla, cortes, CORTAR): diferencia máxima de 1,2e-7.
- KIT BASE: sus 160 golpes están listos en unos 2 s y ocupan 33,5 MB. Los demás kits, entre 20 y 110 MB.
- Para acabar antes, los golpes que no son el de referencia solo pasan por los efectos lo que dura ese golpe y un 15 % más.

**Sin comprobar:** cómo suena, cómo responde a un teclado MIDI y a la tarjeta de verdad, y arrastrar con un ratón de verdad
(se ha probado con uno simulado).

**Límites:**

- 128 voces a la vez. Si se acaban, se corta la que lleva más tiempo sonando.
- Una sola salida estéreo para todo el kit, y los ritmos de los pads no salen como clip MIDI.
- En la ventana, a 1080 px de alto hay que desplazarse para llegar a las capas.
