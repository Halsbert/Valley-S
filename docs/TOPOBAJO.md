# Topobajo: de batería a bajo

Efecto nativo (`Source/Engine/Effects/Topobajo.inc`, identificador `valleyTopobajo`, familia Resonancia). Se pone en una pista de batería y saca de ella un bajo afinado que sigue los golpes. Es la idea del «audiobass» de Azura hecha desde cero: no conocemos su interior, así que no pretende sonar igual.

## Mandos
| Mando | Qué hace |
|---|---|
| BAJO | Mezcla: a 0 la batería sale idéntica; a 100, solo el bajo |
| NOTA | De C1 a C4 (de fábrica A1, 55 Hz). Se desliza en unos 12 ms |
| ESTILO | Resonador (peine afinado), Sub (seno tipo 808) o Growl (modulación de fase) |
| TONO 1 | Qué parte de la batería manda: bajo, solo el bombo; alto, también caja y platos |
| TONO 2 | Brillo del bajo |
| COLOR | Saturación |
| CAÍDA | Tiempo hasta caer 60 dB |

El bajo sale en mono; la batería conserva su estéreo. TONO 1 trabaja con la suma de los dos canales: una batería con los canales en contrafase se cancelaría.

## Pruebas
`VALLEY_SELFTEST_SOLO=topobajo` (también van en la autoprueba completa): afinación, caída, ritmo, picos con mandos al azar, mismo sonido con cualquier bloque, clics al cambiar nota y estilo, aliasing, reposo, coste y guardar.

Medido en el PC de Alberto a 48 kHz: desafinación menor de 0,1 cents, aliasing del Growl a −65,5 dB en el peor caso (C4 con COLOR y TONO 2 al máximo) y alrededor del 0,7 % de un núcleo por efecto.

## Pendiente
- Que Alberto lo escuche con sus baterías y diga qué cambiar.
- Panel propio: es zona de ChatGPT. Ahora usa el panel genérico. `displayState()` ya publica la fase (`motion`), el nivel del bajo (`secondary`) y la onda (`scope`).
- Ideas: tocar la nota por MIDI.
