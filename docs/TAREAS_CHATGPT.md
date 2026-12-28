> **Desde el 28-12-2026, ORIGIN lo lleva Claude entero** (rama `propuesta/origin-2`, plan en `docs/ORIGIN_2.md`). Mientras dure, no toques `Source/UI/Origin*.inc`,
> `Source/UI/Origin2/`, `Source/Engine/Origin2/`, `Source/Engine/Effects/Origin*` ni la parte de ORIGIN de `Source/UI/DeviceRack.cpp`. Si ves algo que cambiar ahí, apúntalo en «Peticiones para Claude».

# Tareas para ChatGPT (noche del 20 de diciembre de 2026)

Todo es parte visual: interfaz, colores, iconos, textos y disposición. El motor no se toca.

## Reglas
- Trabaja en una rama nueva: `propuesta/noche-20-dic`. No subas a `main`.
- No toques `Source/Engine/`, `cmake/`, `Tests/` ni `.github/`. Si algo necesita un cambio del motor, apúntalo en la sección «Peticiones para Claude» de este archivo.
- Cada cambio tiene que compilar. Al subir a la rama, GitHub Actions compila y pasa la autoprueba: tiene que terminar en verde.
- Mantén la estética «naturaleza-digital» que ya está en `main` (colores de `Source/Common.h`, tipografías de `Fonts::`).
- Textos de la interfaz en inglés, con los términos de la industria del audio (desde el 28-12-2026; antes, en español). Los identificadores internos no se traducen (la lista está en `CLAUDE.md`). Los textos con acentos van con `txt ("…")`. No uses `juce::String::formatted` con acentos: usa `fmt (…)`.
- Haz commits pequeños, uno por tarea, con el mensaje en español.

## Tareas (en este orden)

### 1. Monitor de CPU (`Source/UI/CpuMonitor.cpp`)
Funciona, pero el diseño es básico.
- Dale el estilo del resto de ventanas: márgenes, tipografía y colores.
- Pon una barra fina con la carga de cada efecto, alineada con la de su pista.
- Añade un icono o una marca clara para las pistas congeladas, en lugar del texto «CONGELADA».
- No cambies cómo se obtienen los datos (`AudioEngine::getCpuReport`).

### 2. Pistas congeladas (`Source/UI/TrackArea.cpp`)
Ahora la cabecera solo dice «CONGELADA · …».
- Diseña un indicador visual: icono de copo, o la cabecera con un tono frío.
- Muestra los clips de una pista congelada atenuados o con un rayado suave, para que se vea que suenan desde el archivo.
- Usa solo `AudioEngine::isFrozen (track)` para saber si lo está.

### 3. Ventana de exportar (`Source/UI/ExportWindow.cpp`)
- Coloca bien la nueva fila «Volumen» (Tal cual / −14 LUFS / −9 LUFS) y la opción de WAV de 32 bits.
- Al terminar, el texto de estado muestra algo como «Exportado: archivo.wav · −14,0 LUFS · pico real −1,0 dBTP». Muéstralo de forma más visual: dos cifras grandes o un pequeño medidor.

### 4. Ajustes de audio (`Source/UI/AudioSettingsWindow.cpp`)
Si el tipo de dispositivo es DirectSound, muestra un aviso discreto:
> «DirectSound tiene más latencia y puede cortar con búferes pequeños. Para producir, mejor Windows Audio (Exclusive Mode) o ASIO (ASIO4ALL o FlexASIO si no tienes interfaz).»

### 5. Informe de la prueba de rendimiento
Ahora sale como texto plano en una ventana.
- Hazlo más legible: tabla con columnas alineadas y la fila de la última etapa resaltada si hubo cortes.
- Si hubo cortes pero el peor bloque está por debajo del 98 %, añade una nota: «Los cortes vienen del controlador de audio, no del motor».
  Los datos están en el texto del informe. Si necesitas que vengan separados, pídelo en «Peticiones para Claude».

### 6. Si sobra tiempo: avisos
Todos los avisos (`AlertWindow::showMessageBoxAsync`) deben llevar función de vuelta, para que no abran un bucle modal en Windows: `{}, nullptr, juce::ModalCallbackFunction::create ([] (int) {})`. Revisa los de `Source/UI/` y ajusta los que falten.

## Al terminar
Escribe al final de este archivo qué has hecho, qué ha quedado a medias y el enlace al último run de Actions. Claude lo revisa, comprueba la autoprueba y lo une a `main`.

## Peticiones para Claude
(vacío)

## Resultado del 20 de diciembre de 2026

Rama `propuesta/noche-20-dic`. Se completaron las seis tareas en orden, con un commit por tarea.

1. Monitor de CPU (c851350). Márgenes y filas más amplios, barras finas de efectos alineadas con su pista y copo para las pistas congeladas. Se conserva getCpuReport.
2. Pistas congeladas (dd6a27a). Marca fría en la cabecera y rayado suave sobre los clips según isFrozen.
3. Exportación (be870e3). Más espacio para Volumen y WAV de 32 bits. Dos tarjetas con LUFS integrados y pico real en dBTP cuando hay medición válida.
4. Ajustes de audio (333f295). Aviso de latencia al seleccionar DirectSound que desaparece al cambiar de controlador.
5. Rendimiento (aa7d5ae). Tabla alineada, última etapa resaltada si registró cortes y nota para etapas con cortes y peor bloque inferior al 98 %. Se conserva el informe de texto original. La atribución al controlador es una inferencia basada en ese umbral.
6. Avisos (9c3f05d). Se añadieron cinco funciones de vuelta en MainComponent, TrackAreaRouting y Panels. Se conservaron las existentes.

Las compilaciones de Windows y las autopruebas #42 a #47 terminaron en verde. [Última ejecución de Actions, #47](https://github.com/Halsbert/Valley-S/actions/runs/50680702589). Artefacto ValleyS-Windows.

### Pendiente de revisión

Queda comprobar visualmente en Windows el escalado, los estados de pista congelada, el resultado de exportación, el cambio de controlador y la tabla con cortes. Las autopruebas no sustituyen esa revisión. Sin cambios pendientes del motor. La integración en main queda para Claude.
