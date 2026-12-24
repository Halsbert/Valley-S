# Topobajo: de batería a bajo

Efecto nativo (`Source/Engine/Effects/Topobajo.inc`, identificador `valleyTopobajo`, familia Resonancia). Se pone en una pista de batería y saca de ella un bajo afinado que sigue los golpes. Es la idea del «audiobass» de Azura hecha desde cero: no conocemos su interior, así que no pretende sonar igual.

## Mandos
| Mando | Qué hace |
|---|---|
| BAJO | Mezcla: a 0 la batería sale idéntica; a 100, solo el bajo |
| NOTA | De C1 a C4 (de fábrica A1, 55 Hz). Se desliza en unos 12 ms |
| ESTILO | Resonador (peine afinado), Sub (seno tipo 808), Growl (modulación de fase), Neuro (sierras, filtros de vocal muy marcados que van y vuelven en cada golpe, y dos distorsiones), Reese (tres sierras desafinadas), Triturado (sin osciladores: la propia batería afinada y distorsionada) o Monstruo (una garganta: cada golpe dice tres vocales seguidas en 240 ms, con formantes antes y después de distorsionar; voz una octava por debajo, azar suavizado, grito en los golpes fuertes y medios en estéreo) |
| TONO 1 | Qué parte de la batería manda: bajo, solo el bombo; alto, también caja y platos |
| TONO 2 | Brillo del bajo |
| COLOR | Hasta la mitad, saturación suave; de ahí al 100 %, también plegado de onda |
| CAÍDA | Tiempo hasta caer 60 dB |
| MOVIMIENTO | Cuánto abre los filtros cada golpe (más, cuanto más fuerte) y cuánto se desafinan las sierras. Solo en Neuro, Reese, Triturado y Monstruo |
| PEGADA | Caída de tono al empezar cada golpe; a 0, afinado desde el principio |
| AFINAR | Nota (la de NOTA) o Libre (la de TONO LIBRE) |
| TONO LIBRE | De 25 a 262 Hz, continuo: es el que hay que automatizar para caídas y subidas de tono. Solo cuenta con AFINAR en Libre |

No hay LFO, a petición de Alberto: el movimiento sale de los golpes. En Neuro, Reese, Triturado y Monstruo el subgrave va aparte y limpio, y la distorsión solo toca los medios.

El bajo sale en mono (menos los medios de Monstruo, que en mono se suman sin cancelarse); la batería conserva su estéreo. TONO 1 trabaja con la suma de los dos canales: una batería con los canales en contrafase se cancelaría.

## Pruebas
`VALLEY_SELFTEST_SOLO=topobajo` (también van en la autoprueba completa): afinación, caída, ritmo, picos con mandos al azar, mismo sonido con cualquier bloque, clics al cambiar nota y estilo, aliasing, reposo, coste y guardar.

Medido en el PC de Alberto a 48 kHz: desafinación menor de 0,1 cents, aliasing por debajo de −62 dB en el peor caso (C4 con COLOR y TONO 2 al máximo) y entre el 1,1 % (Sub) y el 3,4 % (Neuro) de un núcleo por efecto.

Las pruebas dejan en su carpeta dos demos para escuchar: `topobajo-dnb-174.wav` y `topobajo-dubstep-140.wav`.

## Pendiente
- Que Alberto lo escuche con sus baterías y diga qué cambiar.
- Panel propio: es zona de ChatGPT. Ahora usa el panel genérico. `displayState()` ya publica la fase (`motion`), el nivel del bajo (`secondary`) y la onda (`scope`).
- Ideas: tocar la nota por MIDI.
